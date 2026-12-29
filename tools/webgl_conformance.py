#!/usr/bin/env python3
"""Runs the official tests for WebGL (from Khronos, as they lie in Mozilla's source) in Firefox inside Xevyron OS.

  python tools/webgl_conformance.py --unpack firefox-153.9.0esr.source.tar.xz    once: takes the tests from the archive
  python tools/webgl_conformance.py [PATTERN]...      regular expressions for names such as conformance__textures__misc__ or 2_conformance2__; without one: all 3815
    --name NAME       under which the results are kept (all); they are in webgl-NAME.json in the folder for tests
    --machines N      how many machines at the same time (5), with --cpus processors each (3)
    --timeout S       how long one test may take (60)
  --memory          say every ten seconds how many MB the processes of the browser use
    --again           only what was not right the last time under this name
    --show            runs nothing, only says what was wrong, and what Mozilla itself expects of these tests

Needs what `python tools/mozilla_large.py build` and `pack` have made. The tests are pages; a page of this program shows them one after the other in a frame and reports what they say, as
Mozilla's own page mochi-single.html does. Which tests fail in Mozilla's Firefox on which systems is in its file mochitest-errata.toml. When a machine hangs, the program stacks in it says where
every thread stands (webgl-NAME-stacks-*.txt); it goes on with a new one."""
import argparse, collections, http.server, json, os, re, shutil, sys, tarfile, threading, time, tomllib, urllib.parse

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
sys.path[:0] = [ROOT, ROOT + '/tools']
import mozilla, novafs, testkit, xevcc
from test_mozilla import FIREFOX, own_image

HOME = mozilla.HOME + '/webgl-conf'; INSIDE = 'dom/canvas/test/webgl-conf/'
PREFS = {'browser.dom.window.dump.enabled': True, 'webgl.enable-draft-extensions': True, 'media.seamless-looping-video': False, 'privacy.baselineFingerprintingProtection': False, 'media.rvfc.enabled': True, 'media.autoplay.default': 0, # those that Mozilla sets for these tests
         'dom.max_script_run_time': 0, 'dom.max_chrome_script_run_time': 0, 'dom.ipc.processHangMonitor': False, 'datareporting.policy.dataSubmissionEnabled': False, 'browser.shell.checkDefaultBrowser': False, 'app.normandy.enabled': False, 'browser.startup.homepage_override.mstone': 'ignore'}
PAGE = r'''<!DOCTYPE html><meta charset=utf-8><title>WebGL</title><body><iframe id=f width=900 height=700></iframe><script>
const me = location.search.slice(1); let now = null, timer;
function end(why) { if (!now) return; const n = now; now = null; clearTimeout(timer); n.why = why; n.ms = Math.round(performance.now() - n.t0);
  fetch('/done?' + me, {method: 'POST', body: JSON.stringify(n)}).then(next, next); }
window.webglTestHarness = {
  reportResults(p, ok, msg, skipped) { if (!now) return; if (skipped) now.skipped++; else if (ok) now.good++; else { now.bad++; if (now.said.length < 12) now.said.push(String(msg).slice(0, 400)); } },
  notifyFinished() { setTimeout(() => end('end'), 0); } };
async function next() { const r = await (await fetch('/next?' + me)).json(); if (!r.name) { document.title = 'finished'; f.src = 'about:blank'; return; }
  now = {name: r.name, good: 0, bad: 0, skipped: 0, said: [], t0: performance.now()}; timer = setTimeout(() => end('time'), r.limit * 1000); f.src = '/' + r.src; }
window.onload = next; </script>'''.encode()
TYPES = {'.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.png': 'image/png', '.jpg': 'image/jpeg', '.gif': 'image/gif', '.svg': 'image/svg+xml', '.webm': 'video/webm', '.mp4': 'video/mp4', '.ogv': 'video/ogg', '.webp': 'image/webp', '.wasm': 'application/wasm', '.json': 'application/json'}

def unpack(archive):
    os.makedirs(HOME, exist_ok=True)
    def wanted(m, to):
        n = m.name.split('/', 1)[-1]
        return tarfile.data_filter(m.replace(name=n[len(INSIDE):], deep=False), to) if n.startswith(INSIDE) and n != INSIDE else None
    with tarfile.open(archive, 'r|xz') as t: t.extractall(HOME, filter=wanted)

def all_tests():
    """-> {name: page below HOME}"""
    if not os.path.isdir(HOME + '/generated'): sys.exit('webgl_conformance: the tests are missing, see --unpack')
    out = {}
    for f in sorted(os.listdir(HOME + '/generated')):
        m = re.fullmatch(r'test_(.*)\.html', f); src = m and re.search(r"mochi-single\.html\?([^'\"]+)", open('%s/generated/%s' % (HOME, f)).read())
        if src: out[m[1]] = src[1]
    return out

