"""Printers for the model network of the tests: they say what they are called (DNS-SD over multicast DNS), speak IPP and keep what was printed.
Written from RFC 6762, 6763, 8010 and 8011, not from user/bin/print.c, so that both do not share a mistake."""
import struct, town

A, PTR, TXT, SRV = 1, 12, 16, 33
SERVICE = (b'_ipp', b'_tcp', b'local')
def pack(labels): return b''.join(bytes([len(x)]) + x for x in labels) + b'\0'
def unpack(d, o):
    out = []; end = None
    while d[o]:
        if d[o] >= 192: end = end or o + 2; o = (d[o] & 63) << 8 | d[o + 1]; continue
        out.append(d[o + 1:o + 1 + d[o]]); o += 1 + d[o]
    return tuple(out), end or o + 1

class Printer:
    """shy: tells only what it was asked for, one thing at a time. later: HTTP in pieces. lies: its answers are damaged. says: how it answers to documents"""
    def __init__(s, name='Office Printer', formats=('application/pdf', 'image/jpeg'), color=True, duplex=True, path='ipp/print', shy=False, later=False, lies=False, says=0, media=('iso_a4_210x297mm', 'na_letter_8.5x11in')):
        s.name, s.formats, s.color, s.duplex, s.path, s.shy, s.later, s.lies, s.says, s.media = name, formats, color, duplex, path, shy, later, lies, says, media; s.jobs = []; s.asked = []; s.faults = []
    full = property(lambda s: (s.name.encode(),) + SERVICE)
    def records(s, ip, host): # kind -> (name, data)
        text = ['txtvers=1', 'qtotal=1', 'rp=' + s.path, 'ty=' + s.name, 'note=', 'pdl=' + ','.join(s.formats), 'Color=' + 'FT'[s.color], 'Duplex=' + 'FT'[s.duplex], 'adminurl=http://%s/' % host]
        name = tuple(host.encode().split(b'.'))
        return {PTR: (SERVICE, pack(s.full)), SRV: (s.full, struct.pack('>HHH', 0, 0, 631) + pack(name)), TXT: (s.full, b''.join(bytes([len(x.encode())]) + x.encode() for x in text)), A: (name, ip)}
    def answer(s, q, ip, host):
        """What it says to a question in the network, or nothing"""
        what, o = unpack(q, 12); kind = int.from_bytes(q[o:o + 2], 'big'); r = s.records(ip, host); lower = lambda n: tuple(x.lower() for x in n)
        hit = [k for k, (n, _) in r.items() if kind in (k, 255) and lower(n) == lower(what)]
        if not hit: return b''
        more = [k for k in r if k not in hit] if not s.shy else [A] if hit == [SRV] else []
        if s.lies: return q[:2] + b'\x84\0\0\1\0\x09\0\0\0\0' + q[12:o + 4] + b'\xc0\x0c\0\x0c\0\1\0\0\0\x0a\xff\xff\xc0\xff\xc0'
        one = lambda k: pack(r[k][0]) + struct.pack('>HHIH', k, 1, 10, len(r[k][1])) + r[k][1]
        return q[:2] + b'\x84\0' + struct.pack('>HHHH', 1, len(hit), 0, len(more)) + q[12:o + 4] + b''.join(map(one, hit + more))
    def serve(s, pipe):
        d = b''
        while b'\r\n\r\n' not in d:
            x = pipe.recv()
            if not x: return
            d += x
        head, _, body = d.partition(b'\r\n\r\n'); lines = head.decode().split('\r\n'); h = {k.lower(): v.strip() for k, v in (l.split(':', 1) for l in lines[1:])}; n = int(h['content-length'])
        while len(body) < n:
            x = pipe.recv()
            if not x: s.faults.append('only %d of %d bytes' % (len(body), n)); return
            body += x
        if lines[0] != 'POST /%s HTTP/1.1' % s.path or h.get('content-type') != 'application/ipp': pipe.sendall(b'HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n'); pipe.close(); return
        r = s.reply(body)
        if s.later: pipe.sendall(b'HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Type: application/ipp\r\nTransfer-Encoding: chunked\r\n\r\n' + b''.join(b'%x\r\n%s\r\n' % (len(r[i:i + 7]), r[i:i + 7]) for i in range(0, len(r), 7)) + b'0\r\n\r\n')
        else: pipe.sendall(b'HTTP/1.1 200 OK\r\nContent-Type: application/ipp\r\nContent-Length: %d\r\n\r\n' % len(r) + r)
        pipe.close()
    def reply(s, d):
        version, op, number = struct.unpack('>HHI', d[:8]); o = 8; groups = []; last = None
        while d[o] != 3:
            tag = d[o]; o += 1
            if tag < 16: groups.append((tag, {})); continue
            n = int.from_bytes(d[o:o + 2], 'big'); name = d[o + 2:o + 2 + n].decode() or last; o += 2 + n; n = int.from_bytes(d[o:o + 2], 'big'); v = d[o + 2:o + 2 + n]; o += 2 + n; last = name
            groups[-1][1].setdefault(name, []).append(int.from_bytes(v, 'big') if tag == 0x21 else v.decode())
        what = groups[0][1]; job = groups[1][1] if len(groups) > 1 and groups[1][0] == 2 else {}; document = d[o + 1:]; s.asked.append((op, what))
        if groups[0][0] != 1 or list(what)[:3] != ['attributes-charset', 'attributes-natural-language', 'printer-uri']: s.faults.append('the first attributes are %s' % list(what))
        attr = lambda tag, name, *vs: b''.join(bytes([tag]) + (struct.pack('>H', len(name)) + name.encode() if not i else b'\0\0') + struct.pack('>H', len(v)) + v for i, v in enumerate(vs)); text = lambda *x: [y.encode() for y in x]
        out = lambda status, *rest: struct.pack('>HHI', version, status, number) + b'\1' + attr(0x47, 'attributes-charset', b'utf-8') + attr(0x48, 'attributes-natural-language', b'en') + b''.join(rest) + b'\3'
        if s.lies: return out(0)[:-9]
        if op == 0x0B: return out(0, b'\4', attr(0x49, 'document-format-supported', *text('application/octet-stream', *s.formats)), attr(0x22, 'color-supported', bytes([s.color])), attr(0x44, 'sides-supported', *text('one-sided', *(('two-sided-long-edge', 'two-sided-short-edge') if s.duplex else ()))), attr(0x44, 'media-supported', *text(*s.media)), attr(0x44, 'media-default', s.media[0].encode()), attr(0x22, 'printer-is-accepting-jobs', b'\1'), attr(0x44, 'printer-state-reasons', b'none'))
        if op != 2: return out(0x501)
        if s.says: return out(s.says)
        if what.get('document-format', [''])[0] not in s.formats: return out(0x40A)
        s.jobs.append({**{k: v[0] for k, v in what.items()}, **{k: v[0] for k, v in job.items()}, 'document': document}); return out(0, b'\2', attr(0x21, 'job-id', struct.pack('>I', 100 + len(s.jobs))), attr(0x23, 'job-state', struct.pack('>I', 3)))

class Office(town.Town):
    """A town with printers. noise: what else is said in the network at every question"""
    def __init__(s, printers, houses=None, noise=()): s.printers = {'printer-%d.local' % i: p for i, p in enumerate(printers)}; s.noise = noise; s.questions = []; super().__init__({**{n: {631: p.serve} for n, p in s.printers.items()}, **(houses or {})})
    def group(s, to, me, p):
        super().group(to, me, p); n = (p[0] & 15) * 4; u = p[n:]
        if p[9] != 17 or u[2:4] != b'\x14\xe9' or p[16:20] != bytes([224, 0, 0, 251]): return
        q = u[8:]; src, port = '.'.join(map(str, p[12:16])), int.from_bytes(u[:2], 'big'); s.questions.append((p[8], port, q))
        for x in s.noise: s.datagram(me, s.net + '99', src, 5353, port, x)
        for name, one in s.printers.items():
            ip = s.address(name); a = one.answer(q, s.ip(s.houses[name][0]), name)
            if a: s.datagram(me, ip, src, 5353, port, a)
