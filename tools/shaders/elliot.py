"""Read Elliot's two serialized Unreal shader libraries directly from the local IoStore."""
import ctypes
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/prepare"))
from nup import Nup, is_nup

PREFIX = "Elliot/Content/Paks/Elliot-Switch2"
MAGIC = b"\x34\x12\x76\x98"


class Store:
    def __init__(self, romfs):
        if is_nup(romfs):
            nup = Nup(romfs)
            files = nup.files("romfs")
            toc = nup.read(files[PREFIX + ".utoc"])
            entry = files[PREFIX + ".ucas"]
            if entry.codec:
                raise ValueError("Extract the compressed .ucas before building shaders")
            self.path, self.base, self.size = romfs, entry.offset, entry.size
        else:
            toc = (romfs / (PREFIX + ".utoc")).read_bytes()
            self.path = romfs / (PREFIX + ".ucas")
            self.base, self.size = 0, self.path.stat().st_size
        if toc[:16] != b"-==--==--==--==-" or toc[16] != 8:
            raise ValueError("Unexpected Elliot IoStore version")
        header, count, blocks, stride, _, _, self.block = struct.unpack_from("<7I", toc, 20)
        seeds = struct.unpack_from("<I", toc, 84)[0]
        if stride != 12 or self.block != 65536 or header != 144 or toc[80] & 2:
            raise ValueError("Expected the plain Elliot 1.1.0 IoStore layout")
        offsets = header + count * 12
        self.table = offsets + count * 10 + seeds * 4
        if self.table + blocks * stride > len(toc):
            raise ValueError("Truncated IoStore table")
        self.toc, self.blocks, self.chunks = toc, blocks, {}
        for i in range(count):
            at = header + 12 * i
            key = toc[at:at + 12]
            if key[-1] in (8, 9):
                pos = offsets + 10 * i
                self.chunks[key] = (int.from_bytes(toc[pos:pos + 5], "big"),
                                    int.from_bytes(toc[pos + 5:pos + 10], "big"))

    def read(self, f, key):
        start, size = self.chunks[key]
        first = start // self.block
        stop = (start + size + self.block - 1) // self.block
        if start % self.block or stop > self.blocks or not 0 < size <= 32 << 20:
            raise ValueError(f"Invalid shader chunk range {key.hex()}")
        data = bytearray()
        for i in range(first, stop):
            at = self.table + i * 12
            row = self.toc[at:at + 12]
            off = int.from_bytes(row[:5], "little")
            n = int.from_bytes(row[5:8], "little")
            if row[11] or off + n > self.size or n != min(size - len(data), self.block):
                raise ValueError(f"Unexpected shader block {i}")
            f.seek(self.base + off)
            data.extend(f.read(n))
        if len(data) != size:
            raise ValueError("Short shader chunk")
        return bytes(data)


def library(data):
    if data[:4] != b"\x01\0\0\0":
        raise ValueError("Unsupported shader library format")
    at = 4
    tables = []
    for stride in (20, 20, 12, 8, 8, 16, 4):
        count = struct.unpack_from("<I", data, at)[0]
        at += 4
        end = at + count * stride
        if end > len(data):
            raise ValueError("Truncated shader library")
        tables.append([data[i:i + stride] for i in range(at, end, stride)])
        at = end
    maps, hashes, keys, map_entries, entries, groups, indices = tables
    if at != len(data) or len(maps) != len(map_entries) or len(keys) != len(groups) or len(hashes) != len(entries):
        raise ValueError("Inconsistent shader library")
    return keys, entries, groups, [int.from_bytes(b, "little") for b in indices]


def decoder():
    name = "ooz.dll" if os.name == "nt" else "libooz.so"
    lib = ctypes.CDLL(str(ROOT / "build" / name))
    fn = lib.Kraken_Decompress
    fn.argtypes = (ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t)
    fn.restype = ctypes.c_int
    return fn


def stages(romfs):
    store = Store(romfs)
    decode = decoder()
    pending = {k for k in store.chunks if k[-1] == 9}
    libraries = [k for k in store.chunks if k[-1] == 8]
    if len(libraries) != 2 or len(pending) != 6731:
        raise ValueError("Expected both Elliot 1.1.0 shader libraries and all 6,731 groups")
    with store.path.open("rb") as f:
        for lib in libraries:
            keys, entries, groups, indices = library(store.read(f, lib))
            seen = set()
            for group, key in enumerate(keys):
                pending.discard(key)
                idx, count, length, stored = struct.unpack("<4I", groups[group])
                raw = store.read(f, key)
                if len(raw) != stored or not 0 < length <= 32 << 20 or idx + count > len(indices):
                    raise ValueError(f"Invalid shader group {key.hex()}")
                if stored != length:
                    buf = ctypes.create_string_buffer(length + 128)
                    if decode(raw + bytes(128), stored, buf, length) != length:
                        raise ValueError(f"Could not decompress shader group {key.hex()}")
                    raw = buf.raw[:length]
                members = indices[idx:idx + count]
                if any(index >= len(entries) for index in members):
                    raise ValueError("Out-of-range shader index")
                members.sort(key=lambda j: struct.unpack_from("<I", entries[j], 4)[0] >> 2)
                for offset, index in enumerate(members):
                    end = length if offset + 1 == count else struct.unpack_from("<I", entries[members[offset + 1]], 4)[0] >> 2
                    tag, pos = struct.unpack("<II", entries[index])
                    if tag >> 4 != group or index in seen:
                        raise ValueError(f"Invalid shader index {index} in group {group}")
                    seen.add(index)
                    start = pos >> 2
                    ctl = raw.find(MAGIC, start, end)
                    if ctl < start + 8 or ctl + 0xd8 > end or end > length:
                        raise ValueError(f"Missing NVN control record in {key.hex()} shader {index}")
                    n = struct.unpack_from("<I", raw, ctl + 0x44)[0]
                    code = ctl - 4 - n
                    if code < start + 4 or struct.unpack_from("<I", raw, code - 4)[0] != n:
                        raise ValueError(f"Bad NVN length in {key.hex()} shader {index} ({start}, {ctl}, {n})")
                    yield f"{lib.hex()}/{index}", {0: "vs", 3: "ps", 4: "gs", 5: "cs"}[tag & 15], raw[ctl:ctl+0xd8], raw[code:ctl-4]
            if len(seen) != len(entries):
                raise ValueError("Incomplete shader library")
    if pending:
        raise ValueError("Unreferenced shader groups")
