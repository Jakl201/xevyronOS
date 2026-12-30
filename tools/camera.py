"""A camera at USB that exists only here. It describes itself as real ones do (USB Video Class 1.0 to 1.5) and sends pictures that a test can
recognize. The model of the USB controller uses the same descriptions; for QEMU the class Camera speaks the protocol of usb-redir, in which one
computer lends its USB devices to another one. No camera of this computer is ever touched."""
import io, socket, struct, threading, time

FULL, HIGH, SUPER = 1, 2, 3
GUID = {k: k.upper().encode() + bytes.fromhex('0000100080 0000aa00389b71') for k in ('yuy2', 'nv12')}; GUID['heat'] = b'D3DFMT_L' + bytes(8)
def interval(fps): return round(10_000_000 / fps)
def d(kind, *parts):
    b = b''.join(p if isinstance(p, bytes) else bytes([p]) for p in parts); return bytes([len(b) + 2, kind]) + b
def u16(v): return struct.pack('<H', v)
def u32(v): return struct.pack('<I', v)

def size_of(kind, w, h): return w * h * 2 if kind in ('yuy2', 'jpeg') else w * h * 3 // 2
def formats(what):
    """what: [(kind, [(width, height, [rates])])]; a rate can also be a tuple (lowest, highest)"""
    b = b''
    for f, (kind, sizes) in enumerate(what, 1):
        jpeg, other = kind == 'jpeg', kind == 'h264'
        b += d(0x24, 6, f, len(sizes), 1, 1, 0, 0, 0, 0) if jpeg else d(0x24, 16, f, len(sizes), b'H264' + GUID['yuy2'][4:], 16, 1, 0, 0, 0, 0, 1) if other else d(0x24, 4, f, len(sizes), GUID[kind], 16 if kind == 'yuy2' else 12, 1, 0, 0, 0, 0)
        for i, (w, h, rates) in enumerate(sizes, 1):
            each = b''.join(u32(interval(r)) for r in rates) if not isinstance(rates, tuple) else u32(interval(rates[1])) + u32(interval(rates[0])) + u32(1); first = interval(rates[0] if not isinstance(rates, tuple) else rates[1]); n = len(rates) if not isinstance(rates, tuple) else 0
            b += d(0x24, 17, i, 0, u16(w), u16(h), u32(1000), u32(9000), u32(first), n, u32(0), each) if other else d(0x24, 7 if jpeg else 5, i, 0, u16(w), u16(h), u32(size_of(kind, w, h) * 8 * 5), u32(size_of(kind, w, h) * 8 * 30), u32(size_of(kind, w, h)), u32(first), n, each)
        b += d(0x24, 13, 1, 1, 4)
    return b
def config(what, speed=HIGH, bulk=False, version=0x100, settings=(128, 512, 1024, 0x0B00, 0x0B20, 0x0C00, 0x13FC, 0x1400), first=0, burst=0, mult=0, bytes_=None, every=1, status=True, whole=True):
    """Two interfaces, one to control it and one that sends. settings: wMaxPacketSize of each alternate setting"""
    vc, vs = first, first + 1; inner = d(0x24, 2, 1, u16(0x201), 0, 0, bytes(6), 3, u16(0) + b'\0') + d(0x24, 5, 2, 1, u16(0), 2, u16(0x7F), 0) + d(0x24, 3, 3, u16(0x101), 0, 2, 0)
    b = d(11, vc, 2, 14, 3, 0, 0) + d(4, vc, 0, 1 if status else 0, 14, 1, 1 if version >= 0x150 else 0, 0) + d(0x24, 1, u16(version), u16(13 + len(inner)), u32(6_000_000), 1, vs) + inner
    if status: b += d(5, 0x83, 3, u16(16), 6 if speed != FULL else 32) + (d(0x30, 0, 0, u16(16)) if speed == SUPER else b'') + d(0x25, 3, u16(16))
    f = formats(what); more = lambda: d(0x30, burst, 0 if bulk else mult, u16(0 if bulk else bytes_ or 1024 * (burst + 1) * (mult + 1))) if speed == SUPER else b''
    b += d(4, vs, 0, 1 if bulk else 0, 14, 2, 0, 0) + d(0x24, 1, len(what), u16(13 + len(what) + len(f)), 0x81, 0, 3, 0, 0, 0, 1, bytes(len(what))) + f
    if bulk: b += d(5, 0x81, 2, u16({FULL: 64, HIGH: 512, SUPER: 1024}[speed]), 0) + more()
    else:
        for n, m in enumerate(settings, 1): b += d(4, vs, n, 1, 14, 2, 0, 0) + d(5, 0x81, 5, u16(m), every) + more()
    return struct.pack('<BBHBBBBB', 9, 2, 9 + len(b), first + 2, 1, 0, 0x80, 250) + b if whole else b
