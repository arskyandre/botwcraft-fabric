"""Prints the memory layout of Havok classes, from the class descriptions the game's program carries.

    python -B havok_layout.py hkpBoxShape hkpWorld ...     (no names: how many there are)

Reads lab/main-data.bin, the game's data area as the bridge saved it in a run, and the player's own exefs/main
for the names. Nothing of the game is written anywhere.
"""
import re
import struct
import sys
import session

BASE = 0x7000000000
TYPES = 'void bool char int8 uint8 int16 uint16 int32 uint32 int64 uint64 real vector4 quaternion matrix3 rotation qstransform matrix4 transform zero pointer functionpointer array inplacearray enum struct simplearray homogeneousarray variant cstring ulong flags half stringptr relarray'.split()


def lz4(src, size):
    out = bytearray(); i = 0
    while i < len(src):
        token = src[i]; i += 1; n = token >> 4
        if n == 15:
            while True:
                b = src[i]; i += 1; n += b
                if b != 255: break
        out += src[i:i + n]; i += n
        if i >= len(src): break
        back = src[i] | src[i + 1] << 8; i += 2; n = token & 15
        if n == 15:
            while True:
                b = src[i]; i += 1; n += b
                if b != 255: break
        n += 4; at = len(out) - back
        out += out[at:at + n] if back >= n else (out[at:] * (n // back + 1))[:n]
    assert len(out) == size
    return out


def image():
    """The main program as it lies in memory, with the data area of the run."""
    d = (session.exe().parent / 'extracted/exefs/main').read_bytes(); flags = struct.unpack_from('<I', d, 12)[0]; img = bytearray()
    for k in range(3):
        fo, mo, size = struct.unpack_from('<3I', d, 16 + 16 * k); packed = struct.unpack_from('<I', d, 0x60 + 4 * k)[0]
        img += b'\0' * (mo - len(img)); img[mo:mo + size] = lz4(d[fo:fo + packed], size) if flags >> k & 1 else d[fo:fo + size]
    data = (session.LAB / 'main-data.bin').read_bytes(); at = 0x1b7a000
    img += b'\0' * (at + len(data) - len(img)); img[at:at + len(data)] = data
    return img, at


def classes():
    d, start = image()
    def text(a):
        a -= BASE
        if not 0 < a < len(d): return None
        m = re.compile(rb'[A-Za-z_][\w:]*(?=\0)').match(d, a)
        return m and m.group().decode()
    found = {}
    for a in range(start, len(d) - 0x50, 8):   # hkClass: name, parent, size, interfaces, enums, count, members, count
        name, parent, size, _, _, _, members, count = struct.unpack_from('<QQiiQiiQ', d, a)[:8]
        members, count = struct.unpack_from('<Qi', d, a + 0x28)
        if not BASE < name < BASE + len(d) or not 0 < size < 0x8000 or not 0 <= count < 200: continue
        if not (label := text(name)) or not label.startswith('hk'): continue
        rows = []
        for k in range(count):
            q = members - BASE + 0x28 * k
            if not 0 < q < len(d) - 0x28: break
            n, c = struct.unpack_from('<QQ', d, q); kind, sub, many, _, off = struct.unpack_from('<BBhHH', d, q + 0x18)
            rows.append((off, text(n), kind, sub, many, c))
        if len(rows) == count and all(r[1] for r in rows): found[BASE + a] = (label, parent, size, rows)
    return found


def main():
    found = classes(); by = {v[0]: v for v in found.values()}
    print(len(by), 'classes')
    name = lambda k: TYPES[k] if k < len(TYPES) else str(k)
    for want in sys.argv[1:]:
        v = by.get(want)
        if not v: print(want, '?'); continue
        up = found.get(v[1])
        print(f'{want} {v[2]:#x}' + (f' : {up[0]}' if up else ''))
        for off, n, kind, sub, many, c in v[3]:
            print(f'  {off:#05x} {n} {name(kind)}' + (f' of {name(sub)}' if sub else '') + (f' {found[c][0]}' if c in found else '') + (f' [{many}]' if many else ''))


if __name__ == '__main__': main()
