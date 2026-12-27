"""Tests of SpiderMonkey, the engine for scripts in Firefox, of NSPR, the layer below its network, of NSS, its cryptography, and of the whole program, inside the system. These groups exist only where
`python tools/mozilla.py --test`, `--nspr` and `--nss` and `python tools/mozilla_large.py build` have built them; the source is not part of this project. They take a sample of Mozilla's own tests. All of them: python tools/mozilla_tests.py jit, js, test262, nspr and nss."""
import os, random, re, struct
from testkit import *
from test_users import login
from test_developer import with_files
import mozilla, novafs

JS = mozilla.HOME + '/test/bin/js'
PROGRAM = r"""
const lines = [];
const say = (name, value) => lines.push(name + ' ' + value);
function sum(n) { let s = 0; for (let i = 0; i < n; i++) s = (s + i * i) % 1000003; return s; } // long enough for both compilers
say('loop', sum(5e6));
const wasm = new WebAssembly.Instance(new WebAssembly.Module(wasmTextToBinary(`(module (memory 1)
  (func (export "fib") (param i32) (result i32) (if (result i32) (i32.lt_s (local.get 0) (i32.const 2)) (then (local.get 0))
    (else (i32.add (call 0 (i32.sub (local.get 0) (i32.const 1))) (call 0 (i32.sub (local.get 0) (i32.const 2)))))))
  (func (export "read") (param i32) (result i32) (i32.load (local.get 0))))`))).exports;
say('wasm', wasm.fib(25));
let caught = 0; for (let i = 0; i < 100; i++) try { wasm.read(0x7fffff00 + i); } catch (e) { caught += e instanceof WebAssembly.RuntimeError; } // each one is a fault of memory that the engine handles
say('faults', caught);
const shared = new Int32Array(new SharedArrayBuffer(8)); setSharedObject(shared.buffer);
for (let i = 0; i < 8; i++) evalInWorker('const a = new Int32Array(getSharedObject()); for (let i = 0; i < 10000; i++) Atomics.add(a, 0, 1); Atomics.add(a, 1, 1); Atomics.notify(a, 1);');
for (let n; (n = Atomics.load(shared, 1)) < 8;) Atomics.wait(shared, 1, n, 1000);
say('workers', shared[0]);
say('number', new Intl.NumberFormat('de-DE', {style: 'currency', currency: 'EUR'}).format(1234567.891).replace(/\s/g, ' '));
say('date', new Intl.DateTimeFormat('de-DE', {dateStyle: 'full', timeZone: 'Europe/Berlin'}).format(new Date(Date.UTC(2026, 11, 26, 23, 30))));
say('large', (3n ** 200n % 1000000007n).toString());
say('text', 'Größe, 世界'.normalize('NFD').replace(/\p{M}/gu, '').toUpperCase());
let garbage = []; for (let i = 0; i < 2e6; i++) { garbage.push({i}); if (garbage.length > 1e5) garbage = []; } gc();
say('garbage', garbage.length);
print(lines.join('\n'));
"""
WANT = 'loop %d\nwasm 75025\nfaults 100\nworkers 80000\nnumber 1.234.567,89 €\ndate Sonntag, 27. Dezember 2026\nlarge %d\ntext GROSSE, 世界\ngarbage %d\n'

