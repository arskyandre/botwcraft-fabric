"""The game's BYML files (version 2, big-endian as on the Wii U), read only: dictionaries, lists, texts and numbers.

Used for the game's ActorInfo (weapons.py); the game's files are only read, nothing of them goes into the project.
"""
import struct


def read(data):
    """The file's root as Python values (dict, list, str, int, float, bool, None)."""
    if data[:4] == b'Yaz0':
        from actor_pack import yaz0
        data = yaz0(data)
    assert data[:2] == b'BY', data[:2]
    u32 = lambda at: struct.unpack_from('>I', data, at)[0]
    u24 = lambda at: int.from_bytes(data[at:at + 3], 'big')

    def strings(at):
        if not at:
            return []
        assert data[at] == 0xC2
        count = u24(at + 1)
        offsets = [u32(at + 4 + 4 * i) for i in range(count + 1)]
        return [data[at + offsets[i]:data.index(b'\0', at + offsets[i])].decode('utf-8') for i in range(count)]

    keys, texts = strings(u32(4)), strings(u32(8))

    def value(kind, raw):
        if kind == 0xA0: return texts[raw]
        if kind in (0xC0, 0xC1): return node(raw)
        if kind == 0xD0: return raw != 0
        if kind == 0xD1: return struct.unpack('>i', struct.pack('>I', raw))[0]
        if kind == 0xD2: return struct.unpack('>f', struct.pack('>I', raw))[0]
        if kind == 0xD3: return raw
        if kind in (0xD4, 0xD5): return struct.unpack_from('>q' if kind == 0xD4 else '>Q', data, raw)[0]
        if kind == 0xD6: return struct.unpack_from('>d', data, raw)[0]
        if kind == 0xFF: return None
        raise ValueError(f'node type {kind:#x}')

    def node(at):
        kind, count = data[at], u24(at + 1)
        if kind == 0xC1:
            out = {}
            for i in range(count):
                entry = at + 4 + 8 * i
                out[keys[u24(entry)]] = value(data[entry + 3], u32(entry + 4))
            return out
        if kind == 0xC0:
            types = data[at + 4:at + 4 + count]
            start = at + 4 + ((count + 3) & ~3)
            return [value(types[i], u32(start + 4 * i)) for i in range(count)]
        raise ValueError(f'node type {kind:#x} at {at:#x}')

    return node(u32(12))