def show(res):
    expects = tomllib.load(open(HOME + '/mochitest-errata.toml', 'rb')); bad = {k: v for k, v in res.items() if not v['ok']}; both = 0
    for k, v in sorted(bad.items()):
        x = expects.get('generated/test_%s.html' % k, {}); said = '; '.join('%s: %s' % (a, ' | '.join(x[a])) for a in ('fail-if', 'skip-if') if a in x); both += bool(said)
        print('%s  [%s, %d good, %d bad]%s\n      %s' % (k, v['why'], v['good'], v['bad'], '  MOZILLA ' + said[:200] if said else '', '\n      '.join(s.replace('\n', ' ')[:200] for s in v['said'][:3])))
    print('%d of %d tests right; %d checks good, %d bad. Of the %d wrong ones Mozilla expects %d to fail, or leaves them out, at least on some system' % (len(res) - len(bad), len(res), sum(v['good'] for v in res.values()), sum(v['bad'] for v in res.values()), len(bad), both))

class Run:
    def __init__(self, tests, name, machines, cpus, limit, old):
        self.tests = tests; self.name = name; self.machines = min(machines, max(1, len(tests))); self.cpus = cpus; self.limit = limit; self.old = old; self.out = '%s/webgl-%s' % (testkit.TMP, name)
        self.queue = collections.deque(tests); self.given = {}; self.res = {}; self.last = [time.time()] * self.machines; self.lock = threading.Lock()
    def keep(self): json.dump({**self.old, **self.res}, open(self.out + '.json', 'w'))
    def note(self, i, n):
        n['ok'] = n['why'] == 'end' and not n['bad']
        with self.lock:
            self.res[n['name']] = n; self.given[i] = None; self.last[i] = time.time(); k = len(self.res)
            if not n['ok']: print('%-90s %s, %d good, %d bad  %s' % (n['name'][:90], n['why'], n['good'], n['bad'], (n['said'] or [''])[0].replace('\n', ' ')[:150]), flush=True)
            if k % 100 == 0: print('--- %d of %d, %d right, %.0f s' % (k, len(self.tests), sum(x['ok'] for x in self.res.values()), time.time() - self.begin), flush=True); self.keep()
    def lost(self, i, why, tail): self.note(i, {'name': self.given[i], 'why': why, 'good': 0, 'bad': 1, 'skipped': 0, 'said': [tail], 'ms': 0})
    def next(self, i):
        with self.lock: n = self.queue.popleft() if self.queue else None; self.given[i] = n; self.last[i] = time.time()
        return {'name': n, 'src': self.tests.get(n), 'limit': self.limit}

    def handler(run):
        class H(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'
            def log_message(self, *a): pass
            def reply(self, b, kind='text/html', code=200, more=()):
                self.send_response(code)
                for x in (('Content-Length', str(len(b))), ('Content-Type', kind), ('Accept-Ranges', 'bytes'), *more): self.send_header(*x)
                self.end_headers()
                try: self.wfile.write(b)
                except OSError: pass
            def do_GET(self):
                u = urllib.parse.urlsplit(self.path); p = os.path.normpath(HOME + urllib.parse.unquote(u.path))
                if u.path == '/run': return self.reply(PAGE)
                if u.path == '/next': return self.reply(json.dumps(run.next(int(u.query))).encode(), 'application/json')
                if not p.startswith(os.path.normpath(HOME)) or not os.path.isfile(p): return self.reply(b'', code=404)
                b = open(p, 'rb').read(); kind = TYPES.get(os.path.splitext(p)[1].lower(), 'application/octet-stream'); r = re.fullmatch(r'bytes=(\d+)-(\d*)', self.headers.get('Range', ''))
                if not r: return self.reply(b, kind)
                x = int(r[1]); y = min(int(r[2] or len(b) - 1), len(b) - 1); self.reply(b[x:y + 1], kind, 206, [('Content-Range', 'bytes %d-%d/%d' % (x, y, len(b)))]) # videos are asked for in parts
            def do_POST(self): run.note(int(urllib.parse.urlsplit(self.path).query), json.loads(self.rfile.read(int(self.headers['Content-Length'])))); self.reply(b'{}')
        return H

    def image(self):
        """The system with Firefox and its settings; kept until Firefox changes"""
        img = testkit.TMP + '/webgl-base.img'; stacks = testkit.TMP + '/stacks'
        if xevcc.compile_link(['-O2', '-Wall', '-Wextra', '-Werror', '-o', stacks, 'tools/xcc/stacks.c']): sys.exit('webgl_conformance: stacks.c')
        have = [os.path.join(r, f).replace('\\', '/') for r, _, fs in os.walk(FIREFOX) for f in fs]
        if not have: sys.exit('webgl_conformance: Firefox is missing, see tools/mozilla_large.py')
        if os.path.exists(img) and os.path.getmtime(img) > max(map(os.path.getmtime, have + [testkit.IMG, __file__])): return img
        x = own_image('webgl_conformance', ({},), mb=1536); f, off, _ = novafs.open_image(x, 'r+b'); fs = novafs.NovaFS(f, off)
        for p in have: fs.write('users/user/firefox/' + os.path.relpath(p, FIREFOX).replace('\\', '/'), open(p, 'rb').read())
        fs.write('users/user/stacks', open(stacks, 'rb').read()); fs.write('users/user/p/user.js', ''.join('user_pref("%s", %s);\n' % (k, json.dumps(v)) for k, v in PREFS.items()).encode())
        fs.close(); f.close(); shutil.move(x, img); os.utime(img); return img

    def look(self, v, i):
        """What do the threads of the browser wait for?"""
        text = lambda c, s=30: (lambda x: x.decode(errors='replace') if isinstance(x, bytes) else x)(v.sh(c, s)); said = text('ps')
        for pid in [l.split()[0] for l in said.splitlines() if l.rstrip().endswith('firefox')]: said += '\nPROCESS %s\n%s' % (pid, text('/home/stacks ' + pid))
        open('%s-stacks-%d-%d.txt' % (self.out, i, len(self.res)), 'w', encoding='utf-8').write('%s\n%s\nAFTER\n%s' % (self.given.get(i), said, text('ps')))

    def machine(self, i, img, port):
        t = testkit.T('webgl-%d' % i, 100000); why = tail = None
        while self.queue or self.given.get(i):
            if why and self.given.get(i): self.lost(i, why, tail)
            if not self.queue: return
            why = 'HANG'; tail = ''
            try:
                v = t.vm(image=img, cmdline='nogui', snapshot=True, mem=3072, smp=self.cpus); v.sh('chmod 755 /home/firefox/firefox /home/stacks; cd /home/firefox', 40); begin = len(v.log); self.last[i] = time.time() + 40
                told = time.time(); v.send('/home/stacks run ./firefox --headless --profile /home/p http://10.0.2.2:%d/run?%d &\n' % (port, i))
                while self.queue or self.given.get(i):
                    if self.memory and time.time() > told + 10:
                        told = time.time(); m = re.findall(r'(?m)^ *(\d+) .* (\d+)K  firefox', v.sh('ps', 30)); used = re.sub(r'\s+', ' ', v.sh('free', 30))
                        print('machine %d, %3.0f s, %4d tests: %s | %s' % (i, told - self.begin, len(self.res), '  '.join('%s: %d' % (p, int(k) // 1024) for p, k in m if int(k) > 40000), used[:150]), flush=True)
                    v.drain(.5); l = v.log[begin:] # somebody has to read what the machine writes, or it waits for that
                    if any(x in l for x in (b'segfault', b'Exiting due to', b'MOZ_CRASH', b'KERNEL PANIC')): v.drain(1.5); why = 'CRASH'; break
                    if time.time() - self.last[i] > self.limit + 25: self.look(v, i); break
                else: v.close(); return
                tail = v.log[begin:][-1500:].decode(errors='replace'); open('%s-lost-%d-%d.log' % (self.out, i, len(self.res)), 'wb').write(v.log[begin:]); v.close()
            except Exception as e: print('machine %d: %r' % (i, e), flush=True); why = 'CRASH'

    def go(self):
        testkit.build.test_image(testkit.IMG); testkit.vm.default_accel(); testkit.vm.firmware(); img = self.image(); print('%d tests on %d machines' % (len(self.tests), self.machines), flush=True); self.begin = time.time()
        s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), self.handler()); s.daemon_threads = True; s.handle_error = lambda *a: None; threading.Thread(target=s.serve_forever, daemon=True).start()
        ts = [threading.Thread(target=self.machine, args=(i, img, s.server_port)) for i in range(self.machines)]
        for x in ts: x.start(); time.sleep(1)
        for x in ts: x.join()
        s.shutdown(); self.keep(); print('%.0f s; the slowest: %s' % (time.time() - self.begin, ', '.join('%s %.0f s' % (x['name'], x['ms'] / 1000) for x in sorted(self.res.values(), key=lambda x: -x['ms'])[:5])))

if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument('patterns', nargs='*'); a.add_argument('--unpack'); a.add_argument('--name', default='all')
    a.add_argument('--machines', type=int, default=5); a.add_argument('--cpus', type=int, default=3); a.add_argument('--timeout', type=int, default=60); a.add_argument('--again', action='store_true'); a.add_argument('--show', action='store_true'); a.add_argument('--memory', action='store_true'); a = a.parse_args()
    if a.unpack: unpack(a.unpack); sys.exit()
    os.makedirs(testkit.TMP, exist_ok=True); file = '%s/webgl-%s.json' % (testkit.TMP, a.name); old = json.load(open(file)) if (a.again or a.show) and os.path.exists(file) else {}
    if not a.show:
        tests = {n: p for n, p in all_tests().items() if (not a.patterns or any(re.search(x, n) for x in a.patterns)) and not (a.again and old.get(n, {}).get('ok'))}
        if not tests: sys.exit('webgl_conformance: there is no such test')
        run = Run(tests, a.name, a.machines, a.cpus, a.timeout, old); run.memory = a.memory; run.go(); old = {**old, **run.res}
    show(old); sys.exit(any(not v['ok'] for v in old.values()))
