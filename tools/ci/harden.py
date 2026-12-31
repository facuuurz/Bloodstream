"""Makes Windows look for the program's DLLs in system32 alone, never in the folder the program was unpacked to.

python tools/ci/harden.py PROGRAM.exe          sets it
python tools/ci/harden.py PROGRAM.exe --check  only looks

Does what the linker option /DEPENDENTLOADFLAG:0x800 does (learn.microsoft.com/cpp/build/reference/dependentloadflag);
Blood lets no such option through to the linker. One field of the load configuration changes, and the checksum.
"""
import struct, sys

SYSTEM32 = 0x800  # LOAD_LIBRARY_SEARCH_SYSTEM32

def layout(b):
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    if b[pe:pe + 4] != b"PE\0\0": sys.exit("not a Windows program")
    count, size = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
    opt = pe + 24
    if struct.unpack_from("<H", b, opt)[0] != 0x20B: sys.exit("not a 64-bit program")
    rva, length = struct.unpack_from("<II", b, opt + 112 + 10 * 8)  # load configuration directory
    if not rva: sys.exit("the program has no load configuration")
    for i in range(count):
        vsize, va, raw, at = struct.unpack_from("<IIII", b, opt + size + i * 40 + 8)
        if va <= rva < va + max(vsize, raw):
            conf = rva - va + at
            if struct.unpack_from("<I", b, conf)[0] < 0x50: sys.exit("the load configuration is too old")
            return conf + 0x4E, opt + 64  # DependentLoadFlags, CheckSum
    sys.exit("the load configuration lies nowhere")

def checksum(b, at):
    c = bytearray(b); c[at:at + 4] = bytes(4); c += bytes(len(c) % 2)
    total = sum(struct.unpack(f"<{len(c) // 2}H", c))
    while total >> 16: total = (total & 0xFFFF) + (total >> 16)
    return total + len(b)

def main():
    path = sys.argv[1]; b = bytearray(open(path, "rb").read()); flags, check = layout(b)
    if "--check" not in sys.argv:
        struct.pack_into("<H", b, flags, SYSTEM32); struct.pack_into("<I", b, check, checksum(b, check)); open(path, "wb").write(b)
    now = struct.unpack_from("<H", b, flags)[0]
    print(f"{path}: DLLs come from {'system32 only' if now == SYSTEM32 else f'anywhere (flags {now:#x})'}")
    sys.exit(now != SYSTEM32)

if __name__ == "__main__": main()
