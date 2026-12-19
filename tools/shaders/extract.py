"""Extract Elliot's UE IoStore stages for the offline SM86 translator."""
import argparse
import csv
import hashlib
import os
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from elliot import stages as elliot_stages

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_ROMFS = Path(os.environ.get("AOER_GAME", "game")) / "romfs"
CONTROL_MAGIC = b"\x34\x12\x76\x98"
CONTROL_SIZE = 0xD8
SPH_SIZE = 0x80
NOP_LOW16 = 0x7918  # low 16 bits of the SM86 NOP encoding (padding)
CODE_SIZE_AT = 0x44  # u32 in the control section: code bytes, SPH included
C1_AT = 0x3C  # u32 size and u32 offset in the code blob of the program's constants, bank c[1] (vk_exec_bind.c ubo_info)


def constants(ctl: bytes, blob: bytes) -> bytes:
    """The program's c[1] bytes from its untrimmed code blob; b'' without them."""
    size, off = struct.unpack_from("<2I", ctl, C1_AT)
    return blob[off : off + size] if size and off + size <= len(blob) else b""


def mesh_primitive_header(ctl: bytes, blob: bytes) -> bytes:
    """The passthrough GS header describing per-primitive mesh outputs, beyond the mesh SASS."""
    off = struct.unpack_from("<I", ctl, 0x64)[0] if ctl[0x56] == 7 else 0
    return blob[off : off + SPH_SIZE] if off and off + SPH_SIZE <= len(blob) else b""


SLOT_STAGES = {0x08: "vs", 0x10: "tcs", 0x18: "tes", 0x20: "gs", 0x28: "ps", 0x30: "cs"}
# Type 3 is TES on Maxwell; AoEr has no tessellation and its 12 type-3 programs match the 12 task/mesh programs
# eden-nx2 could not lower (NX2_NOTES.md row 88), so it is named apart until the SPH fields are read.
SPH_STAGES = {1: "vs", 2: "tcs", 3: "tes?", 4: "gs", 5: "ps"}


def sph_stage(code: bytes) -> str | None:
    """Stage named by a Maxwell-style SPH (type 1 VTG / 2 PS, version 4), or None for bare code."""
    w = struct.unpack_from("<I", code)[0]
    if w & 0x1F not in (1, 2) or (w >> 5) & 0x1F != 4:
        return None
    return SPH_STAGES.get((w >> 10) & 0xF)


def trim(code: bytes, stage: str) -> bytes:
    """Cut a program where it ends: at its first all-zero 128-bit word (no SASS instruction encodes as zero), or at a
    program header right after NOP padding (agl packages lay programs back to back, so the next one's SPH follows)."""
    start = 0 if stage == "cs" else SPH_SIZE
    for at in range(start, len(code), 16):
        word = code[at : at + 16]
        if word == bytes(16):
            return code[:at]
        after_nop = at > start and int.from_bytes(code[at - 16 : at - 14], "little") == NOP_LOW16
        if after_nop and sph_stage(word):
            return code[:at]
    return code


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--romfs", type=Path, default=DEFAULT_ROMFS)
    ap.add_argument("--out", type=Path, default=ROOT / "build/shaders")
    ap.add_argument("--exefs", type=Path, default=Path(os.environ.get("AOER_GAME", "game")) / "exefs")
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    rows, seen, stages, pairs = [], set(), Counter(), set()
    total = 0
    for index, stage, ctl, blob in elliot_stages(args.romfs):
        total += 1
        if (sph_stage(blob) or "cs") != stage:
            raise ValueError(f"Shader stage mismatch at {index}")
        code = trim(blob, stage)
        key = hashlib.sha1(ctl + code).hexdigest()
        if key in seen:
            continue
        seen.add(key)
        stages[stage] += 1
        for ext, data in (("ctl", ctl), ("code", code), ("c1", constants(ctl, blob))):
            if data:
                path = args.out / f"{key}.{ext}"
                if not path.exists() or path.read_bytes() != data:
                    path.write_bytes(data)
        rows.append((key, stage, len(code), "Elliot-Switch2.ucas", index))
    if total != 101934:
        raise ValueError(f"Unexpected shader count {total}")
    # UE shader maps list permutations, not linked pairs. pipeline_pairs.py records
    # each independent stage to avoid building invalid cross-products.
    with (args.out / "index.csv").open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(("sha1", "stage", "code_bytes", "source", "program"))
        w.writerows(rows)
    with (args.out / "pairs.csv").open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(("vs", "ps"))
        w.writerows(sorted(pairs))
    counts = ", ".join(f"{s} {n}" for s, n in stages.most_common())
    print(f"{len(rows)} distinct stages ({len(pairs)} vs+ps pairs): {counts}")


if __name__ == "__main__":
    main()
