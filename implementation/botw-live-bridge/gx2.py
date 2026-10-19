"""The Wii U's texture layout (GX2), read only: a texture of a BFRES file (FTEX) as RGBA pixels.

The game keeps its textures tiled for the GPU. This undoes AMD's R600 address computation (addrlib) for the
2D tiled thin modes the game's item icons use (tile mode 4), with 2 pipes and 4 banks as on the Wii U, and for
linear surfaces. Formats: RGBA8 (0x1a, 0x41a) and the block-compressed BC1, BC3 (0x31, 0x33 and their sRGB 0x431,
0x433). Used by item_icons.py; nothing of the game's is kept in the project.
"""
import functools, struct

PIPES, BANKS, GROUP_BITS, PIPE_BITS, BANK_BITS = 2, 4, 8, 1, 2


def _pixel_index(x, y, bpp):
    """The place of a pixel (or a block) within an 8x8 micro tile, for a thin tile mode."""
    if bpp == 8:
        bits = (x & 1, (x & 2) >> 1, (x & 4) >> 2, (y & 2) >> 1, y & 1, (y & 4) >> 2)
    elif bpp == 16:
        bits = (x & 1, (x & 2) >> 1, (x & 4) >> 2, y & 1, (y & 2) >> 1, (y & 4) >> 2)
    elif bpp in (32, 96):
        bits = (x & 1, (x & 2) >> 1, y & 1, (x & 4) >> 2, (y & 2) >> 1, (y & 4) >> 2)
    elif bpp == 64:
        bits = (x & 1, y & 1, (x & 2) >> 1, (x & 4) >> 2, (y & 2) >> 1, (y & 4) >> 2)
    else:  # 128
        bits = (y & 1, x & 1, (x & 2) >> 1, (x & 4) >> 2, (y & 2) >> 1, (y & 4) >> 2)
    return sum(b << i for i, b in enumerate(bits))


def _pipe(x, y):
    return ((y >> 3) ^ (x >> 3)) & 1


def _bank(x, y):
    return (((y // (16 * PIPES)) ^ (x >> 3)) & 1) | 2 * (((y // (8 * PIPES)) ^ (x >> 4)) & 1)


def _macro_tiled(x, y, bpp, pitch, height, tile_mode, pipe_swizzle, bank_swizzle):
    """The byte address of an element in a 2D tiled thin surface (tile modes 4-6), sample 0, slice 0."""
    element = bpp * _pixel_index(x, y, bpp)  # bits
    bank_pipe = _pipe(x, y) + PIPES * _bank(x, y)
    rotation = PIPES * ((BANKS >> 1) - 1)
    bank_pipe ^= pipe_swizzle + PIPES * bank_swizzle
    bank_pipe %= PIPES * BANKS
    pipe, bank = bank_pipe % PIPES, bank_pipe // PIPES
    macro_pitch, macro_height = 8 * BANKS, 8 * PIPES
    if tile_mode == 5:
        macro_pitch, macro_height = macro_pitch >> 1, macro_height * 2
    elif tile_mode == 6:
        macro_pitch, macro_height = macro_pitch >> 2, macro_height * 4
    macro_bytes = (bpp * macro_height * macro_pitch + 7) // 8
    macro_offset = (x // macro_pitch + (pitch // macro_pitch) * (y // macro_height)) * macro_bytes
    total = element // 8 + (macro_offset >> (PIPE_BITS + BANK_BITS))
    group_mask = (1 << GROUP_BITS) - 1
    high = (total & ~group_mask) << (PIPE_BITS + BANK_BITS)
    return (bank << (PIPE_BITS + GROUP_BITS)) | (pipe << GROUP_BITS) | (total & group_mask) | high


def _bc_colour(c0, c1, bits, four_colours, alpha_from_bits):
    def rgb(c):
        return ((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)
    a, b = rgb(c0), rgb(c1)
    if four_colours:
        table = [a + (255,), b + (255,), tuple((2 * p + q) // 3 for p, q in zip(a, b)) + (255,), tuple((p + 2 * q) // 3 for p, q in zip(a, b)) + (255,)]
    else:
        table = [a + (255,), b + (255,), tuple((p + q) // 2 for p, q in zip(a, b)) + (255,), (0, 0, 0, 0 if alpha_from_bits else 255)]
    return [table[(bits >> (2 * i)) & 3] for i in range(16)]


def _bc_alpha(block):
    a0, a1 = block[0], block[1]
    if a0 > a1:
        table = [a0, a1] + [((6 - i) * a0 + (i + 1) * a1) // 7 for i in range(6)]
    else:
        table = [a0, a1] + [((4 - i) * a0 + (i + 1) * a1) // 5 for i in range(4)] + [0, 255]
    bits = int.from_bytes(block[2:8], 'little')
    return [table[(bits >> (3 * i)) & 7] for i in range(16)]


@functools.lru_cache(maxsize=64)
def _addresses(w, h, bpp, pitch, tile_mode, pipe_swizzle, bank_swizzle):
    """Each element's byte address, row by row (the same for every texture of the same shape: computed once)."""
    if tile_mode in (4, 5, 6):
        return tuple(_macro_tiled(x, y, bpp, pitch, h, tile_mode, pipe_swizzle, bank_swizzle) for y in range(h) for x in range(w))
    if tile_mode in (0, 1):
        return tuple((y * pitch + x) * (bpp // 8) for y in range(h) for x in range(w))
    raise ValueError(f'tile mode {tile_mode}')


def decode(ftex):
    """(width, height, RGBA bytes) of the first mip level of an FTEX section (bytes from its magic)."""
    assert ftex[:4] == b'FTEX', ftex[:4]
    words = struct.unpack('>16I', ftex[4:68])
    _, width, height, _, _, fmt, _, _, size, _, _, _, tile_mode, swizzle, _, pitch = words
    data_at = 0xB0 + struct.unpack('>i', ftex[0xB0:0xB4])[0]
    data = ftex[data_at:data_at + size]
    base = fmt & 0xFF
    block = base in (0x31, 0x33)
    bpp = {0x1a: 32, 0x31: 64, 0x33: 128}[base]
    w, h = ((width + 3) // 4, (height + 3) // 4) if block else (width, height)
    pipe_swizzle, bank_swizzle = (swizzle >> 8) & 1, (swizzle >> 9) & 3
    step = bpp // 8
    elements = [data[at:at + step] for at in _addresses(w, h, bpp, pitch, tile_mode, pipe_swizzle, bank_swizzle)]
    out = bytearray(width * height * 4)
    if not block:
        for i, e in enumerate(elements):
            x, y = i % w, i // w
            out[(y * width + x) * 4:(y * width + x) * 4 + 4] = e
        return width, height, bytes(out)
    for i, e in enumerate(elements):
        bx, by = i % w, i // w
        if base == 0x31:
            c0, c1, bits = struct.unpack('<HHI', e)
            pixels = _bc_colour(c0, c1, bits, c0 > c1, True)
        else:
            alpha = _bc_alpha(e[:8])
            c0, c1, bits = struct.unpack('<HHI', e[8:])
            pixels = [p[:3] + (a,) for p, a in zip(_bc_colour(c0, c1, bits, True, False), alpha)]
        for k, p in enumerate(pixels):
            x, y = bx * 4 + k % 4, by * 4 + k // 4
            if x < width and y < height:
                out[(y * width + x) * 4:(y * width + x) * 4 + 4] = bytes(p)
    return width, height, bytes(out)