if os.path.exists(JS):
    @group(60)
    def scripts(t):
        """The program js: compilers for JavaScript and WebAssembly, faults that it handles, workers, languages, numbers without an end, collecting garbage."""
        src = TMP + '/program.js'; open(src, 'w', encoding='utf-8', newline='\n').write(PROGRAM); s = 0
        for i in range(5000000): s = (s + i * i) % 1000003
        left = 0
        for i in range(2000000): left = 0 if left == 100000 else left + 1
        v = t.vm(image=with_files('scripts', {'js': JS, 'program.js': src}), cmdline='nogui', snapshot=False, smp=4, mem=1024); login(v, 'user', 'secret'); sh = lambda c, s=40: v.sh(c, s)
        out = sh('cd /home/src; chmod 755 js; ./js --version'); t.ok('it says what it is', 'JavaScript-C' + mozilla.VERSION['release'] in out, out)
        want = WANT % (s, pow(3, 200, 1000000007), left)
        t.eq('everything is right', sh('./js program.js'), want); t.eq('also without its compilers', sh('./js --no-blinterp --no-baseline --no-ion program.js', 60), want)
        out = sh('./js -e "function f() { f(); } try { f(); } catch (e) { print(e.message); }"'); t.eq('calls without an end', out, 'too much recursion\n')
        out = sh('./js -e "throw new Error(\'nobody\')"; echo =$?'); t.ok('an exception that nobody catches', 'Error: nobody' in out and '=3' in out, out)

    def sample(t, kind, every, at_least, parts=()):
        import mozilla_tests; count, bad, said, jobs = mozilla_tests.suite(kind, parts, every=every, machines=1, workers=4, mem=3072, quiet=True)
        t.ok('there are enough of them', len(jobs) >= at_least, len(jobs)); good = count['passed'] + count['passed alone']; t.ok('%d tests of Mozilla' % good, not bad and not said, '\n'.join(said + ['%s %s: %s\n%s' % (j.test.path, ' '.join(j.test.jitflags), j.rc, (j.err or j.out)[-600:]) for j in bad]))
    @group(200)
    def scripts_jit(t):
        """A sample of the tests of the engine and its compilers"""
        sample(t, 'jit', 23, 500)
    @group(200)
    def scripts_language(t):
        """A sample of the tests of the language, out of a few folders: opening all 57,000 files can take minutes"""
        sample(t, 'test262', 23, 400, ('test262/language/expressions/', 'test262/built-ins/Array/', 'test262/built-ins/RegExp/'))

if os.path.exists(mozilla.HOME + mozilla.Nspr.places[False] + '/bin/abstract.elf'):
    @group(200)
    def nspr(t):
        """Mozilla's own tests of NSPR without those that mostly wait: files, threads, locks, connections, starting programs"""
        import mozilla_tests as m; names = [n[:-4] for n in os.listdir(mozilla.HOME + mozilla.Nspr.places[False] + '/bin') if n.endswith('.elf') and n[:-4] not in m.LONG]
        count, bad, said, jobs = m.nspr(names, machines=3, quiet=True); t.ok('there are enough of them', len(jobs) > 130, len(jobs))
        t.ok('%d tests of Mozilla' % count['passed'], not bad and not said, '\n'.join(said + ['%s: %s\n%s' % (j.test.path, j.rc, (j.err or j.out or '')[-600:]) for j in bad]))

if os.path.exists(mozilla.HOME + mozilla.Nss.places[False] + '/bin/ssl_gtest.elf'):
    @group(200)
    def nss(t):
        """A sample of Mozilla's tests of NSS: some of its own test programs, certificates, files with keys, signed and encrypted letters, connections of every kind"""
        import mozilla_tests as m; parts = ['util_gtest', 'der_gtest', 'certdb_gtest', 'cryptohi_gtest', 'softoken_gtest', 'ssl_gtest-5', 'certutil', 'pk12util', 'cmsutil', 'modutil', 'sdrtest', 'connection', 'cipher suite TLS1']
        count, bad, said, jobs = m.nss(parts, machines=1, workers=4, mem=3072, timeout=150, quiet=True); t.ok('there are enough of them', len(jobs) > 250, len(jobs))
        t.ok('%d tests of Mozilla' % count['passed'], not bad and not said, '\n'.join(said + ['%s: %s\n%s' % (j.test.path, j.rc, (j.err or j.out or '')[-600:]) for j in bad]))

