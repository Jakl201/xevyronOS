"""A strict model of a sound card: Intel's High Definition Audio controller, and codecs as they are in laptops and desktops.

Every microphone hears a pattern of its own, so what a program reads says which one it was and whether something is missing."""
from machine import *

BAR = 0xB1210000; FN = 0x1F << 11 | 3 << 8; FRAME = 4; RATE = 48000
AFG = 1; DAC, ADC, MIXER, SELECTOR, PIN = 0, 1, 2, 3, 4
OUT, IN = 1 << 4, 1 << 5

class Node:
    """caps: the parameter 9 without the type. amp: what its amplifiers can do. sound: the first value of its pattern, for a pin that hears something"""
    def __init__(s, kind, links=(), caps=0, amp_in=0, amp_out=0, pin=0, config=0x411111F0, sound=None, plugged=None, ranges=False):
        s.kind, s.links, s.amp_in, s.amp_out, s.pin, s.config, s.sound, s.plugged, s.ranges = kind, list(links), amp_in, amp_out, pin, config, sound, plugged, ranges
        s.caps = caps | (1 << 1 if amp_in else 0) | (1 << 2 if amp_out else 0) | (1 << 3 if amp_in or amp_out else 0) | (1 << 8 if links else 0) | 1 << 10 | 1
        s.power = 3; s.select = 0; s.stream = 0; s.format = 0; s.control = 0; s.gains = {}
AMP = 0x80034040 | 0 # 0 dB at 0x40, 64 steps of 1 dB, can be muted
BOOST = 0x00270300   # 0 to 30 dB in 4 steps
JACK, FIXED, NONE = 0 << 30, 2 << 30, 1 << 30
def config(where, dev, sense=True): return where | dev << 20 | (0 if sense else 1 << 8) | 0x10
def laptop(plugged=False, internal=True):
    """As from Realtek: the converter hears a mixer into which all inputs lead"""
    n = {2: Node(DAC, amp_out=AMP), 0xC: Node(MIXER, [2], amp_in=AMP), 0x14: Node(PIN, [0xC], pin=OUT | 1 << 16, config=config(FIXED, 1), amp_out=AMP), 8: Node(ADC, [0x23], amp_in=AMP), 0x23: Node(MIXER, [0x18, 0x19, 0x1A, 0x12], amp_in=AMP),
         0x18: Node(PIN, pin=IN | 1 << 2 | 0x3700, config=config(JACK, 10), amp_in=BOOST, sound=5000, plugged=plugged), 0x19: Node(PIN, pin=IN | 0x3700, sound=17000), 0x1A: Node(PIN, pin=IN | 1 << 2, config=config(JACK, 8), sound=9000, plugged=False, amp_in=BOOST)}
    if internal: n[0x12] = Node(PIN, pin=IN, config=config(FIXED, 10), sound=1000)
    else: n[0x23].links.pop()
    return n
def desktop(plugged=False, sense=True):
    """A converter with a selector in front of it, whose list of connections contains a range"""
    return {3: Node(DAC, amp_out=AMP), 5: Node(PIN, [3], pin=OUT, config=config(JACK, 0)), 6: Node(ADC, [7], amp_in=AMP), 7: Node(SELECTOR, [8, 9, 10], ranges=True, amp_out=AMP),
            8: Node(PIN, pin=IN | 1 << 2, config=config(JACK, 8, sense), sound=9000, plugged=False), 9: Node(PIN, pin=IN, config=0x411111F0, sound=17000), 10: Node(PIN, pin=IN | 1 << 2 | 0x1000, config=config(JACK, 10, sense), sound=5000, plugged=plugged)}
def direct():
    """Two converters, and the one with the microphone is the second"""
    return {2: Node(DAC), 3: Node(PIN, [2], pin=OUT, config=config(FIXED, 1)), 4: Node(ADC, [6]), 5: Node(ADC, [6, 7], amp_in=AMP), 6: Node(PIN, pin=IN, config=0x411111F0, sound=17000), 7: Node(PIN, pin=IN, config=config(FIXED, 10), sound=1000)}