def device(speed, vid=0x046D, pid=0x7E57, texts=True): return struct.pack('<BBHBBBBHHHBBBB', 18, 1, {FULL: 0x110, SUPER: 0x300}.get(speed, 0x200), 0xEF, 2, 1, 9 if speed == SUPER else 64, vid, pid, 0x21, 1 if texts else 0, 2 if texts else 0, 0, 1)

class Stream:
    """What a camera does while it is on: pictures become payloads, each with a header. `odd` are the habits of the less well made ones:
    no_end (it never says that a picture is complete), no_turn (one bit that should change with every picture does not), stray (something after the end),
    gaps (packets that vanish without a word: the end of a picture, or all between its first packet and the picture after the next one)"""
    def __init__(s, picture, payload, odd=()): s.picture, s.payload, s.odd, s.number, s.left, s.turn = picture, payload, odd, 0, None, 0
    def begin(s): s.left = memoryview(s.picture(s.number)); s.number += 1; s.turn ^= 'no_turn' not in s.odd
    def next(s): # the next payload of the picture that is on its way, None: it is complete
        if s.left is None: return None
        k = min(len(s.left), s.payload - 12); end = k == len(s.left); b = bytes([12, 0x8C | s.turn | (2 if end and 'no_end' not in s.odd else 0)]) + bytes(10) + s.left[:k]; s.left = None if end else s.left[k:]
        if 'gaps' in s.odd and s.number % 8 == 6 and end: return bytes(0)
        if 'gaps' in s.odd and s.number % 8 == 3 and k == s.payload - 12 and not end: s.begin(); s.begin()
        return b

