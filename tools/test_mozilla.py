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
NAME, ID = (re.search(r'(?m)^%s=(.*)$' % k, open(os.path.join(ROOT, 'ports/vulpes/app.conf'), encoding='utf-8').read())[1].strip() for k in ('name', 'id')); PACKAGE = mozilla.HOME + '/large/dist/%s.xvapp' % NAME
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
    def pdf():
        """A document of one page: a text and a red box"""
        body = b'1 0 0 rg 40 40 120 60 re f 0 g BT /F1 36 Tf 40 200 Td (A page in PDF) Tj ET'; out = b'%PDF-1.4\n'; at = []
        for i, o in enumerate((b'<</Type/Catalog/Pages 2 0 R>>', b'<</Type/Pages/Kids[3 0 R]/Count 1>>', b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 400 300]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>', b'<</Length %d>>stream\n%s\nendstream' % (len(body), body), b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>'), 1): at.append(len(out)); out += b'%d 0 obj%s endobj\n' % (i, o)
        return out + b'xref\n0 6\n0000000000 65535 f \n' + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF' % len(out)
    PREFS = b'user_pref("browser.dom.window.dump.enabled", true);\n'
    @group(200)
    def firefox(t):
        """Firefox without a window, in a machine that reaches nobody: what it says about itself, a picture of a page, and a page that checks scripts, workers, databases, pictures, sounds and films from inside, in a second start with the same profile"""
        img = with_firefox('firefox', {'page.html': beside('firefox.html'), 'p/user.js': PREFS})
        v = t.vm(image=img, cmdline='nogui', snapshot=False, mem=4096, smp=4, alone=True); sh = lambda c, s=40: v.sh(c, s); sh('chmod 755 /home/firefox/firefox; cd /home/firefox')
        out = sh('./firefox --version; echo =$?'); t.eq('it says what it is', out, 'Xevyron %s %s\n=0\n' % (NAME, mozilla.VERSION['release']))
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
    WORDS = [('Greek', 'el', 'serif', 'Ξεσκεπάζω', 'NotoSerif-Regular'), ('Cyrillic', 'ru', 'serif', 'Съешьещё', 'NotoSerif-Regular'), ('Latin', 'en', 'serif', 'Hamburgefonts', 'NotoSerif-Regular'), ('bold', 'en', 'bold serif', 'Hamburgefonts', 'NotoSerif-Bold'),
        ('italic', 'en', 'italic serif', 'Hamburgefonts', 'NotoSerif-Italic'), ('both', 'en', 'italic bold serif', 'Hamburgefonts', 'NotoSerif-BoldItalic'), ('Greek-sans', 'el', 'sans-serif', 'Ξεσκεπάζω', 'XevyronSans-Regular'), ('Cyrillic-sans', 'uk', 'bold sans-serif', 'Їжакґанок', 'XevyronSans-Bold'),
        ('Vietnamese', 'vi', 'sans-serif', 'TiếngViệt', 'XevyronSans-Regular'), ('mono', 'ru', 'monospace', 'Съешьещё', 'XevyronMono-Regular'), ('old-Greek', 'grc', 'sans-serif', 'ἦὧᾳ', 'NotoSans-Regular'), ('Arabic', 'ar', 'sans-serif', 'العربية', 'NotoSansArabic-Regular'), ('Arabic-serif', 'ar', 'serif', 'العربية', 'NotoNaskhArabic-Regular'),
        ('Persian', 'fa', 'bold sans-serif', 'فارسی', 'NotoSansArabic-Bold'), ('Hebrew', 'he', 'serif', 'עברית', 'NotoSansHebrew-Regular'), ('Hindi', 'hi', 'serif', 'क्षत्रिय', 'NotoSansDevanagari-Regular'), ('Bengali', 'bn', 'serif', 'বাংলা', 'NotoSansBengali-Regular'), ('Punjabi', 'pa', 'serif', 'ਪੰਜਾਬੀ', 'NotoSansGurmukhi-Regular'),
        ('Gujarati', 'gu', 'serif', 'ગુજરાતી', 'NotoSansGujarati-Regular'), ('Odia', 'or', 'serif', 'ଓଡ଼ିଆ', 'NotoSansOriya-Regular'), ('Tamil', 'ta', 'serif', 'தமிழ்', 'NotoSansTamil-Regular'), ('Telugu', 'te', 'serif', 'తెలుగు', 'NotoSansTelugu-Regular'), ('Kannada', 'kn', 'serif', 'ಕನ್ನಡ', 'NotoSansKannada-Regular'),
        ('Malayalam', 'ml', 'serif', 'മലയാളം', 'NotoSansMalayalam-Regular'), ('Sinhala', 'si', 'serif', 'සිංහල', 'NotoSansSinhala-Regular'), ('Thai', 'th', 'serif', 'ภาษาไทย', 'NotoSansThai-Regular'), ('Lao', 'lo', 'serif', 'ພາສາລາວ', 'NotoSansLao-Regular'), ('Khmer', 'km', 'serif', 'ភាសាខ្មែរ', 'NotoSansKhmer-Regular'),
        ('Burmese', 'my', 'serif', 'မြန်မာ', 'NotoSansMyanmar-Regular'), ('Tibetan', 'bo', 'serif', 'བོདསྐད', 'NotoSerifTibetan-Regular'), ('Georgian', 'ka', 'serif', 'ქართული', 'NotoSansGeorgian-Regular'), ('Armenian', 'hy', 'serif', 'Հայերեն', 'NotoSansArmenian-Regular'), ('Amharic', 'am', 'serif', 'አማርኛ', 'NotoSansEthiopic-Regular'),
        ('Chinese', 'zh-CN', 'serif', '简体中文', 'NotoSansCJK-Regular', 2), ('Japanese', 'ja', 'sans-serif', '日本語ひらがな', 'NotoSansCJK-Regular', 0), ('Korean', 'ko', 'bold sans-serif', '한국어', 'NotoSansCJK-Bold', 1), ('no-language', '', 'serif', '漢字カナ', 'NotoSansCJK-Regular', 0), ('gear', 'en', 'serif', '⚙', 'NotoSansSymbols-Regular'), ('chess', 'en', 'serif', '♞♜', 'NotoSansSymbols2-Regular'),
        ('letters-of-formulas', 'en', 'serif', '𝒜𝔅ℂ', 'NotoSansMath-Regular'), ('emoji', 'en', 'serif', '😀🚀', 'TwemojiMozilla'), ('family', 'en', 'serif', '👨‍👩‍👧', 'TwemojiMozilla'), ('flag', 'en', 'serif', '🇩🇪', 'TwemojiMozilla')]
    if os.path.exists(FIREFOX + '/fonts/NotoSans-Regular.ttf'):
        @group(200)
        def firefox_letters(t):
            """Words in 26 writing systems without a typeface from the page: each has to be as wide as the file of the right typeface says, with its letters joined. Also Chinese characters as each country writes them, and emoji in color"""
            import json; from PIL import ImageFont
            words = json.dumps([(n, l, re.sub(r'(\S+)$', r'100px \1', font), text) for n, l, font, text, *_ in WORDS], ensure_ascii=False)
            page = beside('firefox-letters.html').replace(b'const WORDS = [];', b'const WORDS = ' + words.encode() + b';', 1); img = with_firefox('firefox_letters', {'page.html': page, 'p/user.js': PREFS})
            v = t.vm(image=img, cmdline='nogui', snapshot=False, mem=4096, smp=4, alone=True); v.sh('chmod 755 /home/firefox/firefox'); begin = len(v.log); v.send('/home/firefox/firefox --headless --profile /home/p --screenshot /home/shot.png --window-size 900,1000 file:///home/page.html; echo Picture=$?\n')
            try: v.expect(r'Picture=\d', 120)
            except AssertionError as e: t.ok('the picture is made', False, str(e))
            said = re.findall(r'SAID ([^\r\n]*)', v.log[begin:].decode(errors='replace')); t.ok('nothing has crashed', not crashes(v), said); v.sh('sync'); v.close(); t.eq('the page comes to its end', said[-1:], ['end'])
            f, off, _ = novafs.open_image(img, 'rb'); fs = novafs.NovaFS(f, off); at = fs.find('users/user/shot.png'); open(TMP + '/firefox-letters.png', 'wb').write(fs.read(at) if at else b''); f.close(); discard(img); wide = dict(x[6:].split(': ') for x in said if x.startswith('width '))
            for name, _, _, text, file, *face in WORDS:
                path = FIREFOX + '/fonts/' + file + ('.ttc' if face else '.ttf'); want = ImageFont.truetype(path, 1000, index=face[0] if face else 0, layout_engine=ImageFont.Layout.RAQM).getlength(text) / 10; got = float(wide.get(name, 0)); t.ok('%s: %s' % (name, text), want > 0 and abs(got - want) < 1, (got, want))
            for l in ('ja', 'ko', 'zh-CN', 'zh-TW', 'zh-HK', 'different'): t.ok('the character for bone, ' + l, 'land %s: true' % l in said, [x for x in said if x.startswith('land')])
            c = next((x.split()[1:] for x in said if x.startswith('color ')), ['0', '0']); t.ok('a yellow face and a red heart', int(c[0]) > 2000 and int(c[1]) > 2000, c)
    @group(200)
    def firefox_windows(t):
        """Firefox in the desktop, operated the way a person does it: the page tools/firefox-window.html says what arrives"""
        img = with_firefox('firefox_windows', {'page.html': beside('firefox-window.html'), 'p/user.js': PREFS, 'note.txt': b'from a file', 'Box/one.png': b'1', 'Box/two.JPG': b'2', 'Box/x.note': b'3', 'Box/other.txt': b'4'}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True)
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
            begun = said().count('dragstart'); v.move(X + 60, Y + 230); v.button(True)
            for p in ((70, 233), (90, 233), (200, 233)): v.move(X + p[0], Y + p[1], .06)
            wait(lambda: said().count('dragstart') > begun); time.sleep(.2) # the page's wish takes a moment on a busy computer
            for p in to: v.move(X + p[0], Y + p[1], .2)
            if end: v.button(False)
        pull((400, 230)); says('dragging inside of the page', 'drop cargo', 'dragend (copy|move)'); pull((400, 230), end=False); v.key('esc'); says('Escape ends it without a drop', 'dragend none'); v.button(False)
        v.click(X + 60, Y + 315); v.press('Home', timeout=8); time.sleep(.5); v.press('note.txt', n=2); says('choosing a file', 'file note.txt from a file'); v.click(X + 60, Y + 317); v.sees('Cancel'); v.key('esc'); says('choosing none', 'no file')
        v.click(X + 60, Y + 355); v.press('Home', timeout=8); time.sleep(.5); v.press('Box'); t.ok('only the kinds of files that the page wants', v.sees('two.JPG') and v.sees('x.note') and v.unseen('other.txt', timeout=1), v.texts()); t.shot(v, 'firefox-files')
        v.press('one.png'); v.hold('ctrl'); v.press('x.note'); v.press('two.JPG'); v.hold('ctrl', False); v.press('Open'); says('several files at once', r'files one\.png=1 two\.JPG=2 x\.note=3'); v.click(X + 60, Y + 357); v.sees('Cancel'); v.press('All Supported Types'); kinds = v.texts(part='menu'); t.ok('the page cannot add a kind of its own making', 'All Files' in kinds and 'Image Files' in kinds and '*.no_te' in kinds and '*.a_Own' in kinds and 'Own' not in kinds, kinds); v.context('All Files'); t.ok('every file, if the user wants', v.sees('other.txt'), v.texts()); v.key('esc'); says('or none', 'no files')
        v.click(X + 390, Y + 355); v.sees(':shades', timeout=8); time.sleep(.6); t.ok('a colour: it begins with that of the page, and offers those of the page', v.sees('#336699') and [x for x in v.texts() if x.startswith(':colour')] == [':colour 112233', ':colour AABBCC'], v.texts()); t.shot(v, 'firefox-color'); v.press(':colour AABBCC'); v.press('Choose'); says('the page gets it', 'color input #aabbcc', 'color change #aabbcc')
        v.click(X + 390, Y + 357); v.sees(':shades', timeout=8); time.sleep(.6); v.press(':colour 112233'); v.key('esc'); time.sleep(.5); t.ok('and nothing when the user thinks better of it', not any('112233' in x for x in said()), said()[-4:])
        v.move(X + 700, Y + 300); v.wheel(False, 3); says('the wheel', r'scroll [1-9]\d*'); v.click(X + 700, Y + 300); v.key('ctrl-home'); says('and back', 'scroll 0')
        v.hold('ctrl'); v.hold('s'); v.sees('Save', timeout=8); v.hold('s', False); v.hold('ctrl', False); time.sleep(.6); v.key('ret'); t.ok('saving the page', wait(lambda: 'drop here' in v.sh('cat /home/Downloads/Input.htm*'), 10), v.sh('ls /home/Downloads'))
        time.sleep(1); v.key('esc'); time.sleep(1); v.key('f8'); says('Escape closes the list of downloads, and the page gets the keys again', 'key F8 .*'); v.key('ctrl-s'); t.ok('a key that was let go in the dialog works again', v.sees('Save', timeout=8)); time.sleep(.6); v.press('Web Page, complete'); t.eq('it can be saved in several ways', [x for x in v.texts(part='menu') if x[0] != ':'], ['Web Page, complete', 'Web Page, HTML only', 'Text Files', 'All Files']); v.context('Text Files'); t.ok('its text gets a name that says so', v.sees('Input.txt'), v.texts()); v.key('ret')
        t.ok('and only the text is saved', wait(lambda: 'drop here' in v.sh('cat /home/Downloads/Input.txt'), 10) and '<div' not in v.sh('cat /home/Downloads/Input.txt'), v.sh('ls /home/Downloads; cat /home/Downloads/Input.txt'))
        time.sleep(1); v.key('esc'); time.sleep(1); v.hold('ctrl'); v.hold('n'); wait(lambda: len(v.windows()) > 1, 8); time.sleep(2); v.hold('n', False); v.hold('ctrl', False); time.sleep(1); t.eq('a key that is held down opens one window, not many', len(v.windows()), 2); v.key('ctrl-shift-w'); t.ok('and that one closes', wait(lambda: len(v.windows()) == 1, 8), v.windows())
        v.window('Input'); v.key('meta_l-up'); says('a larger window', r'size 14\d\dx\d+'); v.key('meta_l-down'); says('and its old size', r'size 1280x\d+'); t.eq('it is where it was', [v.still('Input')[k] for k in 'xywh'], [w[k] for k in 'xywh'])
        v.press(':minimise', part='buttons'); says('out of sight', 'blur'); time.sleep(1); v.dock('Input*'); says('and back from the Dock', 'focus')
        v.key('ctrl-t'); tiles = X + 380, Y + 340, 720, 90; t.ok('a new tab with its page', wait(lambda: colors(*tiles) > 100, 20), colors(*tiles)); time.sleep(.5); v.drag(X + 190, Y - 62, X + 340, Y + 503, steps=14, pause=.06); wait(lambda: len(v.windows()) == 2, 10); t.eq('a tab pulled out of the window gets its own', len(v.windows()), 2)
        v.key('ctrl-l'); v.type('about:preferences\n'); t.ok('the settings', v.window('Settings', timeout=15)); t.shot(v, 'firefox-window'); v.key('ctrl-w'); t.ok('closing its only tab closes a window', v.gone('Settings')); says('the first window is active again', 'focus')
        v.key('ctrl-shift-w'); time.sleep(1.5); v.key('ret'); alive = lambda: re.findall(r'(?m) firefox$', v.sh('ps')); t.ok('Firefox asks, and ends with its last window', wait(lambda: not alive(), 15), v.sh('ps')); t.eq('without a crash', crashes(v), []); v.close(); discard(img)
    def pages_of(data):
        """A PDF from Vulpes, read without its help -> [(width, height) of each page], and whether every place in its list of contents is right"""
        import zlib; objects = {int(m[1]): m for m in re.finditer(rb'(?s)(?<![0-9])(\d+) 0 obj\s(.*?)\sendobj', data)}; texts = [m[2] for m in objects.values() if not re.search(rb'\bstream\r?\n', m[2])]; good = data.startswith(b'%PDF-1.') and data.rstrip().endswith(b'%%EOF')
        start = int(re.search(rb'startxref\s+(\d+)\s+%%EOF\s*$', data)[1]); head = data[start:start + 40]
        for m in objects.values():
            if b'/ObjStm' in m[2]: texts.append(zlib.decompress(m[2].split(b'stream', 1)[1].lstrip(b'\r\n')))
        if head.startswith(b'xref'):
            rows = re.findall(rb'(\d{10}) (\d{5}) ([nf])', data[start:]); good = good and all(re.match(rb'%d 0 obj' % i, data[int(a):int(a) + 20]) for i, (a, _, k) in enumerate(rows) if k == b'n')
        else: good = good and bool(re.match(rb'\d+ 0 obj', head)) # the list itself is packed
        boxes = [tuple(float(x) for x in m[1].split()[2:]) for x in texts for m in re.finditer(rb'/MediaBox\s*\[([^]]*)\]', x)]; return boxes, good
    @group(200)
    def firefox_printing(t):
        """A page becomes a PDF file: with the dialog and by a script, upright and across, given up, onto a full drive; what Vulpes shows of its own file. tools/firefox-print.html"""
        import io; from PIL import Image; b = io.BytesIO(); Image.effect_noise((600, 400), 60).save(b, 'PNG'); png = b.getvalue()
        img = with_firefox('firefox_printing', {'page.html': beside('firefox-print.html'), 'one picture.png': png, 'p/user.js': PREFS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True)
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); v.window('Three pages', timeout=40); said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); D = '/home/Downloads/'
        t.ok('the page is there', wait(lambda: 'ready' in said(), 20), said()); time.sleep(1); have = lambda: v.sh('ls -a /home/Downloads'); size = lambda n: int((re.findall(r'^\d+', v.sh('wc -c < "%s"' % n)) or [0])[0])
        def dialog(what, open_):
            n = said().count('beforeprint'); open_(); return t.ok(what, wait(lambda: said().count('beforeprint') > n, 15), said()[-5:]) and time.sleep(3) is None # until the preview stands
        def save(name=None):
            """Enter in the dialog for printing, then the name in the dialog for files"""
            v.key('ret'); v.sees('Save', timeout=10); time.sleep(.6)
            if name: v.key('ctrl-a'); v.type(name)
            v.key('ret')
        def there(n): return wait(lambda: size(D + n) > 1000 and '.part' not in have(), 20)
        dialog('Ctrl+P', lambda: v.key('ctrl-p')); im = picture(t.shot(v, 'firefox-printing')); t.ok('the preview shows the page as on paper', len([1 for x in range(0, im.width, 4) for y in range(80, im.height, 4) if im.getpixel((x, y))[0] > 200 and im.getpixel((x, y))[1] < 60]) > 60)
        v.key('ret'); t.ok('it asks for a name, and proposes the title', v.sees('Three pages.pdf', timeout=10), v.texts()); time.sleep(.6); v.key('ret'); t.ok('the file is there, and nothing else', there('Three pages.pdf'), have()); t.ok('the page hears when it is over', wait(lambda: 'afterprint' in said(), 8), said())
        time.sleep(1); w = v.still('Three pages'); dialog('print() of a script', lambda: v.click(w['x'] + 45, w['y'] + 85 + 20)); v.click(w['x'] + 1049, w['y'] + 239); time.sleep(2); save('Second.pdf'); t.ok('it is saved too', there('Second.pdf'), have()); t.ok('and the script goes on', wait(lambda: 'print returned' in said(), 8), said())
        time.sleep(1); dialog('once more', lambda: v.key('ctrl-p')); v.key('esc'); time.sleep(1); dialog('Escape closes the dialog, it can be opened again', lambda: v.key('ctrl-p')); v.key('ret'); v.sees('Save', timeout=10); time.sleep(.6); v.key('esc'); time.sleep(1); v.key('esc'); time.sleep(1); t.eq('without a name nothing is saved', sorted(x for x in have().split() if x.endswith('.pdf')), ['Second.pdf', 'pages.pdf'])
        v.key('ctrl-t'); time.sleep(1); v.type('file:///home/Downloads/Three%20pages.pdf\n'); t.ok('Vulpes shows its own file', wait(lambda: any('pdf' in w['title'].lower() or 'Three pages' == w['title'] for w in v.windows()), 15), v.windows()); time.sleep(3); t.shot(v, 'firefox-printed'); w = v.still(v.windows()[0]['title']); v.click(w['x'] + w['w'] // 2, w['y'] + w['h'] // 2)
        v.key('ctrl-a', 'ctrl-c'); words = 'First sheet|Second sheet|Third sheet|Wörter für Straße|Ωμέγα|Привет|PAPERONLY'.split('|'); clip = lambda: v.sh('cat /tmp/.clipboard'); t.ok('its text can be selected: all three pages, with every letter, and only what belongs on paper', wait(lambda: all(x in clip() for x in words), 10) and 'SCREENONLY' not in clip(), clip()[-600:]); v.key('ctrl-w'); time.sleep(1)
        v.sh('yes 0123456789abcdef0123456789abcdef | head -n 2000 > /home/gap; cat /home/firefox/firefox /home/firefox/firefox /home/firefox/firefox /home/firefox/firefox /home/firefox/firefox > /home/fill; rm /home/gap; sync', 60); free = v.sh('df'); dialog('with a full drive', lambda: v.key('ctrl-p')); save('Full.pdf'); time.sleep(4); t.ok('there is no half file', 'Full' not in have(), (have(), free)); im = picture(t.shot(v, 'firefox-print-full')); t.ok('and Vulpes says so', im.getpixel((w['x'] + 60, w['y'] + 330))[0] < 200, im.getpixel((w['x'] + 60, w['y'] + 330))); v.key('esc'); v.sh('rm /home/fill')
        t.eq('without a crash', crashes(v), []); v.sh('sync'); v.close(); f, off, _ = novafs.open_image(img, 'rb'); fs = novafs.NovaFS(f, off); one, two = [fs.read(fs.find('users/user/Downloads/' + n)) for n in ('Three pages.pdf', 'Second.pdf')]; f.close(); discard(img)
        for n, x, W, H in ('dialog', one, 595, 842), ('script', two, 842, 595): boxes, good = pages_of(x); t.ok('the file of the %s: three sheets of A4, %s, and in order' % (n, 'upright' if H > W else 'across'), good and len(boxes) == 3 and all(abs(b[0] - W) < 1.5 and abs(b[1] - H) < 1.5 for b in boxes), (boxes, good, len(x)))
    @group(160)
    def firefox_printer(t):
        """Printers of the network in the dialog of Vulpes: what they can do, what arrives, and one that refuses"""
        import printer; office = printer.Printer('Office Printer'); stock = printer.Printer('Büro. 2. Stock', formats=('application/pdf',), duplex=False, shy=True, later=True, color=False, media=('iso_a5_148x210mm', 'iso_a4_210x297mm')); net = printer.Office([office, stock, printer.Printer('Inkjet', formats=('image/jpeg',))])
        img = with_firefox('firefox_printer', {'page.html': beside('firefox-print.html'), 'p/user.js': PREFS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, wire=net.port); wait(lambda: '192.168.178.' in v.sh('ifconfig'), 15); said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log'))
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); v.window('Three pages', timeout=60); wait(lambda: 'ready' in said(), 20); time.sleep(1); w = v.still('Three pages'); X, Y = w['x'], w['y']
        def shown(red): im = picture(t.shot(v, 'firefox-printer')).crop((X + 280, Y + 85, X + 740, Y + 685)); return sum((r > 200 and g < 60) if red else (r == g == b and 40 < r < 80) for r, g, b in im.getdata()) > 5000
        def choose(downs): v.click(X + 1020, Y + 174); time.sleep(1.2); [v.key('down') for _ in range(downs)]; time.sleep(.3); v.key('ret')
        v.key('ctrl-p'); t.ok('it begins with a file', wait(lambda: shown(True), 20)); time.sleep(4); choose(1); t.ok('a printer without color: the preview is gray', wait(lambda: shown(False), 15)); time.sleep(1); v.key('ret'); t.ok('the printer gets it', wait(lambda: stock.jobs, 25), (stock.asked, stock.faults)); j = (stock.jobs or [{'document': b'%PDF-1.4 startxref 0 %%EOF'}])[0]; t.shot(v, 'firefox-printer-done')
        boxes, good = pages_of(j['document']); t.ok('three sheets in the size that this printer has first', good and len(boxes) == 3 and all(abs(b[0] - 419.5) < 1.5 and abs(b[1] - 595.3) < 1.5 for b in boxes), boxes); t.eq('with the name of the page', [j.get(k) for k in ('job-name', 'media', 'document-format', 'copies')], ['Three pages', 'iso_a5_148x210mm', 'application/pdf', None]); t.ok('the page hears when it is over', wait(lambda: 'afterprint' in said(), 8), said())
        time.sleep(1); v.key('ctrl-p'); t.ok('it remembers the printer', wait(lambda: shown(False), 20)); time.sleep(3); choose(1); t.ok('the other one has color', wait(lambda: shown(True), 15)); time.sleep(1); v.click(X + 935, Y + 239); v.key('ctrl-a'); v.type('3'); time.sleep(1.5); t.shot(v, 'firefox-printer-copies'); v.click(X + 1094, Y + 660); t.ok('it arrives there', wait(lambda: office.jobs, 25), office.faults); j = (office.jobs or [{'document': b''}])[0]
        t.eq('three copies on A4', [j.get(k) for k in ('job-name', 'media', 'copies', 'sides', 'print-color-mode')], ['Three pages', 'iso_a4_210x297mm', 3, 'one-sided', None]); time.sleep(1); office.says = 0x506; asked = len(office.asked); v.key('ctrl-p'); wait(lambda: shown(True), 20); time.sleep(4); v.click(X + 1094, Y + 660); wait(lambda: any(o == 2 for o, _ in office.asked[asked:]), 25); time.sleep(2); im = picture(t.shot(v, 'firefox-printer-refuses'))
        t.ok('when a printer refuses, Vulpes says so', im.getpixel((X + 60, Y + 330))[0] < 200, im.getpixel((X + 60, Y + 330))); v.key('esc'); time.sleep(1); t.eq('nothing is left in /tmp', [x for x in v.sh('ls -a /tmp').split() if 'pdf' in x or 'part' in x], []); t.eq('no other program is left', re.findall(r'(?m) print$', v.sh('ps')), []); t.eq('without a crash', crashes(v), []); v.close(); discard(img)
    @group(200)
    def firefox_webgl(t):
        """Pictures with three dimensions, which the processor calculates: the page tools/firefox-webgl.html says what it reads back, and the window has to show it. All the official tests: python tools/webgl_conformance.py"""
        img = with_firefox('firefox_webgl', {'page.html': beside('firefox-webgl.html'), 'p/user.js': PREFS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True)
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); w = v.window('Drawn', timeout=60); X, Y = w['x'], w['y'] + 85
        near = lambda p, q: all(abs(i - j) < 6 for i, j in zip(p, q))
        def shown():
            p = picture(v.shot(os.path.join(TMP, 'firefox-webgl-%d.png' % v.p.pid))).crop((X, Y, X + 650, Y + 320)); cube = p.crop((330, 0, 650, 320))
            return [near(p.getpixel(at), q) for at, q in (((10, 310), (200, 0, 0)), ((310, 310), (0, 200, 0)), ((10, 10), (0, 0, 200)), ((310, 10), (200, 200, 0)), ((332, 2), (26, 26, 38)))] + [len(cube.getcolors(1 << 20)) > 40]
        t.becomes('the window shows both pictures', shown, [True] * 6, 6)
        said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); wait(lambda: 'end' in said(), 60); s = said()
        t.ok('WebGL 1 and 2', re.fullmatch(r'version WebGL 1.0 \| WebGL 2.0 \| .+', s[0]), s[:1])
        for what, want in (('a texture and a triangle', r'one 200,0,0,255 0,200,0,255 0,0,200,255 200,200,0,255 \d+,\d+,\d+,255 error 0'), ('cubes with light, depth and smooth edges', 'cubes true 2[56],2[56],38,255 samples 4 error 0'), ('numbers calculated by a shader', 'numbers 2,5,10,1601 error 0'), ('a file of the picture', 'picture 320 320'),
                ('it moves', r'frames ([5-9]|\d\d+)'), ('a page can let it go', 'lost true'), ('in a worker', 'worker 0,255,0,255'), ('nothing outside of a buffer', 'outside true'), ('a wrong shader is refused', 'broken false true')):
            t.ok(what, any(re.fullmatch(want, x) for x in s), s)
        t.eq('no error in the page', [x for x in s if x.startswith('error')], []); t.eq('no crash', crashes(v), []); v.close(); discard(img)
    CALLS = PREFS + b'user_pref("media.navigator.permission.disabled", true);\nuser_pref("media.autoplay.default", 0);\nuser_pref("dom.securecontext.allowlist", "calls.example");\nuser_pref("toolkit.scrollbox.smoothScroll", false);\n'
    @group(240)
    def firefox_calls(t):
        """Calls inside of one page (WebRTC): texts and files, sound and pictures of a made up camera, encrypted from one end to the other, and what a page learns about this computer. The microphone hears silence: tools/firefox-calls.html"""
        img = with_firefox('firefox_calls', {'page.html': beside('firefox-calls.html'), 'p/user.js': CALLS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True, extra=vm.sound('none', 'hda-duplex'))
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log'))
        v.window('Calling', timeout=90); t.shot(v, 'firefox-calls'); wait(lambda: 'end' in said(), 60); s = said()
        for what, want in (('a text from one end to the other', 'text Grüße, 世界'), ('three megabytes arrive as they were', r'file 3000000 true \d+ MB/s'), ('the page does not learn the address of this computer', 'told name'), ('one microphone, no camera', 'devices audioinput 1 videoinput 0'), ('a made up camera', 'stream audio video'),
                ('its picture moves at the other end', r'picture 320x240 colors ([5-9]|\d\d) frames (1[5-9]|[23]\d) a second'), ('and is heard there', r'sound samples (4[5-9]|5[01]) energy true lost \d made up \d'), ('codecs', 'codecs audio/opus video/VP8'), ('what it could speak', r'kinds .*video/VP8 .*video/VP9 .*audio/opus .*'), ('the microphone', r'microphone running 48000 .+'), ('everything ends', 'end')):
            t.ok(what, any(re.fullmatch(want, x) for x in s), s)
        t.eq('no error in the page', [x for x in s if x.startswith('error')], []); t.eq('no crash', crashes(v), []); v.close(); discard(img)
    @group(120)
    def firefox_asks(t):
        """A page that wants the microphone: the user is asked, and may say no. The menu bar shows when it is on"""
        page = b"""<!doctype html><meta charset="utf-8"><title>Asking</title><body style="margin:0;background:#fff"><button id=b style="position:absolute;left:20px;top:300px;width:200px;height:60px">Microphone</button><script>
            const say = (...x) => dump('SAID ' + x.join(' ') + '\\n'); let s; say('ready'); b.onclick = async () => { if (s) { s.getTracks().forEach(t => t.stop()); s = null; return say('stopped'); } try { say('asks'); s = await navigator.mediaDevices.getUserMedia({audio: true}); say('allowed ' + s.getAudioTracks()[0].label); } catch (e) { say('refused ' + e.name); } };</script>"""
        img = with_firefox('firefox_asks', {'page.html': page, 'p/user.js': PREFS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True, extra=vm.sound('none', 'hda-duplex')); listens = lambda: ':microphone' in v.texts(part='bar')
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); wait(lambda: 'ready' in said(), 60); time.sleep(3)
        w = v.still('Asking'); X, Y = w['x'], w['y']; blue = lambda: sum(b > 180 and g > 160 and r < 60 for r, g, b in picture(t.shot(v, 'firefox-asks')).crop((X + 608, Y + 182, X + 670, Y + 208)).getdata())
        ask = lambda: v.click(X + 120, Y + 415); ask(); t.ok('the user is asked', wait(lambda: blue() > 600, 10), blue()); time.sleep(1); t.eq('and nothing happens before the answer', (said(), listens()), (['ready', 'asks'], False))
        v.click(X + 565, Y + 196); t.ok('refused', wait(lambda: said()[-1] == 'refused NotAllowedError', 10), said()); t.ok('and nobody listens', not listens()); v.key('ctrl-r'); wait(lambda: said().count('ready') == 2, 10); time.sleep(1); ask(); t.ok('when the page is loaded again it may ask again', wait(lambda: blue() > 600, 10), blue()); time.sleep(1)
        v.click(X + 640, Y + 196); t.ok('allowed', wait(lambda: said()[-1].startswith('allowed '), 10), said()); t.ok('the menu bar shows it', wait(listens, 5), v.texts(part='bar')); ask(); t.ok('and that it is off again', wait(lambda: 'stopped' in said() and not listens(), 10), (said(), v.texts(part='bar'))); t.eq('no crash', crashes(v), []); v.close(); discard(img)
    @group(160)
    def firefox_camera(t):
        """A page that wants to see: the user is asked, the pictures of the camera arrive in the page, in two sizes; pulled out and plugged in again. tools/firefox-camera.html"""
        import camera; eye = camera.Camera(); img = with_firefox('firefox_camera', {'page.html': beside('firefox-camera.html'), 'p/user.js': PREFS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True, extra=['-device', 'qemu-xhci,id=xhci', *eye.args()]); looks = lambda: ':camera' in v.texts(part='bar')
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); wait(lambda: 'ready' in said(), 60); time.sleep(3); t.eq('the page learns that there is a camera', said(), ['cameras 1', 'ready'])
        w = v.still('Camera'); X, Y = w['x'], w['y']; press = lambda x: v.click(X + x, Y + 415)
        def button(): # "Allow", at the right edge of the question. The camera's picture is shown above it, and pushes it down when it comes
            im = picture(t.shot(v, 'firefox-camera-asks')); at = [(x, y) for y in range(Y + 85, Y + 700, 2) for x in range(X + 600, X + 700, 2) if (lambda r, g, b: b > 180 and g > 160 and r < 60)(*im.getpixel((x, y)))]; return (sum(x for x, _ in at) // len(at), sum(y for _, y in at) // len(at)) if 150 < len(at) < 900 else None
        def asked():
            last = [None, None, None]
            def still(): time.sleep(.4); last.append(button()); return last[-1] is not None and last[-1] == last[-2] == last[-3]
            wait(still, 12); return last[-1]
        press(80); at = asked(); t.ok('the user is asked', at, said()); t.ok('and the page gets nothing before the answer', said()[-1] == 'asks', said()); v.click(*(at or (X + 640, Y + 468)))
        t.ok('allowed: the name of the camera', wait(lambda: 'allowed Test Camera HD' in said(), 10), said()); t.ok('the menu bar shows it', wait(looks, 5), v.texts(part='bar')); t.ok('its pictures are in the page: moving, in the right colors, at most one that QEMU has damaged', wait(lambda: any(re.fullmatch(r'picture 640x480 numbers (1\d|2\d) damaged [01] rate (1[0-9]|2\d|3[0-3])', x) for x in said()), 15), said()); t.shot(v, 'firefox-camera')
        press(80); t.ok('switched off', wait(lambda: 'stopped' in said() and not looks() and not eye.on, 10), (said(), v.texts(part='bar'), eye.on)); press(220); at = asked(); at and v.click(*at); t.ok('a larger picture', wait(lambda: any(re.fullmatch(r'picture 1280x720 numbers (1\d|2\d) damaged [01] rate ([5-9]|1\d|2\d|3[0-3])', x) for x in said()), 20), said())
        eye.pull(); t.ok('pulled out: the page is told that it has ended', wait(lambda: 'ended' in said() and 'cameras 0' in said(), 10), said()); t.ok('the sign is gone', wait(lambda: not looks(), 5)); eye.plug(); t.ok('plugged in again', wait(lambda: said()[-1] == 'cameras 1', 10), said())
        press(80); at = asked(); at and v.click(*at); t.ok('and it works', wait(lambda: sum(x.startswith('picture 640x480') for x in said()) == 2, 20), said()); t.eq('no crash', crashes(v), []); t.eq('the camera had nothing to complain about', (eye.errors, eye.control.wrong), ([], [])); v.close(); eye.close(); discard(img)
    @group(300)
    def firefox_call_two(t):
        """A call between two computers of a network, with sound and pictures in both directions; one of them has a camera at USB. They find each other through a server, and by names (mDNS) instead of addresses: tools/firefox-call.html"""
        import town, camera; from urllib.parse import unquote; eye = camera.Camera(); box = {'one': [], 'two': []}
        def answer(path, host, how):
            what, _, q = path.partition('?')
            if what == '/put': to, _, x = q.partition('&'); box[to].append(unquote(x)); return 200, [], b''
            if what == '/get': to, n = q.split('&'); return 200, ['Content-Type: application/json'], ('[%s]' % ','.join(box[to][int(n):])).encode()
            return 200, ['Content-Type: text/html'], beside('firefox-call.html')
        net = town.Hub({'calls.example': {80: town.pages(answer)}}, 2); vs = []
        for i, me in enumerate(('one', 'two')):
            img = with_firefox('firefox_call_' + me, {'p/user.js': CALLS}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, wire=net.port, extra=[] if i else ['-device', 'qemu-xhci,id=xhci', *eye.args()], net='e1000e,mac=52:54:00:12:34:%02x' % (0x56 + i)); vs.append((v, img, me))
        for v, _, _ in vs: t.ok('the network is there', wait(lambda: '192.168.178.2' in v.sh('ifconfig'), 15), v.sh('ifconfig'))
        for v, _, me in vs[::-1]: v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p http://calls.example/#%s > /tmp/ff.log 2>&1 &' % (me + '-camera' * (me == 'one')))
        for v, _, me in vs: v.window('In a call', timeout=90); t.shot(v, 'firefox-call-' + me)
        for v, img, me in vs:
            said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); wait(lambda: 'end' in said(), 40); s = said()
            for what, want in (('a connection', 'state connected'), ('pictures', r'picture (640x480|480x360|320x240) frames (1[2-9]|[23]\d)'), ('sound', r'sound (4[5-9]|5[01]) true lost \d'), ('a text', 'message goodbye' if me == 'two' else 'message hello from two'), ('the end', 'end')): t.ok('%s: %s' % (me, what), any(re.fullmatch(want, x) for x in s), s)
            t.eq(me + ': no error', [x for x in s if x.startswith('error')], []); t.eq(me + ': no crash', crashes(v), [])
        c = [[int(x) for x in p.split(',')] for p in next((x for x in said() if x.startswith('colors ')), 'colors').split()[1:]]; t.ok('two sees what the camera of one sees', len(c) == 8 and all(abs(a - b) < 60 for p, q in zip(c, camera.COLORS) for a, b in zip(p, q)), c); t.eq('the camera had nothing to complain about', (eye.errors, eye.control.wrong), ([], [])); t.ok('and is off after the call', wait(lambda: not eye.on, 5)); eye.close()
        hosts = {to: [x for x in l if '"candidate"' in x and ' typ host' in x] for to, l in box.items()}; t.ok('two told only names, no addresses', hosts['one'] and all('.local ' in x for x in hosts['one']), hosts['one']); t.ok('one may tell its address, because its page was allowed to use the camera', hosts['two'] and any(' 192.168.178.' in x for x in hosts['two']), hosts['two'])
        t.ok('and asked for in the network', any(g[1] == '224.0.0.251' for g in net.__dict__.get('groups', [])), len(net.__dict__.get('groups', [])))
        for v, img, _ in vs: v.close(); discard(img)
    @group(200)
    def firefox_dragging(t):
        """Files and text from other programs into a page, pictures and text of a page to other programs: tools/firefox-drag.html"""
        import io; from PIL import Image; from test_desktop import start, ls, focused; b = io.BytesIO(); Image.effect_noise((200, 100), 60).save(b, 'PNG'); png = b.getvalue()
        img = with_firefox('firefox_dragging', {'page.html': beside('firefox-drag.html'), 'one picture.png': png, 'p/user.js': PREFS, 'T/a.txt': b'alpha', 'T/b c.txt': b'beta', 'note.txt': b'one two'}); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True)
        v.sh('chmod 755 /home/firefox/firefox; /home/firefox/firefox --profile /home/p file:///home/page.html > /tmp/ff.log 2>&1 &'); v.window('Dragging', timeout=40); said = lambda: re.findall(r'(?m)^SAID (.*?)\r?$', v.sh('grep SAID /tmp/ff.log')); seen = [0]
        def says(what, *want, timeout=8):
            def got():
                at = seen[0]; now = said()
                for x in want:
                    at = next((i + 1 for i in range(at, len(now)) if re.fullmatch(x, now[i])), 0)
                    if not at: return False
                seen[0] = at; return True
            return t.ok(what, wait(got, timeout), 'wanted %r, since then: %r' % (want, said()[seen[0]:][-25:]))
        def pull(a, *to, end=True):
            v.move(*a); v.button(True); last = a; v.move(a[0] + 6, a[1] + 3, .1); v.move(a[0] + 14, a[1] + 6, .1)
            for p in to:
                for i in range(1, 13): v.move(last[0] + (p[0] - last[0]) * i // 12, last[1] + (p[1] - last[1]) * i // 12, .05)
                last = p
            time.sleep(.4); v.button(False) if end else None
        def close(title):
            for _ in range(4):
                if focused(v) == title: break
                v.key('alt-tab'); time.sleep(.5)
            v.key('alt-f4'); return v.gone(title)
        says('the page is there', 'ready 200', timeout=20); v.key('meta_l-left'); time.sleep(1); w = v.still('Dragging'); X, Y = w['x'], w['y'] + 85; zone, area, pic, word = (X + 150, Y + 70), (X + 480, Y + 70), (X + 100, Y + 200), (X + 370, Y + 168)
        start(v, '/apps/files /home/T', 'T'); v.menu('Window', 'Tile Right'); v.sees('a.txt'); T_ = v.still('T'); empty = (T_['x'] + T_['w'] - 60, T_['y'] + T_['h'] - 70); icon = lambda n: (lambda r: (r[0] + r[2] // 2, r[1] - 40))(v.find(n, win=T_['id'])); same = lambda: v.sh('wc -c < "/home/T/one picture.png"').strip() == str(len(png))
        pull(icon('a.txt'), zone); says('a file from the Finder', 'enter Files', r'drop a\.txt=alpha\|'); v.press('a.txt', win=T_['id'], dy=-40); v.key('ctrl-a'); pull(icon('a.txt'), zone); says('two files', 'enter Files', r'drop (a\.txt=alpha b c\.txt=beta|b c\.txt=beta a\.txt=alpha)\|'); t.ok('they are still there', all(x in ls(v, '/home/T') for x in ('a.txt', 'b c.txt')))
        pull(icon('a.txt'), zone, empty); says('over it and away again', 'enter Files', 'leave'); pull(icon('a.txt'), zone, end=False); says('once more', 'enter Files'); v.key('esc'); says('Escape', 'leave'); v.button(False); time.sleep(.5); t.ok('nothing was dropped', not any(x.startswith('drop') for x in said()[seen[0]:]), said()[-4:])
        pull(pic, empty); says('a picture of the page: the page hears that somebody has taken it', 'dragend copy'); t.ok('the Finder has it, whole', wait(same, 10), ls(v, '/home/T')); t.ok('its name is that of the picture', v.sees('one picture.png'), v.texts()); t.shot(v, 'firefox-dragging')
        pull(pic, zone); says('inside of the page it stays a picture', r'enter .*', r'drop .*', 'dragend copy'); pull(pic, empty, end=False); v.key('esc'); says('Escape ends it', 'dragend none'); v.button(False); time.sleep(1); t.eq('and the Finder gets nothing', ls(v, '/home/T').count('picture'), 1)
        close('T'); start(v, '/apps/editor /home/note.txt', 'note.txt'); v.menu('Window', 'Tile Right'); v.still('note.txt'); note = lambda: v.key('ctrl-s') or time.sleep(.3) or v.sh('cat /home/note.txt').replace('\r', ''); r = v.find('one two')
        v.key('ctrl-a'); time.sleep(.6); pull((r[0] + 12, r[1] + r[3] // 2), area); says('text from the Text Editor into a field', 'text one two'); v.click(r[0] + 300, r[1] + 150); v.key('ctrl-a'); time.sleep(.6); pull((r[0] + 12, r[1] + r[3] // 2), zone); says('and to a page that asks for text', 'enter text/plain', r'drop \|one two')
        v.click(*word, n=2); time.sleep(.8); pull(word, (r[0] + 1, r[1] + r[3] // 2)); says('selected text of the page', 'dragend copy'); t.ok('the Text Editor has it', wait(lambda: re.fullmatch('W\u00f6rter ?one two', note())), note()); close('note.txt')
        pull(pic, (1100, 500)); says('a picture onto the desktop', 'dragend copy'); t.ok('there it is', wait(lambda: v.sh('wc -c < "/home/Desktop/one picture.png"').strip() == str(len(png)), 10), ls(v, '/home/Desktop'))
        v.key('ctrl-shift-w'); time.sleep(1.5); v.key('ret') if v.windows() else None; t.ok('it ends', wait(lambda: not re.findall(r'(?m) firefox$', v.sh('ps')), 15), v.sh('ps')); v.sh('sync'); t.ok('and leaves nothing behind', 'dragged-' not in v.sh('ls -a /tmp') and not re.search(r'(?m)^dragged', v.sh('ls -a /tmp')), v.sh('ls -a /tmp')); t.eq('without a crash', crashes(v), []); v.close(); f, off, _ = novafs.open_image(img, 'rb'); fs = novafs.NovaFS(f, off); t.ok('both pictures are what the page shows, to the last byte', all(fs.read(fs.find('users/user/' + n)) == png for n in ('T/one picture.png', 'Desktop/one picture.png'))); f.close(); discard(img)
    def in_time(beeps, drops, gone=2048 / 48000):
        """Six beeps of 0.1 s, one at every second. QEMU throws `gone` seconds away at a time, `drops` times in all, also in the middle of a beep: then only its beginning or only its end is where it should be."""
        if len(beeps) != 6 or max(b - a for a, b in beeps) > .12: return False
        long = max(b - a for a, b in beeps)
        def fits(start):
            before = 0
            for i, (a, b) in enumerate(beeps):
                late = [round(x / gone) for x in (i + start - a, i + start + long - b) if abs(x - round(x / gone) * gone) <= .011]; late = [m for m in late if before <= m <= drops]
                if not late or b - a < long - (max(late) - before) * gone - .011: return False # shorter only by what is missing
                before = max(late)
            return True
        return long > .09 and (fits(beeps[0][0]) or fits(beeps[0][1] - long))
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
        # QEMU sometimes throws 2,048 frames away when the computer halts, and says so in its trace; only so often may something be missing, late or left out. The pause itself takes effect up to 35 ms later when the computer has much to do (30 runs)
        gone = 2048 / 48000; beeps, rest = parts[:6], parts[6:]; show = [(short(a), short(b - a)) for a, b in parts]; best = max(beeps or [(0, 0)], key=lambda p: p[1] - p[0])
        t.ok('a beep at every second, from 44,100 samples in one channel', in_time(beeps, drops), (show, drops))
        t.ok('of the right height and as loud on both sides', all(near(hz(cut(best, .01, .01)[:, c]), 1000, 15) and near(power(cut(best, .01, .01)[:, c]) / 8192, 1, .05) for c in (0, 1)), [(hz(cut(best, .01, .01)[:, c]), power(cut(best, .01, .01)[:, c])) for c in (0, 1)])
        n = float(tell('beeps')[0]); t.ok('the end is told when it has been heard', 5.45 < n < 6.1 + drops * gone, (n, drops))
        if not t.ok('then a sound in two parts, one of a script, two at once and one of a film, and silence where it is muted', len(rest) == 5, (show, said)): discard(img); return
        one, two, own, both, film = rest; long = lambda p: p[1] - p[0]; a, b = [float(x.split()[1]) for x in said if x.startswith('stands')]
        t.ok('left and right', all(near(hz(cut(p)[:, c]), 440 + 440 * c, 3) for p in (one, two) for c in (0, 1)), [hz(cut(p)[:, c]) for p in (one, two) for c in (0, 1)]); t.ok('it is as loud as it should be', near(level(cut(one)), 1, .03), level(cut(one))); t.ok('half the volume is half as loud', near(level(cut(two)), .5, .02), level(cut(two)))
        t.ok('the time Firefox tells is what has been heard: when it stops, only what has been handed over comes after it, 100 ms in the queue and 64 in the card', all(-.02 - drops * gone < x < .21 for x in (long(one) - a, long(one) + long(two) - b)), (long(one), a, long(one) + long(two), b, drops))
        cracks = [len(np.flatnonzero(np.diff(np.flatnonzero(np.r_[False, np.abs(np.diff(cut(p)[:, 0], 2)) > h, True])) > 480)) for p, h in ((one, 80), (two, 40))]; t.ok('no gap and no crack in it', sum(cracks) <= drops, (cracks, drops))
        t.ok('a sound that a script makes', tell('context') == ['48000', 'running'] and near(hz(cut(own)[:, 0]), 600, 3) and .95 - drops * gone < long(own) < 1.06 and near(level(cut(own)), 1, .03), (tell('context'), hz(cut(own)[:, 0]), long(own), level(cut(own))))
        x = cut(both)[:, 0]; f = np.abs(np.fft.rfft(x * np.hanning(len(x)))); at = lambda q: float(f[int((q - 5) * len(x) / 48000):int((q + 5) * len(x) / 48000) + 1].max() * 4 / len(x)); t.ok('two sounds at once, one of them in another rate', 1.4 - drops * gone < long(both) < 1.7 and at(500) > 8000 and at(700) > 8000 and at(600) < 1500, (long(both), at(500), at(600), at(700)))
        f = tell('film'); t.ok('a film with its sound, which begins after 0.9 seconds', 2.9 - drops * gone < long(film) < 3.2 and near(hz(cut(film)[:, 0]), 660, 3) and int(f[1]) <= 2 + drops and int(f[3]) > 90, (f, long(film), hz(cut(film)[:, 0]), drops)); t.eq('a page that asks for cameras and microphones is told that there are none', tell('devices'), ['0'])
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
    def denied(v):
        """What the processes of the browser are denied: the first one, then the set of all others"""
        rows = re.findall(r'(?m)^ *(\d+) +(\d+) .* %s(?:  without (.*?))?\r?$' % NAME.lower(), v.sh('ps -d')); pids = {r[0] for r in rows}; first = [r[2] for r in rows if r[1] not in pids]; return (first or [None])[0], {r[2] for r in rows if r[1] in pids}
    @group(200)
    def firefox_package(t):
        """The browser as an application: installed with a double click, its name, picture and permissions, its own folder, what its processes are denied, pages from a server in a process that reaches nothing, a second start, and removing it"""
        page = beside('firefox.html'); data = '/home/.apps/' + ID; img = own_image('firefox_package', ({},), mb=1536); f, off, _ = novafs.open_image(img, 'r+b'); fs = novafs.NovaFS(f, off)
        for n, d in {NAME + '.xvapp': open(PACKAGE, 'rb').read(), 'www/page.html': page, 'www/two.html': b'<!DOCTYPE html><title>Second</title><h1>two</h1>', 'sheet.pdf': pdf(), 'note.html': b'<!DOCTYPE html><title>Note</title><h1>from the drive</h1>'}.items(): fs.write('users/user/' + n, d)
        fs.close(); f.close(); v = t.desktop(image=img, snapshot=False, mem=4096, smp=4, alone=True); sh = v.sh; ask = 'Install an Application'; titles = lambda: [w['title'] for w in v.windows()]
        sh('open /home'); v.window('Home'); time.sleep(.6); v.press(NAME + '.xvapp', n=2); v.window(ask, timeout=20); t.ok('the package says what it is and what it may do', v.sees(NAME) and v.sees('It does not come from Mozilla.') and v.sees('Read and change all your files') and v.unseen('Change the volume*', timeout=0), v.texts()); t.shot(v, 'firefox-package')
        v.press('Install'); t.ok('it is installed', v.sees('It is installed for you*', timeout=40), v.texts()); sh('rm /home/%s.xvapp' % NAME); v.press('Open'); v.gone(ask); t.ok('it opens', wait(lambda: any(NAME in x for x in titles()), 40), titles()); v.window(NAME); t.ok('its name is in the menu bar and the Dock', v.sees(NAME, part='bar') and v.sees(NAME + '*', part='dock'), v.texts(part='bar'))
        t.ok('its profile is in the folder of the application', '.xevyron' in sh('ls -a ' + data) and not re.search(r'\.(xevyron|mozilla|cache)\b', sh('ls -a /home')), sh('ls -a %s /home' % data)); first, rest = denied(v)
        t.eq('it is denied what it has not asked for', first, 'system'); t.ok('and the processes for pages everything but playing and recording sound and compiling', 'network, files, programs, system, outside, camera' in rest, rest); t.ok('none of the others has more than the first', rest and all('system' in x and 'programs' in x for x in rest), rest); time.sleep(3); t.shot(v, 'firefox-first')
        v.key('alt-f4'); quiet = lambda: denied(v) == (None, set());
        if not wait(quiet, 4): v.key('ret')
        t.ok('closing the window ends all of it', wait(quiet, 15), sh('ps -d'))
        profile = re.search(r'(?m)^Path=(.*?)\r?$', sh('cat %s/.xevyron/%s/profiles.ini' % (data, NAME.lower()))); at = '%s/.xevyron/%s/%s/user.js' % (data, NAME.lower(), profile[1] if profile else 'none'); sh('echo \'%s\' > %s' % (PREFS.decode().strip(), at)); v.send('httpd 8000 /home/www > /dev/null &\n'); time.sleep(.5)
        def visit(what): v.sh('open %s %s >> /tmp/v.log 2>&1' % (ID, what))
        def checked(what):
            """Everything that the page tries in itself"""
            if not t.ok(what + ': the page comes to its end', wait(lambda: 'CHECK end' in sh('grep CHECK /tmp/v.log'), 60), sh('tail -n 20 /tmp/v.log')): return
            said = dict((m[1], (m[0], m[2])) for m in re.findall(r'CHECK (\w+) (\w+): ([^\r\n]*)', sh('grep CHECK /tmp/v.log'))); bad = {n: said.get(n, 'it said nothing') for n in CHECKS if said.get(n, ('',))[0] != 'ok'}; t.eq(what, bad, {})
        visit('http://localhost:8000/page.html'); checked('a page from a server, all checks'); t.ok('its process reaches nothing', 'network, files, programs, system, outside, camera' in denied(v)[1], denied(v))
        n = len(v.windows()); visit('http://localhost:8000/two.html'); t.ok('a second start opens its page in the browser that is running', wait(lambda: any('Second' in x for x in titles()), 15), titles()); t.eq('in the same window', len(v.windows()), n); t.eq('and ends', sh('ps -d').count('without system\n'), 1)
        visit('/home/note.html'); t.ok('a file of the user', wait(lambda: any('Note' in x for x in titles()), 15), titles()); t.ok('is read by a process of its own', 'network, programs, system, camera' in denied(v)[1], denied(v)); t.shot(v, 'firefox-installed')
        sh('open /home/sheet.pdf'); t.ok('a PDF file opens in it', wait(lambda: any('sheet.pdf' in x for x in titles()), 15), titles()); w = v.window(NAME); red = lambda: sum(p == (255, 0, 0) for p in picture(v.shot(os.path.join(TMP, 'firefox-pdf-%d.png' % v.p.pid))).crop((w['x'], w['y'] + 120, w['x'] + w['w'], w['y'] + w['h'])).resize((320, 160), 0).getdata()); t.ok('and shows its page', wait(lambda: red() > 200, 10), red())
        v.click(w['x'] + w['w'] - 24, w['y'] + 63); time.sleep(1.2); v.key('up'); v.key('up'); time.sleep(.3); v.key('ret'); time.sleep(1); v.click(w['x'] + w['w'] - 265, w['y'] + 344); about = v.window('About ' + NAME); time.sleep(1); im = picture(t.shot(v, 'firefox-about')); low = im.crop((about['x'] + 40, about['y'] + about['h'] - 34, about['x'] + about['w'] - 40, about['y'] + about['h'] - 4)); t.ok('it says about itself what it is, down to the last line, that it does not come from Mozilla', 300 < sum(min(p) > 150 for p in low.getdata()) < 6000 and about['w'] < 900, (about, sum(min(p) > 150 for p in low.getdata()))); v.key('alt-f4'); v.gone('About ' + NAME)
        t.eq('without a crash', crashes(v), [])
        v.key('ctrl-shift-w'); time.sleep(1.5)
        if not quiet(): v.key('ret')
        t.ok('it ends', wait(quiet, 15), sh('ps -d')); sh('echo %s=files >> /home/.config/permissions.conf; rm /tmp/v.log' % ID); visit('http://localhost:8000/page.html'); checked('without the permission for files, all checks'); first, _ = denied(v); t.eq('the user has taken that away from it', first, 'files, system'); t.eq('without a crash there too', crashes(v), [])
        sh('kill %s; sleep 2' % re.search(r'(?m)^ *(\d+) .* %s  without files, system' % NAME.lower(), sh('ps -d'))[1]); sh('xpkg remove %s' % ID); t.ok('removed', 'org' not in sh('xpkg list')); v.close(); discard(img)