def deaf(): return {2: Node(DAC), 3: Node(PIN, [2], pin=OUT, config=config(FIXED, 1)), 4: Node(ADC, [5]), 5: Node(PIN, pin=IN)}

class Stream:
    def __init__(s, i): s.i = i; s.ctl = s.sts = s.tag = s.cbl = s.lvi = s.fmt = 0; s.bdl = 0; s.reset = False; s.run = False; s.since = 0; s.base = 0; s.done = 0; s.round = 0

class Card(Machine):
    def __init__(s, codec=laptop, inputs=4, dead_codec=False, crowded=False, **options):
        s.crowded = crowded; s.crowds = 0
        s.nodes = codec(**options); s.inputs = inputs; s.streams = [Stream(i) for i in range(inputs + 4)]; s.crst = False; s.ready = 1 << 62; s.statests = 0; s.intctl = 0; s.program = lambda: None; s.dead_codec = dead_codec
        s.corb = s.rirb = 0; s.corbwp = s.corbrp = s.rirbwp = 0; s.corbctl = s.rirbctl = 0; s.rirbsts = 0; s.played = []; s.commands = []; s.resets = 0; s.asked = 0; s.raised = 0; s.told = False
        s.cfg = {0: 0x8086 | 0xA170 << 16, 4: 0x00100000, 8: 0x04030031, 0xC: 0, 0x10: BAR | 4, 0x14: 0, 0x2C: 0x00008086, 0x34: 0x60, 0x44: 0, 0x60: 0x00800005, 0x64: 0, 0x68: 0, 0x6C: 0}
        super().__init__('hda', ('kernel/drivers/hda.c', 'kernel/drivers/pci.c'), (((ctypes.c_uint32, ctypes.c_uint32), s.cfg_read), ((None, ctypes.c_uint32, ctypes.c_uint32), s.cfg_write), ((None,), s.run_program)))
        ctypes.c_uint64.in_dll(s.lib, 'shim_bar').value = BAR; L = s.lib; L.shim_open.argtypes = [ctypes.c_char_p, ctypes.c_int]; L.shim_sleep.argtypes = [ctypes.c_uint64]
        for f in (L.shim_read, L.shim_write, L.shim_ready): f.restype = ctypes.c_int64
        L.shim_read.argtypes = L.shim_write.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_uint64]
    def run_program(s): s.program(); s.at(s.now + MS, s.over)
    # ---- PCI configuration
    def cfg_read(s, a):
        fn, o = a & 0xFFFF00, a & 0xFC
        if fn == 0x1F << 11: return {0: 0x7A868086, 8: 0x06010011, 0xC: 0x00800000}.get(o, 0)
        return s.cfg.get(o, 0) if fn == FN else 0xFFFFFFFF
    def cfg_write(s, a, v):
        fn, o = a & 0xFFFF00, a & 0xFC
        if fn != FN: return s.bad('PCI: another device is written')
        if o == 0x10: v = v & 0xFFFFC000 | 4
        if o == 4: v = v & 0xFFFF | s.cfg[4] & 0xFFFF0000
        s.cfg[o] = v
    # ---- the controller
    @staticmethod
    def split(o): return o & 0xFFFFFFFF, o >> 32 or 4
    def alive(s, o):
        if s.crst or o == 8: return True
        s.bad('register %x is used while the controller is in reset' % o); return False
    def position(s, x): return max(s.now - x.since, 0) * RATE // S * FRAME if x.run else 0
    def read(s, o):
        o, size = s.split(o)
        if not s.alive(o): return 0
        if o >= 0x80:
            x = s.streams[(o - 0x80) >> 5]; r = o & 0x1F; sts = x.sts
            while s.crowded and (r, size) == (3, 1) and s.q and s.q[0][0] <= s.now + 2000: s.crowds += 1; s.step(s.q[0][0])
            return {(0, 1): x.ctl & 0xFF, (3, 1): sts, (4, 4): (x.base + s.position(x)) % max(x.cbl, 1)}.get((r, size)) if (r, size) in ((0, 1), (3, 1), (4, 4)) else s.bad('stream register %x is read with %d bytes' % (r, size)) or 0
        got = {(0, 2): 4 << 12 | s.inputs << 8 | 1, (8, 4): int(s.crst), (0xE, 2): s.statests if s.now >= s.ready else 0, (0x20, 4): s.intctl, (0x24, 4): s.pending(), (0x48, 2): s.corbwp, (0x4A, 2): s.corbrp, (0x58, 2): s.rirbwp, (0x5D, 1): s.rirbsts}.get((o, size))
        if got is None: s.bad('register %x is read with %d bytes' % (o, size))
        return got or 0
    def tell(s):
        """A message (MSI) is sent when there is something to tell and there was nothing before, not for everything that comes on top"""
        now = s.pending() != 0
        if now and not s.told and s.cfg[0x60] >> 16 & 1: s.raised += 1; s.told = now; s.lib.shim_raise()
        s.told = now
    def pending(s): v = sum(1 << x.i for x in s.streams if x.sts & 4 and x.ctl & 4 and s.intctl >> x.i & 1); return v | (1 << 31 if v else 0)
    def write(s, o, v):
        o, size = s.split(o)
        if not s.alive(o): return
        if o >= 0x80: return s.stream_write(s.streams[(o - 0x80) >> 5], o & 0x1F, size, v)
        if (o, size) == (8, 4):
            if v & 1 and not s.crst: s.crst = True; s.ready = s.now + 600_000; s.statests = 0 if s.dead_codec else 1; s.resets += 1
            elif not v & 1: s.crst = False; s.streams = [Stream(i) for i in range(len(s.streams))]; s.corbctl = s.rirbctl = s.intctl = 0
        elif (o, size) == (0x20, 4): s.intctl = v; s.tell()
        elif (o, size) in ((0x40, 4), (0x44, 4), (0x50, 4), (0x54, 4)):
            if s.corbctl or s.rirbctl: s.bad('a ring is moved while it runs')
            name = 'corb' if o < 0x50 else 'rirb'; old = getattr(s, name); setattr(s, name, old & 0xFFFFFFFF | v << 32 if o & 4 else old >> 32 << 32 | v)
        elif (o, size) == (0x48, 2):
            s.corbwp = v & 255
            if s.corbctl & 2: s.at(s.now + 15_000, s.commands_run)
        elif (o, size) == (0x4A, 2): s.corbrp = 0x8000 if v & 0x8000 else 0
        elif (o, size) == (0x58, 2): s.rirbwp = 0 if v & 0x8000 else s.rirbwp
        elif (o, size) == (0x5D, 1): s.rirbsts &= ~v
        elif (o, size) == (0x4C, 1): s.corbctl = v
        elif (o, size) == (0x5C, 1): s.rirbctl = v
        elif (o, size) in ((0x4E, 1), (0x5E, 1)): (v == 2) or s.bad('a ring has not 256 entries')
        elif (o, size) == (0x5A, 2): pass
        else: s.bad('register %x is written with %d bytes' % (o, size))
    def commands_run(s):
        while s.crst and s.corbrp & 255 != s.corbwp:
            s.corbrp = (s.corbrp + 1) & 255; c = s.r32(s.corb + 4 * s.corbrp, 'the ring for commands'); r = s.command(c); s.rirbwp = (s.rirbwp + 1) & 255
            s.wb(s.rirb + 8 * s.rirbwp, struct.pack('<II', r & 0xFFFFFFFF, c >> 28), 'the ring for answers'); s.rirbsts |= 1
    # ---- the codec
    def command(s, c):
        cad, nid, verb = c >> 28, c >> 20 & 0xFF, c & 0xFFFFF
        if cad: s.bad('codec %d does not exist' % cad); return 0
        if s.now < s.ready: s.bad('a command before the codecs are ready')
        s.commands.append((nid, verb)); long, value = verb >> 8, verb & 0xFF; n = s.nodes.get(nid); ids = sorted(s.nodes)
        if long == 0xF00:
            if nid == 0: return {0: 0x10EC0256, 4: 1 << 16 | 1}.get(value, 0)
            if nid == AFG: return {5: 1, 4: 2 << 16 | (ids[-1] - 1), 0xD: 0, 0x12: 0}.get(value, 0)
            if not n: return 0xF << 20 if value == 9 else 0
            return {9: n.kind << 20 | n.caps, 0xC: n.pin, 0xD: n.amp_in, 0x12: n.amp_out, 0xE: len(s.entries(n))}.get(value, 0)
        if nid == AFG: return 0
        if not n: s.bad('command %x for node %x, which does not exist' % (verb, nid)); return 0
        if long == 0xF02: e = s.entries(n) + [0] * 4; return sum(x << 8 * i for i, x in enumerate(e[value & ~3:(value & ~3) + 4]))
        if long == 0xF1C: return n.config
        if long == 0xF09:
            if not n.pin & 1 << 2: s.bad('pin %x cannot tell whether something is plugged in' % nid)
            return 1 << 31 if n.plugged else 0
        if long == 0x705: n.power = value
        elif long == 0x701: n.select = value if value < len(n.links) else s.bad('node %x has no connection %d' % (nid, value)) or 0
        elif long == 0x706: n.stream = value
        elif long == 0x707:
            if value & 0x20 and not n.pin & IN or value & 0x40 and not n.pin & OUT: s.bad('pin %x is used the wrong way' % nid)
            if value & 7 and not n.pin >> 8 & {1: 2 | 1 << 2, 4: 1 << 4, 5: 1 << 5}.get(value & 7, 0): s.bad('pin %x does not have this voltage' % nid)
            n.control = value
        elif long == 0x70C: pass
        elif verb >> 16 == 2: n.format = verb & 0xFFFF
        elif verb >> 16 == 3:
            index = verb >> 8 & 15; level = verb & 0x7F; mute = verb >> 7 & 1; cap = n.amp_in if verb & 0x4000 else n.amp_out
            if verb & 0x4000 and not n.caps & 2 or verb & 0x8000 and not n.caps & 4: s.bad('node %x has no such amplifier' % nid)
            elif level > (cap >> 8 & 0x7F): s.bad('node %x: %d is more than its amplifier has' % (nid, level))
            if verb & 0x4000: n.gains[index] = None if mute else level - (cap & 0x7F)
        else: s.bad('a strange command: %05x for node %x' % (verb, nid))
        return 0
    @staticmethod
    def entries(n): return [n.links[0], n.links[-1] | 0x80] if n.ranges else n.links
    def heard_by(s, nid, depth=0):
        """The pins that can be heard at this node"""
        n = s.nodes[nid]
        if n.power: return []
        if n.kind == PIN: return [nid] if n.control & 0x20 and n.sound is not None else []
        some = range(len(n.links)) if n.kind == MIXER else [n.select]; out = []
        for i in some:
            if n.amp_in and n.gains.get(i if n.kind == MIXER else 0) is None: continue
            out += s.heard_by(n.links[i], depth + 1)
        return out
    def sample(s, tag, frame):
        """What the microphones say in this moment"""
        v = 0
        for nid, n in s.nodes.items():
            if n.kind == ADC and n.stream >> 4 == tag and not n.power:
                if n.format != 0x11: s.bad('converter %x has the format %x' % (nid, n.format))
                for p in s.heard_by(nid): v += s.nodes[p].sound + frame % 1000 if s.nodes[p].plugged is not False else 0
        return v
    # ---- streams
    def stream_write(s, x, r, size, v):
        if (r, size) == (0, 1):
            if v & 1 and not x.ctl & 1 and x.run: s.bad('stream %d is reset while it runs' % x.i)
            if v & 1: y = Stream(x.i); s.streams[x.i] = y; y.ctl = 1; s.tell(); return
            if v & 2 and not x.run:
                if x.ctl & 1: s.bad('stream %d starts out of the reset' % x.i)
                if not x.tag or x.cbl % 128 or not x.cbl or not x.lvi or x.fmt != 0x11: s.bad('stream %d starts without being ready: %s' % (x.i, vars(x)))
                x.run = True; x.since = s.now; x.done = 0
                if s.crowded and x.i < s.inputs: t = 1024 * S / RATE; x.since = int(s.streams[s.inputs].since + ((s.now - s.streams[s.inputs].since) // t + 1) * t) + 1000 # just after what plays
                x.round += 1; s.next(x)
            elif not v & 2 and x.run: x.run = False
            x.ctl = v
        elif (r, size) == (2, 1): x.tag = v >> 4; x.run and s.bad('the tag of a running stream is changed')
        elif (r, size) == (3, 1): x.sts &= ~(v & 0x1C); s.tell()
        elif (r, size) in ((8, 4), (12, 2), (18, 2), (24, 4), (28, 4)):
            if x.run: s.bad('register %x of a running stream is changed' % r)
            if r == 8: x.cbl = v
            elif r == 12: x.lvi = v
            elif r == 18: x.fmt = v
            else: x.bdl = x.bdl & 0xFFFFFFFF | v << 32 if r == 28 else x.bdl >> 32 << 32 | v
        else: s.bad('stream register %x is written with %d bytes' % (r, size))
    def next(s, x):
        a, n, ioc = struct.unpack('<QII', s.rb(x.bdl + 16 * (x.done % (x.lvi + 1)), 16, 'the list of buffers')); x.bytes = getattr(x, 'bytes', 0) if x.done else 0
        s.at(x.since + (x.bytes + n) // FRAME * S // RATE + 1, s.period, x, x.round, a, n, ioc)
    def period(s, x, round_, a, n, ioc):
        if not x.run or x.round != round_ or s.streams[x.i] is not x: return
        first = x.bytes // FRAME
        if x.i < s.inputs: s.wb(a, b''.join(struct.pack('<hh', *[s.sample(x.tag, first + k)] * 2) for k in range(n // FRAME)), 'a buffer for recording')
        else: s.played.append(s.rb(a, n, 'a buffer to play'))
        x.bytes += n; x.done += 1
        if ioc & 1: x.sts |= 4
        s.tell()
        s.next(x)
    # ---- what a program can do
    def open(s, name, wait=True): r = s.lib.shim_open(name.encode(), 0 if wait else 0x800); return r
    def get(s, f, frames):
        b = ctypes.create_string_buffer(frames * 4); r = s.lib.shim_read(f, b, frames * 4)
        return r if r < 0 else [v[0] for v in struct.iter_unpack('<hh', b.raw[:r])]
    def much(s, f, frames):
        out = []
        while len(out) < frames:
            g = s.get(f, min(4000, frames - len(out)))
            if isinstance(g, int): return g
            out += g
        return out
    def put(s, f, values): return s.lib.shim_write(f, b''.join(struct.pack('<hh', v, v) for v in values), len(values) * 4)
    def sleep(s, ns): s.lib.shim_sleep(int(ns))
    def info(s):
        o = (ctypes.c_uint32 * 16)(); i = (ctypes.c_uint32 * 14)(); s.lib.shim_info(o, i); return {'present': i[0], 'recording': i[1], 'device': bytes(i)[8:].split(b'\0')[0].decode(), 'playing': o[3]}
