"""Texture handles that sit in a register (TEX.B, TEX with URc) instead of a fixed constant word.

A separately bound texture and sampler are two constant words the program ORs together: the texture's index in the low
20 bits, the sampler's above. The texture's word may be picked at run time (a material index). This finds, by data flow
over the registers, which words can reach each texture instruction. A single texture word becomes one combined image
sampler of those two slots; an index becomes an array of them over the texture slots from the first one reachable, and
the registers on the way carry the word's byte address, which the instruction turns into the array index."""

import re
from dataclasses import dataclass, field

from program import Insn

from glsl.common import PT, RZ, URZ, Unsupported, reg

# Bank 2 of the graphics stages: 32 combined handles, 128 separate textures, separate samplers (8 bytes each)
GRAPHICS = (2, (0x168, 0x568), (0x568, 0x968))
WRITE = re.compile(r"\b(u?r)(\d+) = ")
OR = {252: "ab", 250: "ac", 238: "bc"}
ALTS_MAX = 24  # textures one instruction may choose from


@dataclass(frozen=True)
class Val:
    """What a register may hold: texture words as (byte address or lowest one, indexed), sampler words, and for an
    address still being computed its known lowest value."""

    tex: frozenset = frozenset()
    samp: frozenset = frozenset()
    addr: int | None = None
    via: frozenset = frozenset()  # pcs of the instructions that made it

    uniform: tuple[int, ...] = ()  # fixed c[3] words ORed together, never alternative paths
    alts: frozenset = frozenset()  # every such combination that may reach here, when paths disagree

    def __or__(self, o: "Val") -> "Val":
        return Val(self.tex | o.tex, self.samp | o.samp, self.addr if self.addr == o.addr else None, self.via | o.via,
                   self.uniform if self.uniform == o.uniform else (), self.ways() | o.ways())

    def ways(self) -> frozenset:
        return self.alts or (frozenset({self.uniform}) if self.uniform else frozenset())


@dataclass
class Handles:
    bank: int = 2
    at: dict[int, Val] = field(default_factory=dict)  # pc of a texture instruction -> its handle
    carry: dict[int, str] = field(default_factory=dict)  # pc of an instruction on an indexed handle's way -> what it makes

    # UE stores raw NVN handle words in uniform block zero (c[3]). They
    # are combined by bitwise OR, independently of texture binding slots.
    uniform: dict[int, tuple] = field(default_factory=dict)
    # A handle several paths set differently: the keys it may be. The register holds the handle itself, so the
    # instruction samples each and keeps the one whose words it matches (tex.TexOps.tex_alts).
    alts: dict[int, list[tuple]] = field(default_factory=dict)

    def key(self, pc: int) -> tuple:
        """(bank, word, sampler word, array length or 0) of the texture instruction at pc."""
        if pc in self.uniform:
            return self.uniform[pc]
        v = self.at[pc]
        samp = next(iter(v.samp))
        if len(v.tex) == 1 and not next(iter(v.tex))[1]:
            return self.bank, next(iter(v.tex))[0] // 4, samp // 4, 0
        low = min(a for a, _ in v.tex)
        return self.bank, low // 4, samp // 4, (self.end - low) // 8

    end: int = 0


def in_register(i: Insn) -> bool:
    return i.op in ("TEX", "TLD", "TLD4", "TXD", "TMML", "TXQ", "SUATOM", "SUST") and not i.has("bank5")


def handle_reg(i: Insn) -> tuple[str, int]:
    """The register of the handle: URc, else the first of group 1 (Rb), or of group 0 for TXD (Mesa NAK
    nak_nir_lower_tex.c); the scalar form packs coordinates first (tex_regs)."""
    if i.has("URc"):
        return "ur", i.v("URc")
    if i.op in ("SUATOM", "SUST"):
        return "r", i.v("Rc")
    # In the scalar encoding the coordinates precede the handle. A
    # third coordinate occupies Rb, leaving Rb+1 for the handle.
    if i.sym("scr") == "SCR" and i.op in ("TEX", "TLD4") and i.sym("paramA") in ("3D", "CUBE", "ARRAY_2D"):
        return "r", i.v("Rb") + 1
    return "r", i.v("Ra") if i.op in ("TXD", "TXQ", "TMML") else i.v("Rb")