FIREFOX = mozilla.HOME + '/large/dist/firefox'
CHECKS = 'visits loop wasm worker crypto database texts svg png jpeg webp frame animation sound kinds film fetch'.split() # in tools/firefox.html
def crashes(v):
    """The reports about crashed programs in this machine, and what the kernel said. Firefox writes to the same terminal at any time, also into the echo of a command, so not everything that comes back is a report: they are known by their names"""
    return re.findall(r'[\w.-]+-\d{8}-\d{6}\.txt', v.sh('ls /var/crash/1000 2> /dev/null | cat')) + re.findall(r'[^\r\n]*segfault[^\r\n]*', v.log.decode(errors='replace'))

def pieces(data, kind, seconds=.5):
    """One track of an MP4 file ('vide' or 'soun') the way streaming sites send it: a head without samples, then pieces of half a second -> list of bytes"""
    def boxes(p, e):
        while p < e: n, k = struct.unpack('>I4s', data[p:p + 8]); yield k, p + 8, p + n; p += n
    def inside(at, *path):
        for k in path: at = next((a, z) for n, a, z in boxes(*at) if n == k)
        return at
    get = lambda at: data[at[0]:at[1]]; box = lambda k, *x: struct.pack('>I4s', 8 + sum(map(len, x)), k) + b''.join(x); full = lambda k, f, *x: box(k, struct.pack('>I', f), *x); ints = lambda *v: struct.pack('>%dI' % len(v), *v)
    moov = inside((0, len(data)), b'moov'); trak = next((a, z) for n, a, z in boxes(*moov) if n == b'trak' and get(inside((a, z), b'mdia', b'hdlr'))[8:12] == kind.encode()); stbl = inside(trak, b'mdia', b'minf', b'stbl')
    def table(name, width): # the numbers of a table, in rows
        try: x = get(inside(stbl, name))
        except StopIteration: return []
        v = struct.unpack('>%dI' % ((len(x) - 8) // 4), x[8:]); return [v[i:i + width] for i in range(0, len(v), width)]
    sizes = [r[0] for r in table(b'stsz', 1)[1:]]; chunks = [r[0] for r in table(b'stco', 1)]; runs = table(b'stsc', 3); times = [d for n, d in table(b'stts', 2) for _ in range(n)]; later = [d for n, d in table(b'ctts', 2) for _ in range(n)] or [0] * len(sizes); keys = {r[0] - 1 for r in table(b'stss', 1)} or set(range(len(sizes)))
    places = []; k = 0
    for c, at in enumerate(chunks, 1):
        for _ in range([n for first, n, _ in runs if first <= c][-1]): places.append(at); at += sizes[k]; k += 1
    scale = struct.unpack('>I', get(inside(trak, b'mdia', b'mdhd'))[12:16])[0]; keep = lambda *path: box(path[-1], get(inside(trak, *path))); mvhd = bytearray(get(inside(moov, b'mvhd'))); mvhd[16:20] = bytes(4); tkhd = bytearray(get(inside(trak, b'tkhd'))); tkhd[20:24] = bytes(4); number = struct.unpack('>I', tkhd[12:16])[0]; mdhd = bytearray(get(inside(trak, b'mdia', b'mdhd'))); mdhd[16:20] = bytes(4)
    out = [box(b'ftyp', b'isom', ints(512), b'isomiso5') + box(b'moov', box(b'mvhd', mvhd), box(b'trak', box(b'tkhd', tkhd), box(b'mdia', box(b'mdhd', mdhd), keep(b'mdia', b'hdlr'), box(b'minf', keep(b'mdia', b'minf', b'vmhd' if kind == 'vide' else b'smhd'), keep(b'mdia', b'minf', b'dinf'), box(b'stbl', box(b'stsd', get(inside(stbl, b'stsd'))), full(b'stts', 0, ints(0)), full(b'stsc', 0, ints(0)), full(b'stsz', 0, ints(0, 0)), full(b'stco', 0, ints(0)))))), box(b'mvex', full(b'trex', 0, ints(number, 1, 0, 0, 0))))]
    at = first = 0
    while first < len(sizes):
        n = first; long = 0
        while n < len(sizes) and long < seconds * scale: long += times[n]; n += 1
        moof = lambda offset: box(b'moof', full(b'mfhd', 0, ints(len(out))), box(b'traf', full(b'tfhd', 0x20000, ints(number)), full(b'tfdt', 0, ints(at)), full(b'trun', 0x01000F01, ints(n - first, offset), *(ints(times[i], sizes[i], 0x02000000 if i in keys else 0x01010000, later[i]) for i in range(first, n)))))
        out.append(moof(len(moof(0)) + 8) + box(b'mdat', *(data[places[i]:places[i] + sizes[i]] for i in range(first, n)))); at += long; first = n
    return out
if os.path.exists(FIREFOX + '/omni.ja'):
    def with_firefox(name, files):
        """A system with Firefox in the folder of the user, and files for the user"""
        img = own_image(name, ({},), mb=1024); f, off, _ = novafs.open_image(img, 'r+b'); fs = novafs.NovaFS(f, off)
        for r, _, names in os.walk(FIREFOX):
            for n in names: fs.write('users/user/firefox/' + os.path.relpath(os.path.join(r, n), FIREFOX).replace('\\', '/'), open(os.path.join(r, n), 'rb').read())
        for n, data in files.items(): fs.write('users/user/' + n, data)
        fs.close(); f.close(); return img
    beside = lambda n: open(os.path.join(os.path.dirname(os.path.abspath(__file__)), n), 'rb').read()
    PREFS = b'user_pref("browser.dom.window.dump.enabled", true);\n'
    @group(200)
    def firefox(t):
        """Firefox without a window, in a machine that reaches nobody: what it says about itself, a picture of a page, and a page that checks scripts, workers, databases, pictures, sounds and films from inside, in a second start with the same profile"""
        img = with_firefox('firefox', {'page.html': beside('firefox.html'), 'p/user.js': PREFS})
        v = t.vm(image=img, cmdline='nogui', snapshot=False, mem=4096, smp=4, alone=True); sh = lambda c, s=40: v.sh(c, s); sh('chmod 755 /home/firefox/firefox; cd /home/firefox')
        out = sh('./firefox --version; echo =$?'); t.eq('it says what it is', out, 'Mozilla Firefox %s\n=0\n' % mozilla.VERSION['release'])
        out = sh('./firefox --help; echo =$?'); t.ok('it lists its options', all(o in out for o in ('--full-version', '--safe-mode', '--headless', '--screenshot')) and '=0' in out, out[-1500:])
        out = sh('./firefox --headless --profile /home/p --screenshot /home/shot.png --window-size 400,500 file:///home/page.html; echo =$?', 60); t.ok('it makes a picture of a page and ends', '=0' in out, out[-1500:])
        begin = len(v.log); v.send('./firefox --headless --profile /home/p file:///home/page.html &\n')
        try: v.expect('CHECK end', 90)
        except AssertionError as e: t.ok('the page comes to its end', False, str(e))
        said = dict((m[1], (m[0], m[2])) for m in re.findall(r'CHECK (\w+) (\w+): ([^\r\n]*)', v.log[begin:].decode(errors='replace')))
        for n in CHECKS: t.ok('page: ' + n, said.get(n, ('',))[0] == 'ok', said.get(n, 'it said nothing'))
        t.eq('it remembers the visit before', said.get('visits', (0, 0))[1], '2'); out = sh('ps'); mine = re.findall(r'(?m)^ *(\d+) +\d+ +user .* firefox$', out); t.ok('it works with several processes', len(mine) > 3, out)
        if mine: sh('kill %s; sleep 3' % mine[0])
        out = sh('ps'); t.ok('its other processes end with the first one', not re.search(r'(?m) firefox$', out), out); t.ok('nothing has crashed', b'segfault' not in v.log, v.log[-3000:].decode(errors='replace')); sh('sync'); v.close()
        f, off, _ = novafs.open_image(img, 'rb'); fs = novafs.NovaFS(f, off); at = fs.find('users/user/shot.png'); shot = TMP + '/firefox.png'; open(shot, 'wb').write(fs.read(at) if at else b''); f.close(); discard(img)
        if t.ok('the picture is there', at): p = picture(shot); t.eq('its size', p.size, (400, 500)); t.eq('its colors', [p.getpixel(x) for x in ((50, 50), (150, 50), (75, 125), (225, 125), (350, 50))], [(255, 0, 0), (0, 0, 255), (0, 170, 0), (255, 255, 0), (255, 255, 255)]); dark = sum(max(p.getpixel((x, y))) < 90 for x in range(0, 390) for y in range(160, 230)); t.ok('there is a heading', 800 < dark < 9000, dark)
    @group(200)
    def firefox_windows(t):
        """Firefox in the desktop, operated the way a person does it: the page tools/firefox-window.html says what arrives"""
        img = with_firefox('firefox_windows', {'page.html': beside('firefox-window.html'), 'p/user.js': PREFS, 'note.txt': b'from a file'}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True)
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); w = v.window('Input', timeout=40); X, Y = w['x'], w['y'] + 85
        said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); seen = [0]
        def says(what, *want, timeout=8):
            """Wait until the page has said all of this, in this order, since the last time."""
            def got():
                at = seen[0]; now = said()
                for x in want:
                    at = next((i + 1 for i in range(at, len(now)) if re.fullmatch(x, now[i])), 0)
                    if not at: return False
                seen[0] = at; return True
            return t.ok(what, wait(got, timeout), 'wanted %r, since then: %r' % (want, said()[seen[0]:][-25:]))
        look = lambda x, y, W, H: picture(v.shot(os.path.join(TMP, 'firefox-look-%d.png' % v.p.pid))).crop((x, y, x + W, y + H)); colors = lambda *a: len(look(*a).getcolors(1 << 20))
        says('the page is there', r'ready 1280x\d+', timeout=20); t.ok('the window has the focus', 'focused' in w['state'], w)
        v.click(X + 100, Y + 70); says('a click arrives where it was made', 'mousedown 0 1 100,70', 'mouseup 0 0 100,70'); t.becomes('what lies under the pointer changes', lambda: look(X + 40, Y + 40, 1, 1).getpixel((0, 0)), (51, 204, 51)); v.click(X + 100, Y + 72, n=2); says('a double click', 'dblclick 0 0 100,72')
        v.click(X + 400, Y + 35); v.type('Red (7) fox'); says('typing', 'key R KeyR S', r'key \( Digit9 S', r'value Red \(7\) fox'); v.key('ctrl-a', 'ctrl-c'); t.becomes('copying reaches the other programs', lambda: v.sh('cat /tmp/.clipboard'), 'Red (7) fox')
        v.sh("echo -n 'Grüße' > /tmp/.clipboard"); v.key('ctrl-a', 'ctrl-v'); says('pasting what another program has copied', 'value Grüße')
        v.click(X + 330, Y + 95); time.sleep(.6); t.eq('a list opens in a window of its own, which is no window of the user', len(v.windows()), 1); v.key('down', 'ret'); says('choosing from a list', 'value two')
        before = colors(X + 640, Y + 330, 60, 180); v.click(X + 600, Y + 300, b='right'); says('the right button', 'contextmenu 2 .*'); t.ok('its menu', wait(lambda: colors(X + 640, Y + 330, 60, 180) > before + 20)); v.key('esc'); t.ok('Escape closes it', wait(lambda: colors(X + 640, Y + 330, 60, 180) == before))
        v.move(X + 40, Y + 150); v.move(X + 42, Y + 151); t.ok('a hint after a moment', wait(lambda: colors(X + 45, Y + 170, 120, 22) > 10, 4))
        def pull(*to, end=True):
            v.move(X + 60, Y + 230); v.button(True)
            for p in ((70, 233), (90, 233), (200, 233)) + to: v.move(X + p[0], Y + p[1], .06)
            if end: v.button(False)
        pull((400, 230)); says('dragging inside of the page', 'drop cargo', 'dragend (copy|move)'); pull((400, 230), end=False); v.key('esc'); says('Escape ends it without a drop', 'dragend none'); v.button(False)
        v.click(X + 60, Y + 315); v.press('Home', timeout=8); time.sleep(.5); v.press('note.txt', n=2); says('choosing a file', 'file note.txt from a file'); v.click(X + 60, Y + 317); v.sees('Cancel'); v.key('esc'); says('choosing none', 'no file')
        v.move(X + 700, Y + 300); v.wheel(False, 3); says('the wheel', r'scroll [1-9]\d*'); v.click(X + 700, Y + 300); v.key('ctrl-home'); says('and back', 'scroll 0')
        v.key('ctrl-s'); v.sees('Save', timeout=8); time.sleep(.6); v.key('ret'); t.ok('saving the page', wait(lambda: 'drop here' in v.sh('cat /home/Downloads/Input.htm*'), 10), v.sh('ls /home/Downloads'))
        v.window('Input'); v.key('meta_l-up'); says('a larger window', r'size 14\d\dx\d+'); v.key('meta_l-down'); says('and its old size', r'size 1280x\d+'); t.eq('it is where it was', [v.still('Input')[k] for k in 'xywh'], [w[k] for k in 'xywh'])
        v.press(':minimise', part='buttons'); says('out of sight', 'blur'); time.sleep(1); v.dock('Input*'); says('and back from the Dock', 'focus')
        v.key('ctrl-t'); tiles = X + 380, Y + 340, 720, 90; t.ok('a new tab with its page', wait(lambda: colors(*tiles) > 100, 20), colors(*tiles)); time.sleep(.5); v.drag(X + 190, Y - 62, X + 340, Y + 503, steps=14, pause=.06); wait(lambda: len(v.windows()) == 2, 10); t.eq('a tab pulled out of the window gets its own', len(v.windows()), 2)
        v.key('ctrl-l'); v.type('about:preferences\n'); t.ok('the settings', v.window('Settings', timeout=15)); t.shot(v, 'firefox-window'); v.key('ctrl-w'); t.ok('closing its only tab closes a window', v.gone('Settings')); says('the first window is active again', 'focus')
        v.key('ctrl-shift-w'); time.sleep(1.5); v.key('ret'); alive = lambda: re.findall(r'(?m) firefox$', v.sh('ps')); t.ok('Firefox asks, and ends with its last window', wait(lambda: not alive(), 15), v.sh('ps')); t.eq('without a crash', crashes(v), []); v.close(); discard(img)
    @group(200, realtime=True)
    def firefox_sound(t):
        """What the sound card plays: other rates and one channel, left and right, stopping and going on, volume, sounds from a script, a film, and no sound card at all"""
        import numpy as np
        img = with_firefox('firefox_sound', {'page.html': beside('firefox-sound.html'), 'film.webm': beside('media/vp9.webm'), 'p/user.js': PREFS + b'user_pref("media.autoplay.default", 0);\nuser_pref("media.devices.unfocused.enabled", true);\n'}); rec = os.path.join(TMP, 'firefox-%d.wav' % os.getpid()); lost = rec + '.log'
        v = t.vm(image=img, cmdline='nogui', snapshot=False, mem=4096, smp=4, alone=True, extra=vm.sound('wav,path=%s,out.frequency=48000,out.channels=2' % rec.replace('\\', '/')) + ['-trace', 'enable=hda_audio_overrun', '-D', lost]); v.sh('volume 100; chmod 755 /home/firefox/firefox')
        v.send('/home/firefox/firefox --headless --profile /home/p file:///home/page.html &\n')
        try: v.expect('SAID end', 90)
        except AssertionError as e: t.ok('the page comes to its end', False, str(e))
        time.sleep(.5); said = [x.strip() for x in re.findall(r'SAID ([^\r\n]*)', v.log.decode(errors='replace'))]; t.eq('nothing went wrong in the page', said[-1:], ['end']); tell = lambda w: next((x.split()[1:] for x in said if x.startswith(w + ' ')), ['0', '0'])
        t.ok('nothing has crashed', not crashes(v), said); v.close()
        d = np.frombuffer(open(rec, 'rb').read()[44:], '<i2').reshape(-1, 2).astype(float); drops = open(lost, errors='replace').read().count('hda_audio_overrun'); discard(rec); discard(lost); step = 240
        loud = np.flatnonzero(np.abs(d[:len(d) // step * step]).max(1).reshape(-1, step).max(1) > 400); parts = [p * step / 48000 for p in np.split(loud, np.flatnonzero(np.diff(loud) > 20) + 1) if len(p)] # pieces of 5 ms, separated by at least 0.1 s of silence
        parts = [(p[0], p[-1] + .005) for p in parts]; short = lambda x: round(x, 3); cut = lambda p, a=.1, b=.1: d[int((p[0] + a) * 48000):int((p[1] - b) * 48000)]; power = lambda x: float(np.sqrt((x ** 2).mean())) if len(x) else 0
        def hz(x):
            if len(x) < 2400: return 0
            f = np.abs(np.fft.rfft(x * np.hanning(len(x)))); return round(float(np.argmax(f)) * 48000 / len(x), 1)
        near = lambda x, y, by: abs(x - y) <= by; level = lambda x: power(x) / 11585 # 1: a sine of half the full height
        # QEMU sometimes throws 2,048 frames away and says so in its trace; only so often may something be missing
        gone = 2048 / 48000; beeps, rest = parts[:6], parts[6:]; show = [(short(a), short(b - a)) for a, b in parts]; miss = [round((1 - b[0] + a[0]) / gone) for a, b in zip(beeps, beeps[1:])]; best = max(beeps or [(0, 0)], key=lambda p: p[1] - p[0])
        t.ok('a beep at every second, from 44,100 samples in one channel', len(beeps) == 6 and all(b - a < .12 for a, b in beeps) and .09 < best[1] - best[0] and min(miss) >= 0 and sum(miss) <= drops and all(near(1 - b[0] + a[0], m * gone, .011) for a, b, m in zip(beeps, beeps[1:], miss)), (show, drops))
        t.ok('of the right height and as loud on both sides', all(near(hz(cut(best, .01, .01)[:, c]), 1000, 15) and near(power(cut(best, .01, .01)[:, c]) / 8192, 1, .05) for c in (0, 1)), [(hz(cut(best, .01, .01)[:, c]), power(cut(best, .01, .01)[:, c])) for c in (0, 1)])
        n = float(tell('beeps')[0]); t.ok('the end is told when it has been heard', 5.45 < n < 6.1, n)
        if not t.ok('then a sound in two parts, one of a script, two at once and one of a film, and silence where it is muted', len(rest) == 5, (show, said)): discard(img); return
        one, two, own, both, film = rest; long = lambda p: p[1] - p[0]; a, b = [float(x.split()[1]) for x in said if x.startswith('stands')]
        t.ok('left and right', all(near(hz(cut(p)[:, c]), 440 + 440 * c, 3) for p in (one, two) for c in (0, 1)), [hz(cut(p)[:, c]) for p in (one, two) for c in (0, 1)]); t.ok('it is as loud as it should be', near(level(cut(one)), 1, .03), level(cut(one))); t.ok('half the volume is half as loud', near(level(cut(two)), .5, .02), level(cut(two)))
        t.ok('the time Firefox tells is what has been heard: when it stops, only what has been handed over comes after it, 100 ms in the queue and 64 in the card', all(-.02 - drops * gone < x < .18 for x in (long(one) - a, long(one) + long(two) - b)), (long(one), a, long(one) + long(two), b, drops))
        cracks = [len(np.flatnonzero(np.diff(np.flatnonzero(np.r_[False, np.abs(np.diff(cut(p)[:, 0], 2)) > h, True])) > 480)) for p, h in ((one, 80), (two, 40))]; t.ok('no gap and no crack in it', sum(cracks) <= drops, (cracks, drops))
        t.ok('a sound that a script makes', tell('context') == ['48000', 'running'] and near(hz(cut(own)[:, 0]), 600, 3) and .95 - drops * gone < long(own) < 1.06 and near(level(cut(own)), 1, .03), (tell('context'), hz(cut(own)[:, 0]), long(own), level(cut(own))))
        x = cut(both)[:, 0]; f = np.abs(np.fft.rfft(x * np.hanning(len(x)))); at = lambda q: float(f[int((q - 5) * len(x) / 48000):int((q + 5) * len(x) / 48000) + 1].max() * 4 / len(x)); t.ok('two sounds at once, one of them in another rate', 1.4 - drops * gone < long(both) < 1.7 and at(500) > 8000 and at(700) > 8000 and at(600) < 1500, (long(both), at(500), at(600), at(700)))
        f = tell('film'); t.ok('a film with its sound, which begins after 0.9 seconds', 2.9 - drops * gone < long(film) < 3.2 and near(hz(cut(film)[:, 0]), 660, 3) and int(f[1]) <= 2 and int(f[3]) > 90, (f, long(film), hz(cut(film)[:, 0]), drops)); t.eq('a page that asks for cameras and microphones is told that there are none', tell('devices'), ['0'])
        v = t.vm(image=img, cmdline='nogui', snapshot=False, mem=4096, smp=4, alone=True); v.sh('true'); v.send('/home/firefox/firefox --headless --profile /home/p file:///home/page.html &\n')
        try: v.expect(r'SAID (film|end)', 60)
        except AssertionError as e: t.ok('without a sound card the page goes on', False, str(e))
        t.ok('without a sound card nothing crashes', not crashes(v), v.log[-1500:].decode(errors='replace')); v.close(); discard(img)
    @group(200)
    def firefox_films(t):
        """H.264 with the FFmpeg of Cinema: whole films, jumping to a place, pieces as streaming sites send them, also with another size in the middle, three at once, the sound, and films that are damaged"""
        film, small = beside('media/film.mp4'), beside('media/small.mp4'); r = random.Random(7); at = film.index(b'mdat'); broken = bytearray(film)
        for _ in range(400): broken[at + 3000 + r.randrange(150000)] = r.randrange(256)
        parts = {'v': pieces(film, 'vide'), 'a': pieces(film, 'soun'), 's': pieces(small, 'vide')}; page = beside('firefox-films.html').replace(b'<script>', b'<script>const PIECES = {v: %d, a: %d, s: %d};' % tuple(len(parts[k]) for k in 'vas'), 1)
        img = with_firefox('firefox_films', {'page.html': page, 'film.mp4': film, 'small.mp4': small, 'broken.mp4': bytes(broken), 'cut.mp4': small[:len(small) // 2], 'p/user.js': PREFS + b'user_pref("security.fileuri.strict_origin_policy", false);\nuser_pref("media.autoplay.default", 0);\n', **{'%s%d.mp4' % (k, i): x for k, l in parts.items() for i, x in enumerate(l)}})
        v = t.vm(image=img, cmdline='nogui', snapshot=False, mem=4096, smp=4, alone=True); v.sh('chmod 755 /home/firefox/firefox'); v.send('/home/firefox/firefox --headless --profile /home/p file:///home/page.html &\n')
        try: v.expect('CHECK end', 120)
        except AssertionError as e: t.ok('the page comes to its end', False, str(e))
        said = dict((m[1], (m[0], m[2])) for m in re.findall(r'CHECK (\w+) (\w+): ([^\r\n]*)', v.log.decode(errors='replace')))
        for n in 'kinds whole place pieces together sound broken'.split(): t.ok('page: ' + n, said.get(n, ('',))[0] == 'ok', said.get(n, 'it said nothing'))
        t.ok('nothing has crashed', not crashes(v), said); v.close(); discard(img)
