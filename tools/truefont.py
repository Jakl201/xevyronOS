"""Writes the typefaces of Xevyron OS as TrueType files, for programs from elsewhere that cannot read .nvf: python tools/truefont.py FOLDER

The outlines are those of tools/novafont.py; both formats use curves with one control point, so nothing is lost but fractions of a unit. The families are called Xevyron Sans, in
five weights, and Xevyron Mono, in two. The sans face contains signs from JetBrains Mono, so all of them are under the SIL Open Font License; it is written next to them."""
import os, shutil, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import novafont

NOTICE = 'Copyright 2020 The JetBrains Mono Project Authors (https://github.com/JetBrains/JetBrainsMono). Copyright 2022 The Noto Project Authors (https://github.com/notofonts/latin-greek-cyrillic). Changed for Xevyron OS. Letters of the sans face: Aileron by Sora Sagano, CC0.'
LICENCE = 'This Font Software is licensed under the SIL Open Font License, Version 1.1. This license is available with a FAQ at: https://scripts.sil.org/OFL'
FACES = {'light': ('Xevyron Sans', 'Light', 300), 'regular': ('Xevyron Sans', 'Regular', 400), 'medium': ('Xevyron Sans', 'Medium', 500), 'semibold': ('Xevyron Sans', 'SemiBold', 600),
         'bold': ('Xevyron Sans', 'Bold', 700), 'mono': ('Xevyron Mono', 'Regular', 400), 'monobold': ('Xevyron Mono', 'Bold', 700)}
DATE = 3850070400 # seconds since 1904: 2026-01-01. The same files every time

def outline(contours):
    """-> (the glyph's bytes, its box)"""
    cs = [[(round(x), round(y), on) for x, y, on in c] for c in contours if c]; cs = [[p for i, p in enumerate(c) if len(c) == 1 or p[:2] != c[i-1][:2] or p[2] != c[i-1][2]] for c in cs]; cs = [c for c in cs if len(c) > 2]
    if not cs: return b'', (0, 0, 0, 0)
    pts = [p for c in cs for p in c]; box = (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)); ends, n = [], -1
    for c in cs: n += len(c); ends.append(n)
    flags, xs, ys = bytearray(), b'', b''; px = py = 0
    for x, y, on in pts:
        f = 1 if on else 0
        for d, short, same in ((x - px, 2, 16), (y - py, 4, 32)):
            if d == 0: f |= same; b = b''
            elif -256 < d < 256: f |= short | (same if d > 0 else 0); b = bytes([abs(d)])
            else: b = struct.pack('>h', d)
            if short == 2: xs += b
            else: ys += b
        flags.append(f); px, py = x, y
    g = struct.pack('>5h', len(cs), *box) + struct.pack('>%dH' % len(ends), *ends) + b'\0\0' + bytes(flags) + xs + ys
    return g + b'\0' * (-len(g) % 4), box

def cmap(codes):
    """Format 4: runs of characters whose glyphs follow each other. codes: {character: glyph}"""
    runs = []
    for c, g in sorted(codes.items()):
        if runs and c == runs[-1][1] + 1 and g - c == runs[-1][2]: runs[-1][1] = c
        else: runs.append([c, c, g - c])
    if not runs or runs[-1][1] != 0xFFFF: runs.append([0xFFFF, 0xFFFF, 1])
    n = len(runs); two = 2 ** (n.bit_length() - 1); pack = lambda v: struct.pack('>%dH' % n, *(x & 0xFFFF for x in v))
    body = struct.pack('>4H', n * 2, two * 2, two.bit_length() - 1, (n - two) * 2) + pack(r[1] for r in runs) + b'\0\0' + pack(r[0] for r in runs) + pack(r[2] for r in runs) + pack([0] * n)
    sub = struct.pack('>3H', 4, len(body) + 6, 0) + body
    return struct.pack('>2H', 0, 2) + struct.pack('>2HI', 0, 3, 20) + struct.pack('>2HI', 3, 1, 20) + sub

def names(family, style):
    full = family + ('' if style == 'Regular' else ' ' + style); own = style in ('Regular', 'Bold') # older programs know families of four faces only
    n = {0: NOTICE, 1: family if own else full, 2: style if own else 'Regular', 3: 'Xevyron OS: ' + full, 4: full, 5: 'Version 1.000', 6: family.replace(' ', '') + '-' + style, 13: LICENCE, 14: 'https://scripts.sil.org/OFL'}
    if not own: n.update({16: family, 17: style})
    recs, data = b'', b''
    for k, s in sorted(n.items()): s = s.encode('utf-16-be'); recs += struct.pack('>6H', 3, 1, 0x409, k, len(s), len(data)); data += s
    return struct.pack('>3H', 0, len(n), 6 + len(recs)) + recs + data

def kern(pairs, glyph):
    ks = sorted((glyph[a], glyph[b], v) for (a, b), v in pairs.items() if a in glyph and b in glyph and v)
    if not ks: return None
    n = len(ks); two = 2 ** (n.bit_length() - 1)
    return struct.pack('>2H', 0, 1) + struct.pack('>7H', 0, 14 + 6 * n, 1, n, two * 6, two.bit_length() - 1, (n - two) * 6) + b''.join(struct.pack('>2Hh', *k) for k in ks)

