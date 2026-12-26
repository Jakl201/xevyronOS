"""Tests of SpiderMonkey, the engine for scripts in Firefox, of NSPR, the layer below its network, of NSS, its cryptography, and of the whole program, inside the system. These groups exist only where
`python tools/mozilla.py --test`, `--nspr` and `--nss` and `python tools/mozilla_large.py build` have built them; the source is not part of this project. They take a sample of Mozilla's own tests. All of them: python tools/mozilla_tests.py jit, js, test262, nspr and nss."""
import os, re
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
if os.path.exists(FIREFOX + '/omni.ja'):
    @group(200)
    def firefox(t):
        """Firefox without a window, in a machine that reaches nobody: what it says about itself, a picture of a page, and a page that checks scripts, workers, databases, pictures, sounds and films from inside, in a second start with the same profile"""
        img = own_image('firefox', ({},), mb=1024); f, off, _ = novafs.open_image(img, 'r+b'); fs = novafs.NovaFS(f, off)
        for r, _, names in os.walk(FIREFOX):
            for n in names: fs.write('users/user/firefox/' + os.path.relpath(os.path.join(r, n), FIREFOX).replace('\\', '/'), open(os.path.join(r, n), 'rb').read())
        fs.write('users/user/page.html', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'firefox.html'), 'rb').read()); fs.write('users/user/p/user.js', b'user_pref("browser.dom.window.dump.enabled", true);\n'); fs.close(); f.close()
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