def const_word(i: Insn) -> tuple[int, int] | None:
    for k, iv in i.f.items():
        if k.startswith("ConstBankAddress"):
            bank, a = (v for _, v in iv.slot_values)
            return bank, a if i.op in ("LDC", "ULDC") else a * 4
    return None


def trace(insns: list[Insn], writes: dict[int, set], succ: dict[int, list[int]], areas: tuple) -> Handles:
    """writes: pc -> the registers it writes; succ: index -> the indices that may follow it; areas as GRAPHICS."""
    bank, (tex0, tex1), (samp0, samp1) = areas
    out = Handles(bank, end=tex1)

    def load(a: int, indexed: bool, pc: int) -> Val | None:
        if tex0 <= a < tex1 or (indexed and a < tex0):
            return Val(tex=frozenset({(max(a, tex0), indexed)}), via=frozenset({pc}))
        return Val(samp=frozenset({a}), via=frozenset({pc})) if samp0 <= a < samp1 and not indexed else None

    def operand(i: Insn, slot: str, st: dict) -> Val | None:
        for kind, name in (("r", f"R{slot}"), ("ur", f"UR{slot}")):
            if i.has(name):
                return st.get((kind, i.v(name)))
        c = const_word(i)
        if c and c[0] == 3 and not i.has(f"S{slot}"):
            return Val(uniform=(c[1] // 4,))
        return load(c[1], False, i.pc) if c and c[0] == bank and not i.has(f"S{slot}") else None

    def made(i: Insn, st: dict) -> Val | None:
        c = const_word(i)
        if i.op in ("LDC", "ULDC"):
            if c and c[0] == 3 and i.sym("sz") in ("32", "") and i.v("URa", URZ) == URZ and i.v("Ra", RZ) == RZ:
                return Val(uniform=(c[1] // 4,))
            if not c or c[0] != bank or i.sym("sz") not in ("32", ""):
                return None
            name = ("ur", "URa") if i.op == "ULDC" else ("r", "Ra")
            n = i.v(name[1], URZ if i.op == "ULDC" else RZ)
            if n == (URZ if i.op == "ULDC" else RZ):
                return load(c[1], False, i.pc)
            at = st.get((name[0], n))
            return load(c[1] + (at.addr if at and at.addr else 0), True, i.pc)
        if i.op in ("MOV", "UMOV") or (i.op == "IMAD" and i.v("Ra", RZ) == RZ and i.v("Rb", RZ) == RZ and not i.has("Sb")):
            v = operand(i, "c" if i.op == "IMAD" else "b", st)
            return v and Val(v.tex, v.samp, v.addr, v.via | {i.pc}, v.uniform, v.alts)
        if i.cls == "r2ur__noOR":
            v = st.get(("r", i.v("Ra")))
            return v and Val(v.tex, v.samp, v.addr, v.via | {i.pc}, v.uniform, v.alts)
        if i.op in ("LOP3", "ULOP3") and i.v("imm8") in OR:
            a, b = (operand(i, s, st) for s in OR[i.v("imm8")])
            if a and b and a.uniform and b.uniform:
                return Val(uniform=tuple(sorted(set(a.uniform + b.uniform))))
            if a and b and a.ways() and b.ways():
                # more than a texture and a sampler word: an OR of paths that do not meet
                both = {tuple(sorted(set(x + y))) for x in a.ways() for y in b.ways()}
                both = frozenset(w for w in both if len(w) <= 2)
                return Val(uniform=next(iter(both)) if len(both) == 1 else (), alts=both) if both else None
            return Val(a.tex | b.tex, a.samp | b.samp, None, a.via | b.via | {i.pc}) if a and b else None
        if i.op in ("LEA", "ULEA") and i.has("Sb") and i.v("scaleU5") == 3 and i.sym("hilo") == "LO":
            return Val(addr=i.v("Sb"))
        return None

    states: list[dict | None] = [None] * len(insns)
    states[0] = {}
    work = [0]
    while work:
        k = work.pop()
        while True:
            i, st = insns[k], dict(states[k])
            v = made(i, st)
            guarded = i.v("Pg", PT) != PT or bool(i.v("Pg@not", 0)) or i.v("UPg", PT) != PT
            dst = ("ur", i.v("URd")) if i.has("URd") else ("r", i.v("Rd", RZ))
            for w in writes[i.pc]:
                old = st.pop(w, None)
                if w == dst and v:
                    st[w] = v | old if guarded and old and (old.tex or old.samp or old.ways()) else v
            nxt = []
            for s in succ[k]:
                if s >= len(insns):
                    continue
                if states[s] is None:
                    states[s] = st
                    nxt.append(s)
                    continue
                merged = dict(states[s])
                for w, x in st.items():
                    merged[w] = merged[w] | x if w in merged else x
                if merged != states[s]:
                    states[s] = merged
                    nxt.append(s)
            if not nxt:
                break
            k, *rest = nxt
            work += rest
    # A predicated MOV, OR and TEX using the same condition see the new
    # handle, even when the old value survives on the other lanes. Replay
    # just the straight-line suffix under this instruction's predicate.
    joins = {s for k, targets in succ.items() for s in targets if s != k + 1}

    def predicate(op):
        return op.v("Pg", PT), op.v("Pg@not", 0), op.v("UPg", PT), op.v("UPg@not", 0)

    def guarded_value(k, reg):
        guard = predicate(insns[k])
        if guard == (PT, 0, PT, 0):
            return None
        start = k
        while start > max(0, k - 64) and start not in joins:
            prev = insns[start - 1]
            if guard[0] in (prev.v("Pu", PT), prev.v("Pv", PT)) or start not in succ[start - 1]:
                break
            start -= 1
        st = dict(states[start] or {})
        # In a lane where P is true, a preceding VOTEU.ANY(P) is
        # necessarily true too. Track its result until overwritten.
        any_guards = set()
        for op in insns[start:k]:
            cond = predicate(op)
            active = cond in (guard, (PT, 0, PT, 0)) or (cond[:2] == (PT, 0) and cond[2:] in any_guards)
            val = made(op, st) if active else None
            if op.has("UPu"):
                result = (op.v("UPu"), 0)
                any_guards.discard(result)
                if (op.op == "VOTEU" and op.sym("voteop") == "ANY" and active
                        and (op.v("Pp"), op.v("Pp@not", 0)) == guard[:2]):
                    any_guards.add(result)
            dst = ("ur", op.v("URd")) if op.has("URd") else ("r", op.v("Rd", RZ))
            for w in writes[op.pc]:
                st.pop(w, None)
                if w == dst and val:
                    st[w] = val
        return st.get(reg)

    by_pc = {i.pc: i for i in insns}
    for k, i in enumerate(insns):
        if not in_register(i) or states[k] is None:
            continue
        v = states[k].get(handle_reg(i))
        if not v or not v.uniform:
            v = guarded_value(k, handle_reg(i)) or v
        if v and len(v.uniform) in (1, 2):
            out.uniform[i.pc] = (3, v.uniform[0], v.uniform[1] if len(v.uniform) == 2 else -1, 0)
            continue
        ways = v.ways() if v else frozenset()
        # a lone word that is part of a pair is that pair before its OR
        ways = sorted(w for w in ways if not any(set(w) < set(o) for o in ways))
        if ways and not v.tex and len(ways) <= ALTS_MAX:
            keys = [(3, w[0], w[1] if len(w) == 2 else -1, 0) for w in ways]
            out.uniform[i.pc] = keys[0]
            if len(keys) > 1:
                out.alts[i.pc] = keys
            continue
        if not v or not v.tex or len(v.samp) > 1:
            raise Unsupported(f"{i.cls}: handle from {v}")
        if not v.samp:
            if i.op not in ("TLD", "TXQ"):
                raise Unsupported(f"{i.cls}: handle without a sampler")
            v = Val(v.tex, frozenset({-4}), None, v.via)
        out.at[i.pc] = v
        if out.key(i.pc)[3]:
            for pc in v.via:
                out.carry[pc] = carried(by_pc[pc], states[insns.index(by_pc[pc])], operand, bank, tex0, tex1)
    drop_mistyped(insns, out)
    return out


def drop_mistyped(insns: list[Insn], out: Handles) -> None:
    """Paths that do not meet make up pairs of words the program never uses (handles.trace ORs every texture word with
    every sampler word). One that another instruction surely reads as a texture of another kind is such a pair."""
    def kind(i: Insn) -> tuple:
        return i.sym("paramA"), i.sym("dc") == "DC"

    at = {i.pc: i for i in insns}
    sure: dict[tuple, set] = {}
    for pc, key in out.uniform.items():
        if pc not in out.alts and at[pc].op not in ("TXQ", "SUATOM", "SUST"):
            sure.setdefault(key, set()).add(kind(at[pc]))
    for pc, keys in list(out.alts.items()):
        mine = kind(at[pc])
        if at[pc].op == "TXQ":
            continue
        left = [k for k in keys if mine in sure.get(k, {mine})] or keys
        out.uniform[pc] = left[0]
        if len(left) > 1:
            out.alts[pc] = left
            for k in left:
                sure.setdefault(k, {mine})
        else:
            del out.alts[pc]


def carried(i: Insn, st: dict, operand, bank: int, tex0: int, tex1: int) -> str:
    """The byte address of the texture's word, in place of the handle instruction i makes ("" for a sampler's)."""
    c = const_word(i)
    if i.op in ("LDC", "ULDC"):
        name, zero, pre = ("URa", URZ, "ur") if i.op == "ULDC" else ("Ra", RZ, "r")
        n = i.v(name, zero)
        if n == zero:
            return f"{c[1]:#x}u" if tex0 <= c[1] < tex1 else "0u"
        return f"({pre}{n} + {c[1]:#x}u)"
    slots = OR[i.v("imm8")] if i.op in ("LOP3", "ULOP3") else "c" if i.op == "IMAD" else "b"
    for s in slots:
        v = operand(i, s, st)
        if v and v.tex:
            for pre, name in (("r", f"R{s}"), ("ur", f"UR{s}")):
                if i.has(name):
                    return reg(i.v(name)) if pre == "r" else f"ur{i.v(name)}"
            return f"{c[1]:#x}u"
    return "0u"


def flow_succ(insns: list[Insn], targets: set[int]) -> dict[int, list[int]]:
    index = {i.pc: k for k, i in enumerate(insns)}
    back = [index[i.pc] + 1 for i in insns if i.op == "CALL"]
    out = {}
    for k, i in enumerate(insns):
        guarded = i.v("Pg", PT) != PT or bool(i.v("Pg@not", 0)) or i.v("UPg", PT) != PT or i.v("Pp", PT) != PT
        if i.op in ("BRA", "CALL"):
            to = index.get(i.pc + 16 + 4 * i.sv("sImm" if i.op == "BRA" else "Sa"), len(insns))
            out[k] = [k + 1, to] if guarded or i.op == "CALL" else [to]
        elif i.op == "RET":
            out[k] = back + ([k + 1] if guarded else [])
        elif i.op in ("BRX", "BRXU"):
            out[k] = [index[t] for t in targets if t in index]
        elif i.op == "EXIT" and not guarded:
            out[k] = []
        else:
            out[k] = [k + 1]
    return out