def checksum(b): b += b'\0' * (-len(b) % 4); return sum(struct.unpack('>%dI' % (len(b) // 4), b)) & 0xFFFFFFFF

def make(face):
    """-> the bytes of the .ttf"""
    f = novafont.FACES[face](); family, style, weight = FACES[face]; bold = style == 'Bold'; fixed = bool(f['mono']); chars = sorted(f['glyphs'])
    box = [(80, 0, 1), (80, 700, 1), (420, 700, 1), (420, 0, 1)]; hole = [(130, 50, 1), (370, 50, 1), (370, 650, 1), (130, 650, 1)] # for a character that is missing
    glyphs = [(f['mono'] or 500, [box, hole])] + [f['glyphs'][c] for c in chars]; glyph = {c: i for i, c in enumerate(chars, 1)}
    glyf, loca, hmtx, boxes, adv, points, contours = b'', [0], b'', [], [], 0, 0
    for a, cs in glyphs:
        g, b = outline(cs); a = max(0, round(a)); glyf += g; loca.append(len(glyf)); hmtx += struct.pack('>Hh', a, b[0]); adv.append(a)
        if g: boxes.append((b, a)); k = struct.unpack('>h', g[:2])[0]; contours = max(contours, k); points = max(points, struct.unpack('>H', g[8 + 2 * k:10 + 2 * k])[0] + 1)
    x0, y0, x1, y1 = min(b[0] for b, _ in boxes), min(b[1] for b, _ in boxes), max(b[2] for b, _ in boxes), max(b[3] for b, _ in boxes); n = len(glyphs)
    space = f['glyphs'][32][0]; top, low = max(f['asc'], y1), max(-f['desc'], -y0)
    os2 = struct.pack('>HhHHH', 4, round(sum(adv) / n), weight, 5, 0) + struct.pack('>10h', 650, 600, 0, 75, 650, 600, 0, 350, 50, round(f['xh'] * .6)) + struct.pack('>h', 0) + bytes([2, 0, 0, 9 if fixed else 0, 0, 0, 0, 0, 0, 0])
    os2 += struct.pack('>4I', 7, 0, 0, 0) + b'XEVY' + struct.pack('>3H', (32 if bold else 64 if weight == 400 else 0) | 128, chars[0], min(chars[-1], 0xFFFF)) + struct.pack('>3h', f['asc'], f['desc'], 0) + struct.pack('>2H', top, low)
    os2 += struct.pack('>2I', 1, 0) + struct.pack('>2h', f['xh'], f['cap']) + struct.pack('>3H', 0, 32, 2)
    tables = {b'OS/2': os2, b'cmap': cmap(glyph), b'glyf': glyf, b'hmtx': hmtx, b'loca': struct.pack('>%dI' % len(loca), *loca), b'name': names(family, style), b'maxp': struct.pack('>I14H', 0x10000, n, points, contours, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0)[:32],
              b'head': struct.pack('>4I2H2q4h2H3h', 0x10000, 0x10000, 0, 0x5F0F3CF5, 3, 1000, DATE, DATE, x0, y0, x1, y1, bold, 8, 2, 1, 0),
              b'hhea': struct.pack('>I3hH3h', 0x10000, f['asc'], f['desc'], 0, max(adv), min(b[0] for b, _ in boxes), min(a - b[2] for b, a in boxes), x1) + struct.pack('>8hH', 1, 0, 0, 0, 0, 0, 0, 0, n),
              b'post': struct.pack('>2I2h5I', 0x30000, 0, -100, 50, fixed, 0, 0, 0, 0)}
    if (k := kern(f['kern'], glyph)): tables[b'kern'] = k
    m = len(tables); two = 2 ** (m.bit_length() - 1); at = 12 + 16 * m; dirs, data = b'', b''
    for t, b in sorted(tables.items()): dirs += t + struct.pack('>3I', checksum(b), at + len(data), len(b)); data += b + b'\0' * (-len(b) % 4)
    out = bytearray(struct.pack('>I4H', 0x10000, m, two * 16, two.bit_length() - 1, (m - two) * 16) + dirs + data); i = dirs.index(b'head'); head = struct.unpack('>I', dirs[i + 8:i + 12])[0]
    out[head + 8:head + 12] = struct.pack('>I', (0xB1B0AFBA - checksum(bytes(out))) & 0xFFFFFFFF)
    return bytes(out)

def write(folder):
    """-> the paths of the files"""
    os.makedirs(folder, exist_ok=True); out = []
    for face, (family, style, _) in FACES.items():
        p = '%s/%s-%s.ttf' % (folder, family.replace(' ', ''), style); open(p, 'wb').write(make(face)); out.append(p)
    shutil.copyfile(os.path.join(novafont.ROOT, 'assets', 'fonts', 'OFL.txt'), folder + '/OFL.txt'); return out

if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1].startswith('-'): sys.exit(__doc__)
    for p in write(sys.argv[1]): print('%s, %d bytes' % (p, os.path.getsize(p)))