class Control:
    """Requests to the interface that sends: both sides agree on a format. `answer` returns bytes, or None to refuse"""
    def __init__(s, what, version=0x100, payload=lambda bytes_a_second: 3060, refuses=()): s.what, s.length, s.payload, s.refuses = what, 48 if version >= 0x150 else 34 if version >= 0x110 else 26, payload, refuses; s.probe = s.agreed = None; s.wrong = []
    def mode(s, p): f, n = p[2], p[3]; kind, sizes = s.what[f - 1]; w, h, _ = sizes[n - 1]; return kind, w, h, struct.unpack_from('<I', p, 4)[0]
    def answer(s, typ, req, val, n, data):
        if typ == 0x21 and req == 1 and val in (0x100, 0x200):
            if len(data) != s.length: s.wrong.append('%d bytes instead of %d' % (len(data), s.length)); return None
            f, k = data[2], data[3]
            if not 0 < f <= len(s.what) or not 0 < k <= len(s.what[f - 1][1]): s.wrong.append('format %d, size %d' % (f, k)); return None
            kind, w, h, every = s.mode(data); rates = s.what[f - 1][1][k - 1][2]; good = interval(rates[1]) <= every <= interval(rates[0]) if isinstance(rates, tuple) else every in [interval(r) for r in rates]
            if not good: s.wrong.append('a rate that it does not have: %d' % every)
            full = size_of(kind, w, h); p = bytearray(data); p[18:22] = u32(full); p[22:26] = u32(s.payload(full * 10_000_000 // max(every, 1) // (6 if kind == 'jpeg' else 1)))
            if val == 0x100: s.probe = bytes(p); return b''
            if s.probe is None or data != s.probe: s.wrong.append('it commits to something else than was agreed on')
            s.agreed = s.probe; return b''
        if typ == 0xA1 and req == 0x81 and val == 0x100 and s.probe: return s.probe[:n]
        s.wrong.append('request %02x %02x %04x' % (typ, req, val)); return None

# ---------------------------------------------------------------- pictures
COLORS = [(255, 255, 255), (230, 220, 20), (20, 200, 220), (20, 180, 40), (210, 30, 200), (220, 30, 30), (30, 40, 220), (0, 0, 0)]
def scene(n, w, h):
    """Eight bars of color; below them the number of the picture as eight black or white fields"""
    from PIL import Image, ImageDraw
    im = Image.new('RGB', (w, h)); g = ImageDraw.Draw(im)
    for i, c in enumerate(COLORS): g.rectangle((i * w // 8, 0, (i + 1) * w // 8 - 1, h * 3 // 4), fill=c); g.rectangle((i * w // 8, h * 3 // 4, (i + 1) * w // 8 - 1, h), fill=(255,) * 3 if n >> i & 1 else (0,) * 3)
    return im
def yuv(im):
    from PIL import Image
    y, cb, cr = im.convert('YCbCr').split(); w, h = im.size; r = lambda p, lo, k: p.point([round(lo + v * k / 255) for v in range(256)]).tobytes() # the narrow range that cameras use
    return r(y, 16, 219), lambda size: (r(cb.resize(size, Image.BOX), 16, 224), r(cr.resize(size, Image.BOX), 16, 224))
def encode(kind, im, tables=False):
    if kind == 'jpeg':
        b = io.BytesIO(); im.save(b, 'JPEG', quality=85, subsampling=1); j = b.getvalue(); out = b''; at = 0
        while not tables and j[at + 1] != 0xDA: # most cameras leave out the Huffman tables, which are always the same
            n = 2 if j[at + 1] == 0xD8 else 2 + (j[at + 2] << 8 | j[at + 3]); out += j[at:at + n] if j[at + 1] != 0xC4 else b''; at += n
        return out + j[at:]
    y, half = yuv(im); w, h = im.size
    if kind == 'yuy2': cb, cr = half((w // 2, h)); b = bytearray(w * h * 2); b[0::2] = y; b[1::4] = cb; b[3::4] = cr; return bytes(b)
    cb, cr = half((w // 2, h // 2)); b = bytearray(w * h // 2); b[0::2] = cb; b[1::2] = cr; return y + bytes(b)
def number_of(im):
    """What scene() has written into a picture, and how far its colors are from the real ones"""
    w, h = im.size; at = lambda i, k: im.getpixel((int((i + .5) * w / 8), int(h * k)))
    return sum((sum(at(i, .88)) > 380) << i for i in range(8)), max(abs(a - b) for i, c in enumerate(COLORS) for a, b in zip(at(i, .4), c))

USUAL = [('jpeg', [(640, 480, [30, 15]), (1280, 720, [30]), (320, 240, [30])]), ('yuy2', [(640, 480, [15]), (320, 240, [30, 15])])]
class Camera:
    """For QEMU: args() are its options; plug() and pull() at any time. QEMU takes about 2,000 packets in a second from a camera, not the 8,000 of every=1 (a packet each 0.125 ms), and throws the others away without a word.
    So the usual one here sends each millisecond (every=4). The model of the hardware has the fast ones."""
    def __init__(s, what=USUAL, speed=HIGH, bulk=False, version=0x100, name='Test Camera HD', odd=(), vid=0x046D, pid=0x7E57, tables=False, raw=None, plugged=True, **more):
        s.what, s.speed, s.bulk, s.odd, s.name, s.tables, s.plugged = what, speed, bulk, odd, name, tables, plugged; more.setdefault('every', 1 if speed == FULL else 4); s.config = raw or config(what, speed, bulk, version, **more); s.device = device(speed, vid, pid)
        s.step = (.000125 if speed != FULL else .001) * 2 ** (more.get('every', 1) - 1); loads = sorted((m & 0x7FF) * (1 + (m >> 11 & 3)) for m in more.get('settings', (128, 512, 1024, 0x0B00, 0x0B20, 0x0C00, 0x13FC, 0x1400))); s.control = Control(what, version, (lambda r: 16384) if bulk else (lambda r: next((l for l in loads if l / s.step > r * 1.3), loads[-1])))
        s.sent = 0; s.began = 0; s.on = False; s.alt = 0; s.errors = []; s.lose = 0; s.cache = {}; s.link = None; s.out = threading.Lock(); s.turn = 0
        s.listen = socket.create_server(('127.0.0.1', 0)); s.port = s.listen.getsockname()[1]; threading.Thread(target=s.serve, daemon=True).start()
    def args(s, name='cam', bus='xhci.0', port=None): return ['-chardev', 'socket,id=%s,host=127.0.0.1,port=%d' % (name, s.port), '-device', 'usb-redir,id=%s-dev,chardev=%s,bus=%s%s' % (name, name, bus, ',port=%d' % port if port else '')]
    # ---- messages: kind, length, id, then what belongs to it
    def send(s, kind, body=b'', id=0):
        with s.out:
            try: s.link.sendall(struct.pack('<IIQ' if s.wide else '<III', kind, len(body), id) + body)
            except OSError: s.on = False
    def get(s, n):
        b = b''
        while len(b) < n:
            k = s.link.recv(n - len(b))
            if not k: raise EOFError
            b += k
        return b
    def serve(s):
        while True:
            try: s.link, _ = s.listen.accept()
            except OSError: return
            s.wide = False
            try:
                s.link.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); s.send(0, b'camera.py'.ljust(64, b'\0') + u32(1 << 1 | 1 << 4 | 1 << 5 | 1 << 6))
                while True:
                    kind, n, id = struct.unpack('<IIQ' if s.wide else '<III', s.get(16 if s.wide else 12)); s.message(kind, id, s.get(n))
            except (EOFError, OSError): s.on = False
            except Exception as e: s.errors.append(repr(e)); s.on = False; s.link.close()
    def interfaces(s): return [(c[2], c[5], c[6], c[7]) for c in s.parts(4) if not c[3]]
    def parts(s, kind):
        i = 0
        while i + 1 < len(s.config) and s.config[i] >= 2:
            if s.config[i + 1] == kind: yield s.config[i:i + s.config[i]]
            i += s.config[i]
    def tell(s):
        f = (s.interfaces() + [(0, 0, 0, 0)] * 32)[:32]; s.send(4, u32(len(s.interfaces())) + b''.join(bytes(x[k] for x in f) for k in range(4)))
        kind, every, iface, most = [255] * 32, [0] * 32, [0] * 32, [0] * 32; kind[0] = kind[16] = 0; most[0] = most[16] = 64; at = None; i = 0
        while i < len(s.config):
            c = s.config[i:i + s.config[i]]; i += len(c)
            if c[1] == 4: at = c
            if c[1] == 5 and at[3] == (s.alt if at[6] == 2 and not s.bulk else 0): k = (c[2] & 0x80) >> 3 | c[2] & 15; kind[k], every[k], iface[k], most[k] = c[3] & 3, c[6], at[2], c[4] | c[5] << 8
        s.send(5, bytes(kind + every + iface) + b''.join(map(u16, most)))
    def plug(s): s.plugged = True; s.tell(); s.send(1, struct.pack('<BBBBHHH', {FULL: 1, HIGH: 2, SUPER: 3}[s.speed], 0xEF, 2, 1, *struct.unpack_from('<HH', s.device, 8), 0x21))
    def pull(s): s.plugged = False; s.on = False; s.alt = 0; s.send(2)
    def message(s, kind, id, b):
        if kind == 0: s.wide = bool(struct.unpack_from('<I', b, 64)[0] >> 5 & 1) if len(b) >= 68 else False; s.plugged and s.plug()
        elif kind == 3: s.on = False; s.alt = 0
        elif kind == 6: s.on = False; s.alt = 0; s.tell(); s.send(8, bytes([0, b[0]]), id)
        elif kind == 7: s.send(8, bytes([0, 1]), id)
        elif kind == 9: s.on = False; s.alt = b[1] if b[0] == s.interfaces()[-1][0] else s.alt; s.tell(); s.send(11, bytes([0, b[0], b[1]]), id)
        elif kind == 10: s.send(11, bytes([0, b[0], s.alt]), id)
        elif kind == 12: s.start(b[0], id)
        elif kind == 13: s.on = False; s.send(14, bytes([0, b[0]]), id)
        elif kind == 15: s.send(17, bytes([0, b[0]]), id)
        elif kind == 16: s.send(17, bytes([0, b[0]]), id)
        elif kind == 21: s.waiting = [w for w in s.waiting if w[0] != id]; s.send(101, struct.pack('<BBHIH', 0x81, 1, 0, 0, 0), id)
        elif kind == 100:
            ep, req, typ, _, val, idx, n = struct.unpack_from('<BBBBHHH', b); a = s.answer(typ, req, val, idx, n, b[10:]); into = typ & 0x80
            s.send(100, struct.pack('<BBBBHHH', ep, req, typ, 0 if a is not None else 4, val, idx, len(a) if into and a else 0 if into or a is None else n) + (a if into and a else b''), id)
        elif kind == 101:
            ep, _, n, _, high = struct.unpack_from('<BBHIH', b); s.waiting.append((id, n | high << 16))
            if not s.on: s.start(ep, None)
        elif kind not in (1, 2, 22, 23, 24): s.errors.append('message %d' % kind)
    waiting = []
    def answer(s, typ, req, val, idx, n, data):
        if typ == 0x80 and req == 6:
            if val >> 8 == 1: return s.device[:n]
            if val >> 8 == 2: return s.config[:n]
            t = {0: '\u0409', 1: 'Tests', 2: s.name}.get(val & 255) if val >> 8 == 3 else None; return None if t is None else d(3, t.encode('utf-16-le'))[:n]
        if typ == 0x02 and req == 1: s.on = False; s.waiting = []; return b''
        if typ & 0x60 == 0x20 and idx == s.interfaces()[-1][0]: return s.control.answer(typ, req, val, n, data)
        return None
    # ---- pictures
    def picture(s, n):
        kind, w, h, _ = s.control.mode(s.control.agreed); k = kind, w, h, n & 255
        if k not in s.cache: s.cache[k] = encode(kind, scene(n & 255, w, h), s.tables)
        return s.cache[k]
    def start(s, ep, id):
        if id is not None: s.send(14, bytes([0, ep]), id)
        if not s.control.agreed: return s.errors.append('it is started without an agreement')
        for n in range(24): s.picture(n) # made before, so the time is right
        s.on = me = object(); s.began += 1; threading.Thread(target=s.run, args=(me, ep), daemon=True).start()
    def run(s, me, ep):
        every = s.control.mode(s.control.agreed)[3] / 1e7; p = struct.unpack_from('<I', s.control.agreed, 22)[0]; st = Stream(lambda n: s.picture(n % 24), p, s.odd); t0 = t = time.perf_counter(); due = t0; n = 0
        while s.on is me: # packets for four milliseconds at once, as a computer would hand them on
            out = []; now = time.perf_counter()
            if now - t > .03: t = now - .03 # this computer was busy with something else. QEMU throws packets away if too many come at once
            while t <= now:
                t += s.step; b = None
                if st.left is None and t >= due: st.begin(); s.sent += 1; due = max(due + every, t - every)
                if s.bulk:
                    if not s.waiting: break
                    b = st.next()
                    if b is None: continue
                    id_, room = s.waiting.pop(0); out.append((101, struct.pack('<BBHIH', ep, 0, len(b) & 0xFFFF, 0, len(b) >> 16) + b, id_)); continue
                b = st.next() or b''; n += 1; lost = s.lose and n % s.lose == 0; out.append((102, struct.pack('<BBH', ep, 3 if lost else 0, 0 if lost else len(b)) + (b'' if lost else b), n))
            with s.out:
                try: s.link.sendall(b''.join(struct.pack('<IIQ' if s.wide else '<III', k, len(b), i) + b for k, b, i in out))
                except OSError: return
            time.sleep(.003)
    def close(s): s.on = False; s.listen.close(); s.link and s.link.close()
