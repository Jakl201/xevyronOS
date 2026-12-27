"""Tests of what developers use: the compiler, the debugger, the build tool, the templates and the development application."""
import glob, os, random, re, sys, threading, time
from testkit import *
import novafs
from test_users import login

def with_files(name, tree):
    """A system whose user has these files in the folder src. tree: place there -> file here"""
    img = own_image(name, (dict(name='user', full='User', uid=1000, password='secret'),), sudo='nopassword'); f, off, _ = novafs.open_image(img, 'r+b'); fs = novafs.NovaFS(f, off); made = set()
    for to in tree:
        parts = ('users/user/src/' + to).split('/')
        for i in range(3, len(parts)):
            if '/'.join(parts[:i]) not in made: fs.mkdir('/'.join(parts[:i])); made.add('/'.join(parts[:i]))
    for to, path in tree.items(): fs.write('users/user/src/' + to, open(os.path.join(ROOT, path), 'rb').read())
    fs.close(); return img
def in_image(v, *paths):
    v.sh('sync'); f, off, _ = novafs.open_image(v.image, 'rb'); fs = novafs.NovaFS(f, off); r = [fs.read(fs.find(p)) for p in paths]; f.close(); return r

@group(100)
def compiler(t):
    """Programs that the compiler of the system has made do what the same sources do that clang has compiled."""
    b = build.Build(); obj = TMP + '/features.o'; elf = TMP + '/features'; b.run([b.cc] + build.COMMON + build.USER + ['-w', '-c', 'tools/xcc/features.c', '-o', obj]); b.run([b.lld, '-T', 'user/user.ld', '--gc-sections', '-static', '-nostdlib', '-o', elf, obj] + glob.glob(build.OUT + '/obj/user/user_lib_*.o') + glob.glob(build.OUT + '/obj/user/lib_string.c.o'))
    for name, what in ('sum', 'n'), ('long', 'A(n)'): open(TMP + '/%s.c' % name, 'w').write('#define A(...) ' + ' + '.join(['__VA_ARGS__'] * 16) + '\nint main(int n, char **v) { (void)v; return (A(A(A(%s)))) %% 251; }\n' % what)
    v = t.vm(image=with_files('xcc', {'clang': elf, 'features.c': 'tools/xcc/features.c', 'sum.c': TMP + '/sum.c', 'long.c': TMP + '/long.c', 'utest.c': 'user/bin/utest.c'}), cmdline='nogui', snapshot=False); login(v, 'user', 'secret'); sh = lambda c, s=30: v.sh(c, s)
    out = sh('cd /home/src; xcc -v features.c'); t.ok('compile a program with everything C has', 'features:' in out and 'error' not in out and 'warning' not in out, out); out = sh('/home/src/features'); t.ok('it computes what C demands', re.search(r'(\d+) checks, 0 failed', out), out)
    out = sh('chmod 755 /home/src/clang; /home/src/clang'); t.ok('clang agrees about that', re.search(r'(\d+) checks, 0 failed', out), out)
    out = sh('xcc sum.c -o sum && ./sum; echo =$?; xcc long.c -o long; echo =$?'); t.ok('a sum of 4096 parts is right, and one of 65536 is refused with a message', '=%d' % (4096 % 251) in out and 'nested too deeply, or an expression of too many parts' in out and '=1' in out.splitlines()[-1] and 'segmentation' not in out, out)
    out = sh('cd /home/src; xcc -v -o utest utest.c'); t.ok('compile the self test of the system', 'utest:' in out and 'error' not in out, out); out = sh('/home/src/utest'); t.ok('compiled this way it finds nothing wrong either', re.search(r'(\d{3}) checks?, 0 failed', out), out[-1500:])

@group(150)
def compiler_system(t):
    """The compiler translates all programs of the system, and itself."""
    files = {f.replace('\\', '/'): f for d in ('include/xevyron/*.h', 'user/lib/*.h', 'user/bin/*.c', 'user/apps/*.c', 'user/bin/*/*.*', 'user/apps/*/*.*') for f in glob.glob(d, root_dir=ROOT)}
    v = t.vm(image=with_files('xccsys', files), cmdline='nogui', snapshot=False); login(v, 'user', 'secret'); v.sh('cd /home/src; mkdir out'); bad, n, ms, size = {}, 0, 0, 0
    progs = {os.path.basename(f)[:-2]: [f] for f in files if f.endswith('.c') and f.count('/') == 2}
    for f in files:
        if f.endswith('.c') and f.count('/') == 3: progs.setdefault(f.split('/')[2], []).append(f)
    for name, src in sorted(progs.items()):
        out = v.sh('xcc -v -s -I user/lib -I include -o out/%s %s' % (name, ' '.join(sorted(src))), 30); m = re.search(r'(\d+) bytes in (\d+) ms', out); n += 1
        if not m or 'warning' in out or 'error' in out: bad[name] = out
        else: size += int(m[1]); ms += int(m[2])
    t.eq('all %d programs of the system can be compiled' % n, bad, {}); print('   %d programs, %d kB, %d ms' % (n, size // 1000, ms))
    v.sh('mkdir again; cd again'); xcc = ' '.join('../' + f for f in sorted(progs['xcc'])); out = v.sh('../out/xcc -s -I ../user/lib -o xcc %s; ./xcc -s -I ../user/lib -o xcc2 %s' % (xcc, xcc), 60); t.eq('the compiled compiler compiles itself', out.strip(), '')
    a, b, c = in_image(v, 'users/user/src/out/xcc', 'users/user/src/again/xcc', 'users/user/src/again/xcc2'); t.ok('and the results are all the same', a == b == c and len(a) > 200000, [len(x) for x in (a, b, c)])
    keep = os.environ.get('XEV_KEEP') # for a look at a system made of nothing else: the programs go to this folder
    if keep:
        for p in progs: open(os.path.join(keep, p), 'wb').write(in_image(v, 'users/user/src/out/' + p)[0])

class Xdb:
    def __init__(self, v, cmd): self.v = v; v.pos = len(v.log); v.send(cmd + '\n'); v.expect(r'\(xdb\) ', 10)
    def __call__(self, line): self.v.send(line + '\n'); m = self.v.expect(r'(?s)%s\r?\n(.*?)\(xdb\) ' % re.escape(line), 15); return m[1].decode(errors='replace').replace('\r', '').replace('\x1b[1m', '').replace('\x1b[0m', '').strip()
    def end(self): self.v.send('quit\n'); self.v.expect(r'[$#]\x1b?\S* ', 10)

@group(100)
def debugger(t):
    src = open(ROOT + '/tools/xcc/debuggee.c').read().split('\n'); at = lambda s: 1 + next(i for i, l in enumerate(src) if s in l)
    v = t.vm(image=with_files('xdb', {'debuggee.c': 'tools/xcc/debuggee.c'}), cmdline='nogui', snapshot=False); login(v, 'user', 'secret'); out = v.sh('cd /home/src; xcc debuggee.c && ./debuggee; echo =$?'); t.ok('the program runs by itself', 'total 50' in out and 'sum 10 Q 2' in out, out)
    x = Xdb(v, 'xdb debuggee'); has = lambda what, got, *parts: t.ok(what, all(p in got for p in parts), got)
    has('before the start nothing can be looked at', x('print total'), "is not running"); has('it stops in the first line of main', x('run'), 'The program has started', 'main  debuggee.c:%d' % at('int list[5]'))
    has('the next line', x('next'), ':%d' % at("char letter")); has('an array', x('print list'), 'list = {5, 3, 9, 1, 7}'); x('n'); x('n'); has('an empty line repeats', x(''), ':%d' % at('for (int i'))
    has('a character, a fraction', x('print letter') + x('print half'), "81 'Q'", '0.5'); has('a structure', x('print *n'), '{name = "first", next = 0x', 'at = {...}', 'weight = 1.25', 'flags = 5', 'on = false'); has('parts of it', x('print n->next->at.y') + x('print n->next->name') + x('p first.flags'), '= 4', '"second"', '= 5')
    has('an element, with a variable as its place', x('p list[2]') + x('p list[first.at.y]'), 'list[2] = 9', 'list[first.at.y] = 9'); has('an address', x('p &list[1]'), '= 0x7'); has('what is not known', x('p nothing'), "'nothing' is not known here"); has('nor a member', x('p n->nothing'), "no member 'nothing'")
    x('next'); has('step goes into a function', x('step'), 'twice  debuggee.c:%d' % at('int r = n * 2')); has('its parameter', x('p n'), 'n = 5'); has('who has called it', x('stack'), '#0  twice', '#1  main  debuggee.c:%d' % at('total += twice')); has('look at the caller', x('up') + x('p total'), 'main', 'total = 0'); has('and back', x('down'), 'twice')
    has('out returns', x('out'), 'The function has returned', 'main'); has('a breakpoint in a function', x('break sum_to'), 'line %d' % at('if (n <= 0)')); has('in a line of the file', x('break debuggee.c:%d' % at('calls++')), 'line %d' % at('calls++')); has('on to it', x('continue'), 'A breakpoint', ':%d' % at('calls++')); has('the value there', x('p r') + x('locals'), 'r = 6', 'int')
    has('change a variable', x('set r = 1000'), 'r = 1000'); has('delete it', x('delete %d' % at('calls++')), 'Removed'); out = x('c'); has('on to the other one; the change had its effect', out, 'total 1044', 'sum_to'); has('a function that calls itself', (x('c'), x('c'), x('stack'))[2], '#0  sum_to', '#1  sum_to', '#2  sum_to', '#3  main'); has('next stays in it, whatever it calls', (x('delete %d' % at('if (n <= 0)')), x('p n'), x('n'), x('n'), x('p n') + x('p below'))[4], 'n = 2', 'below = 1')
    has('to the end', x('c'), 'sum 10', 'The program has ended with'); has('a function that the library calls', x('break by_size') + x('run') + x('stack'), 'by_size', '(system library)', 'main  debuggee.c:%d' % at('sort(list')); has('out of there', (x('delete %d' % at('const int *x')), x('out'))[1], 'main'); has('registers and memory', x('registers') + x('memory %x' % 0x401000), 'rip 000000000040', '401000'); x('c')
    has('a crash is shown where it happens', (x('delete %d' % at('if (n <= 0)')), x('breaks'), x('run one two'), x('c'))[3] + x('p total'), 'Crash: No memory at this address (0x10)', '*(volatile int *)16', 'total = 54'); has('also when it happens in the library', (x('run one'), x('c'))[1] + x('stack'), 'Crash: No memory at this address (0x0)', '#0  strlen  (system library)', '#1  main  debuggee.c:%d' % at('strlen(argv[2])')); x.end()
    v.send('./debuggee\n'); v.expect(r'total 50', 10); v.expect(r'[$#]\x1b?\S* ', 10); t.ok('xcc -s leaves the information out', 'says nothing about its source' in v.sh('xcc -s -o plain debuggee.c; xdb plain'), v.sh('xdb plain'))

@group(100)
def projects(t):
    v = t.desktop(); sh = v.sh; out = sh('cd /home; mkdir Projects; cd Projects; xdev new'); t.ok('there are templates', all(x in out for x in ('window', 'widget', 'console', 'game')), out)
    out = sh('xdev new console "Word Count"'); t.ok('a project from a template', 'is ready' in out, out); t.ok('its names are filled in', 'id=dev.user.word-count' in sh('cat "Word Count/app.conf"') and 'exec=word-count' in sh('cat "Word Count/app.conf"') and '@' not in sh('cat "Word Count/app.conf"'), sh('cat "Word Count/app.conf"'))
    out = sh('cd "Word Count"; echo "one two three" > t; xdev build; ./word-count t'); t.ok('it can be built and works', '1 lines, 3 words' in out and 'warning' not in out, out); out = sh('xdev test'); t.ok('its tests pass', '1 of 1 passed' in out and 'warning' not in out, out)
    out = sh("echo 'int main(void) { return 3; }' > test/bad.c; xdev test; echo =$?; rm test/bad.c"); t.ok('a test that fails is reported', 'test/bad.c' in out and 'FAILED' in out and '1 of 2 passed' in out and '=1' in out, out); out = sh('xdev new console "Word Count"; cd ..; xdev new console "Word Count"'); t.ok('an existing folder is left alone', 'There is a folder with this name already' in out, out)
    out = sh('cd "/home/Projects/Word Count"; echo "int f(void) { return 1 +; }" > src/bad.c; xdev build; echo =$?; rm src/bad.c; cd ..'); t.ok('mistakes are shown with their place', 'src/bad.c:1:25: error:' in out and '=1' in out, out)
    for k, title in (('window', 'First Window'), ('widget', 'Goals'), ('game', 'Ball Game')):
        out = sh('cd /home/Projects; xdev new %s "%s"; cd "%s"; xdev build' % (k, title, title)); t.ok('the template %s can be built' % k, 'bytes in' in out and 'warning' not in out and 'error' not in out, out); sh('xpkg run . &'); w = v.window(title); time.sleep(.5); t.shot(v, 'template-' + k)
        if k == 'window': v.press('Clicked 0 times'); t.ok('and works', v.sees('Clicked 1 times'), v.texts()); v.click(w['x'] + w['w'] // 2, w['y'] + 115); v.type('Ada'); t.ok('with a field', v.sees('Hello, Ada!'), v.texts())
        if k == 'widget': v.press('One more'); t.ok('and works', v.sees('1 / 8'), v.texts())
        if k == 'game': v.key('spc'); t.ok('and works', not v.sees('Click or press Space', timeout=1), v.texts())
        v.key('alt-f4'); time.sleep(.3)
    out = sh('cd /home/Projects/Goals; xdev package; xpkg check ../dev.user.goals-1.0.xvapp; xpkg install ../dev.user.goals-1.0.xvapp; ls /home/Applications/dev.user.goals'); t.ok('and packed and installed', 'is installed' in out and 'The checksum is right' in out and 'src' not in out.split('installed')[1], out)

@group(100)
def studio(t):
    v = t.desktop(); sh = v.sh; has = lambda what, *parts: t.ok(what, all(v.sees(p) for p in parts), v.texts())
    sh('open studio'); w = v.window('Studio'); has('the start page offers templates', 'What do you want to make?', 'Window', 'Command', 'Game'); time.sleep(.4); t.shot(v, 'studio-start')
    v.press('Command'); v.sees('What is it called?'); time.sleep(.3); v.key('ctrl-a'); v.type('Counter\n'); w = v.window('Counter'); has('a new project opens', 'main.c', 'words.c', 'words.h', 'app.conf', 'Sources', 'Tests'); time.sleep(.3); t.shot(v, 'studio-project')
    v.key('ctrl-b'); has('Ctrl+B builds it', 'Built in*'); v.key('ctrl-r'); has('Ctrl+R runs it', 'Running', 'Type something for the program'); v.press('Type something for the program'); v.type('one two three\n'); has('what is typed is what the program reads', 'one two three'); v.key('ctrl-shift-r'); has('and it can be stopped', 'Stopped')
    v.press('words.c', nth=0, part=None); has('another file', 'src/words.c'); v.key('ctrl-end'); v.press('return n;', dx=0) if False else None; v.type('int broken = ;\n'); has('changes are marked', 'words.c •'); v.key('ctrl-b'); has('a mistake is shown where it is', 'something with a value is expected here*', 'words.c:13', 'Not built: there is a mistake'); time.sleep(.3); t.shot(v, 'studio-mistake')
    v.key('ctrl-z') ; [v.key('ctrl-z') for _ in range(3)]; v.key('ctrl-b'); has('after Undo it can be built', 'Built in*')
    src = open(ROOT + '/sdk/templates/console/src/words.c').read().split('\n'); line = 1 + next(i for i, l in enumerate(src) if 'inside = true' in l); v.key('ctrl-l'); v.sees('Go to line'); v.type('%d\n' % line); time.sleep(.3); v.key('f9'); v.key('ctrl-d'); has('the debugger starts', 'Running in the debugger'); v.press('Output'); v.press('Type something for the program'); v.type('one two\n')
    has('and stops at the breakpoint', 'A breakpoint', 'count_words', 'main', 'words.c:%d' % line); has('it shows the variables', 'n', 's', '"one two"', 'inside', 'false'); time.sleep(.3); t.shot(v, 'studio-debugger')
    v.key('f6'); has('F6: the next line', 'A step'); has('the variable has changed', 'true'); v.key('f5'); has('F5: on to the next word', 'A breakpoint'); v.key('f9'); time.sleep(.2); v.key('f8'); has('F8: out of the function', 'The function has returned');
    v.key('ctrl-shift-r'); has('stopped', 'Stopped'); v.press('main.c'); v.key('ctrl-shift-f'); v.sees('Find in all files*'); v.type('count_words\n'); has('search in the project', '“count_words”', 'words.h:2'); v.press('words.h:2'); has('a click goes there', 'src/words.h')
    v.key('ctrl-w'); t.becomes('Close Window ends it', lambda: [x for x in v.windows()], [])

@group(60)
def standard_c(t):
    """A program that knows nothing but standard C and POSIX, from both compilers. And the headers may come in any order, also together with xev.h."""
    import xevcc; elf = TMP + '/posix'; more = TMP + '/more'; t.eq('tools/xevcc.py makes programs', [xevcc.compile_link(['-w', '-o', elf, 'tools/xcc/posix.c']), xevcc.compile_link(['-Wall', '-o', more, 'tools/xcc/clang_only.c', '-lm'])], [0, 0])
    both = 'assert ctype errno fenv float inttypes langinfo limits locale math setjmp signal stdint stdio stdlib string strings time pthread uchar wchar wctype'.split(); a = TMP + '/both1.c'; c = TMP + '/both2.c'; body = 'int main(void) { printf("%s %g %d\\n", strerror(ENOENT), floor(2.5), isdigit(\'1\')); return clock_ms() == 0; }\n'
    mix = TMP + '/mix.c'; open(mix, 'w').write('#include <xev.h>\n#include <unistd.h>\nint main(void) { return 0; }\n'); open(a, 'w').write('#include <xev.h>\n' + ''.join('#include <%s.h>\n' % h for h in both) + body); open(c, 'w').write(''.join('#include <%s.h>\n' % h for h in both) + '#include <gui.h>\n' + body)
    v = t.vm(image=with_files('posix', {'clang': elf, 'more': more, 'posix.c': 'tools/xcc/posix.c', 'both1.c': a, 'both2.c': c, 'mix.c': mix}), cmdline='nogui', snapshot=False); login(v, 'user', 'secret'); sh = lambda c, s=30: v.sh(c, s)
    out = sh('cd /home/src; chmod 755 clang; ./clang'); t.ok('compiled by clang', re.search(r'(\d{3}) checks, 0 failed', out) and 'exec works' in out, out)
    out = sh('xcc posix.c && ./posix'); t.ok('compiled by xcc', re.search(r'(\d{3}) checks, 0 failed', out) and 'exec works' in out and 'warning' not in out, out)
    out = sh('chmod 755 more; ./more'); t.ok('thread-local variables: a hundred threads with their own ones', 'thread-local: 0 wrong, 7' in out, out); t.ok('what only clang can compile', '80000 4950 42 -7+24i clock' in out, out)
    for n in 'both1', 'both2': out = sh('xcc %s.c && ./%s' % (n, n)); t.ok('%s: together with the headers of the system' % n, 'no such file or directory 2 1' in out and 'error' not in out, out)
    out = sh('xcc mix.c'); t.ok('what cannot be combined says so', 'includes either <xev.h> or headers' in out, out)

@group(60)
def wide(t):
    """Wide characters, files in memory, locks of files, exact waiting, names at a folder, times, <fenv.h>: from both compilers."""
    import xevcc; elf = TMP + '/wide'; part = TMP + '/half'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Werror', '-o', elf, 'tools/xcc/wide.c']), 0); open(part, 'wb').write(open(elf, 'rb').read()[:3000])
    v = t.vm(image=with_files('wide', {'clang': elf, 'broken': part, 'wide.c': 'tools/xcc/wide.c'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); sh = lambda c, s=40: v.sh(c, s); good = lambda out: re.search(r'wide: (\d{3}) checks, 0 failed\r?\nthe other one before it\r?\nthe function that was named first runs last', out)
    out = sh('cd /home/src; chmod 755 clang; ./clang'); t.ok('compiled by clang', good(out), out); out = sh('xcc -o own wide.c && ./own'); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)
    out = sh('mkdir many; cd many; touch ' + ' '.join('f%d' % i for i in range(150)) + '; echo *'); t.eq('the shell gives a program as many names as there are', len(out.split()), 150); sh('rm *'); t.eq('also when it finds them itself', sh('ls').strip(), '')
    out = sh('chmod 755 ../broken; ../broken; echo =$?'); t.ok('a damaged program is not read as commands', '=127' in out and 'not found' not in out and out.count('\n') <= 2, out)
    out = sh('touch -d "2024-02-29 13:05:08" t; stat t; touch t; stat t; touch -d nonsense t; touch -d @999999999999999 t'); t.ok('touch sets a time', 'modified 2024-02-29 13:05:08' in out and out.count('2024-02-29') >= 1 and "'nonsense' is not a time" in out and 'invalid argument' in out, out)

@group(40)
def zones(t):
    """Time zones out of TZ, Bessel functions, and how much sound is waiting: from both compilers, with and without a sound card."""
    import xevcc; elf = TMP + '/zones'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Werror', '-o', elf, 'tools/xcc/zones.c', '-lm']), 0); good = lambda out, s: re.search(r'(^|\n)%s\r?\nzones: (\d{3}) checks, 0 failed' % s, out)
    v = t.vm(image=with_files('zones', {'clang': elf, 'zones.c': 'tools/xcc/zones.c'}), cmdline='nogui', snapshot=False, extra=vm.sound('none')); login(v, 'user', 'secret'); sh = lambda c, s=30: v.sh(c, s)
    out = sh('cd /home/src; chmod 755 clang; ./clang'); t.ok('compiled by clang', good(out, 'sound'), out); out = sh('xcc -o own zones.c && ./own'); t.ok('compiled by xcc', good(out, 'sound') and 'warning' not in out, out)
    out = sh('export TZ=UTC; date; export TZ=XYZ-14; date; unset TZ; date'); h = [int(x) for x in re.findall(r'(\d\d):\d\d:\d\d', out)]; t.ok('date follows TZ', len(h) == 3 and (h[1] - h[0]) % 24 == 14, out); v.close()
    v = t.vm(image=with_files('zones2', {'clang': elf}), cmdline='nogui', snapshot=False); login(v, 'user', 'secret'); out = v.sh('cd /home/src; chmod 755 clang; ./clang'); t.ok('without a sound card', good(out, 'no sound'), out)

@group(90)
def cplus(t):
    """C++ with its library: tools/xevcc.py compiles, a system runs it."""
    import xevcc; elf = TMP + '/cplus'; small = TMP + '/small'; two = TMP + '/two.cpp'; c = TMP + '/one.c'; open(two, 'w').write('#include <string>\n#include <cstdio>\nextern "C" int from_c(int);\nint main() { std::puts(("C and C++: " + std::to_string(from_c(20))).c_str()); }\n'); open(c, 'w').write('int from_c(int n) { return n * 2 + 2; }\n')
    made = []; work = [threading.Thread(target=lambda a=a: made.append(xevcc.compile_link(a))) for a in (['-w', '-o', elf, 'tools/xcc/cplus.cpp'], ['-Wall', '-Werror', '-std=c++20', '-O0', '-o', small, two, c, '-lstdc++', '-lm'])]; [w.start() for w in work]; [w.join() for w in work]; t.eq('tools/xevcc.py compiles C++, also together with C', made, [0, 0])
    v = t.vm(image=with_files('cplus', {'cplus': elf, 'small': small}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); sh = lambda c, s=40: v.sh(c, s)
    out = sh('cd /home/src; chmod 755 *; ./small'); t.ok('a small one, with a part in C', 'C and C++: 42' in out, out); out = sh('./cplus; echo =$?'); t.ok('exceptions, threads, streams, files, numbers and the rest', re.search(r'cplus: \d\d checks, 0 failed', out) and '=0' in out and 'line' not in out, out)
    out = sh('./cplus uncaught; echo =$?'); t.ok('an exception that nobody catches says what it is', 'uncaught exception of type std::runtime_error: nobody wants it' in out and '=134' in out, out); out = sh('./cplus noexcept; echo =$?'); t.ok('and one that leaves a noexcept function', 'terminating' in out and '=134' in out, out)
    out = sh('./cplus terminate; echo =$?'); t.ok('the program can have the last word', 'the last function' in out and '=134' in out, out); out = sh('echo 1 2 39 | ./cplus input'); t.ok('cin, cout, cerr, wcout and print in their order', re.search(r'sum 42\r?\ndone\r?\nä世\r?\nlast 1', out), out)
    out = sh('export SHOW_END=1; ./cplus input < /dev/null'); t.ok('objects of the program end in reverse order', out.rstrip().endswith('ba'), out)

@group(60)
def sockets(t):
    """Names of sockets, waiting with an end, looking without taking, reading at a place, semaphores, starting in another folder, 1200 threads, sizes of blocks: from both compilers."""
    import xevcc; elf = TMP + '/sockets'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Wextra', '-Werror', '-o', elf, 'tools/xcc/sockets.c']), 0); good = lambda out: re.search(r'sockets: (\d{3}) checks, 0 failed', out)
    v = t.vm(image=with_files('sockets', {'clang': elf, 'sockets.c': 'tools/xcc/sockets.c'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); out = v.sh('cd /home/src; chmod 755 clang; ./clang', 30); t.ok('compiled by clang', good(out), out)
    out = v.sh('xcc -o own sockets.c && ./own', 40); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)

@group(60)
def sharing(t):
    """What programs hand each other: descriptors, locks on files, semaphores; a thousand open files, how a connection ends, names of computers: from both compilers."""
    import xevcc; elf = TMP + '/sharing'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Wextra', '-Werror', '-o', elf, 'tools/xcc/sharing.c']), 0); good = lambda out: re.search(r'sharing: (\d{4}) checks, 0 failed', out)
    v = t.vm(image=with_files('sharing', {'clang': elf, 'sharing.c': 'tools/xcc/sharing.c'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); out = v.sh('cd /home/src; chmod 755 clang; ./clang', 30); t.ok('compiled by clang', good(out), out)
    out = v.sh('xcc -o own sharing.c && ./own', 40); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)

@group(60)
def large_program(t):
    """Programs from 4 MB are shown from their file: many at once, changed, deleted and replaced while they run, looked at by a debugger, and given back when the memory is needed."""
    import xevcc; elf = TMP + '/large'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-g', '-Wall', '-Wextra', '-Werror', '-o', elf, 'tools/xcc/large.c']), 0); t.ok('it is large enough', os.path.getsize(elf) > 4 << 20)
    v = t.vm(image=with_files('large', {'large': elf, 'large.c': 'tools/xcc/large.c'}), cmdline='nogui', snapshot=False, smp=4, mem=512); login(v, 'user', 'secret'); sh = v.sh
    sh('cd /home/src; chmod 755 large; cp large /tmp/large; cp large other'); good = 'large: right\n'
    for where in './large', '/tmp/large': t.eq(where + ' is right, also the second time', sh('%s; %s' % (where, where)), good * 2)
    out = sh(''.join('./large wait go > out%d & ' % i for i in range(8)) + 'sleep 1; ./large; touch go; sleep 1; cat out0 out1 out2 out3 out4 out5 out6 out7; rm go', 30); t.ok('eight at once', out.count('large: still right') == 8 and good in out, out)
    for what, do in ('deleted', 'rm large'), ('replaced', 'mv other large'): out = sh('./large wait go > out & sleep 0.3; %s; sleep 0.3; ./large; touch go; sleep 0.6; cat out; rm go; cp /tmp/large large' % do); t.ok('%s while it runs' % what, 'large: still right' in out and ('command not found' if what == 'deleted' else 'large: right') in out, out)
    t.eq('afterwards it can be written', sh('./large; echo more >> large; ./large; echo =$?'), good * 2 + '=0\n')
    out = sh('xcc large.c -o own && ./own && ls -l own', 40); t.eq('compiled by xcc', out.split('\n')[0] + '\n', good)
    x = Xdb(v, 'xdb own'); out = x('break far_away') + x('run') + x('stack'); t.ok('a debugger stops in code that was never used', re.search(r'#0\s+far_away', out) and re.search(r'#\d\s+main', out), out); x.end(); t.eq('and nothing of its breakpoints stays', sh('./own'), good)
    t.ok('the file is as before', in_image(v, 'users/user/src/large')[0] == open(elf, 'rb').read() + b'more\n'); bad = novafs.view(v.image).check(); t.ok('the disk is in order', not bad, bad)
def pattern_cases(n=6000, seed=1):
    """(flags, pattern, text, begin, end): random patterns in the way of POSIX, and what they match, worked out with Python: the first place, and there the longest"""
    r = random.Random(seed); out = []; sets = [('[ab]', '[ab]'), ('[^a]', '[^a]'), ('[b-d]', '[b-d]'), ('[[:digit:]]', '[0-9]'), ('[^[:alpha:]]', '[^A-Za-z]'), ('.', '[\\s\\S]')]
    def make(depth, plain): # -> (POSIX, Python). plain: without REG_EXTENDED, where | + ? do not exist and ( ) { } need a backslash
        parts = []; b = '\\' if plain else ''
        for _ in range(r.randint(1, 3)):
            k = r.random()
            if k < .5 or not depth: c = r.choice('aabbc1'); p = (c, c)
            elif k < .7: p = r.choice(sets)
            else:
                inner = [make(depth - 1, plain) for _ in range(1 if plain else r.randint(1, 3))]; p = (b + '(' + '|'.join(i[0] for i in inner) + b + ')', '(?:' + '|'.join(i[1] for i in inner) + ')')
            k = r.random()
            if k < .15: p = (p[0] + '*', p[1] + '*')
            elif k < .3 and not plain: q = r.choice('+?'); p = (p[0] + q, p[1] + q)
            elif k < .4: lo = r.randint(0, 2); q = r.choice(('%d' % (lo or 1), '%d,' % lo, '%d,%d' % (lo, lo + r.randint(1, 2)))); p = (p[0] + b + '{' + q + b + '}', p[1] + '{' + q + '}')
            parts.append(p)
        return ''.join(p[0] for p in parts), ''.join(p[1] for p in parts)
    while len(out) < n:
        plain = r.random() < .3; posix, python = make(2, plain); fold = r.random() < .2
        if r.random() < .15: posix, python = '^' + posix, '\\A(?:' + python + ')'
        if r.random() < .15: posix, python = posix + '$', python + '\\Z'
        for _ in range(3):
            text = ''.join(r.choice('aaabbbcd12' + 'AB' * fold) for _ in range(r.randint(0, 9))); ends = {}
            def fits(i, j): ends[j] = ends.get(j) or re.compile('(?:%s)(?=[\\s\\S]{%d}\\Z)' % (python, len(text) - j), re.I if fold else 0); return ends[j].match(text, i)
            out.append(((0 if plain else 1) | 2 * fold, posix, text, *next(((i, j) for i in range(len(text) + 1) for j in range(len(text), i - 1, -1) if fits(i, j)), (-1, -1))))
    return out
@group(90)
def patterns(t):
    """Regular expressions as POSIX wants them, compared with what Python finds, and lines for the log of the system: from both compilers."""
    import xevcc; elf = TMP + '/patterns'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Wextra', '-Werror', '-o', elf, 'tools/xcc/patterns.c']), 0); good = lambda out: re.search(r'patterns: 6\d{3} cases, (\d\d) checks, 0 failed', out)
    with open(TMP + '/patterns.txt', 'w', newline='\n') as f: f.writelines('%d\t%s\t%s\t%d\t%d\n' % c for c in pattern_cases())
    v = t.vm(image=with_files('patterns', {'clang': elf, 'patterns.c': 'tools/xcc/patterns.c', 'cases': TMP + '/patterns.txt'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); out = v.sh('cd /home/src; chmod 755 clang; ./clang cases', 60); t.ok('compiled by clang', good(out), out)
    out = v.sh('dmesg | grep patterns'); t.ok('syslog() writes into the log of the system', re.search(r'patterns\[\d+\]: one line with 4711 and a word', out) and 'not this' not in out, out)
    out = v.sh('xcc -o own patterns.c && ./own cases', 60); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)
@group(60)
def faults(t):
    """A program handles its own faults, with the registers and a stack for it, blocks signals, and knows where its stacks are: from both compilers."""
    import xevcc; elf = TMP + '/faults'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Wextra', '-Werror', '-Wno-infinite-recursion', '-o', elf, 'tools/xcc/faults.c']), 0); good = lambda out: re.search(r'faults: (\d\d+) checks, 0 failed', out)
    v = t.vm(image=with_files('faults', {'clang': elf, 'faults.c': 'tools/xcc/faults.c'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); out = v.sh('cd /home/src; chmod 755 clang; ./clang', 30); t.ok('compiled by clang', good(out), out)
    out = v.sh('xcc -o own faults.c && ./own', 40); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)
    for how in 'default', 'again', 'blocked', 'ignored', 'deep': out = v.sh('./clang %s; echo =$?' % how, 20); t.ok('it ends as it always did: ' + how, '=139' in out, out)

@group(60)
def confined(t):
    """What a program can take away from the parts it starts: files, connections, other programs, code. From both compilers."""
    import xevcc; elf = TMP + '/confined'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-Wall', '-Wextra', '-Werror', '-o', elf, 'tools/xcc/confined.c']), 0); good = lambda out: re.search(r'confined: (\d\d) checks, 0 failed', out)
    v = t.vm(image=with_files('confined', {'clang': elf, 'confined.c': 'tools/xcc/confined.c'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); out = v.sh('cd /home/src; chmod 755 clang; ./clang', 30); t.ok('compiled by clang', good(out), out)
    out = v.sh('xcc -o own confined.c && ./own', 40); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)

@group(60)
def mapping(t):
    """Files in memory, protection of memory, sockets between processes: from both compilers, as a user and as the system, on the disk and in /tmp."""
    import xevcc; elf = TMP + '/mapping'; t.eq('tools/xevcc.py makes the program', xevcc.compile_link(['-w', '-o', elf, 'tools/xcc/mapping.c']), 0)
    v = t.vm(image=with_files('mapping', {'clang': elf, 'mapping.c': 'tools/xcc/mapping.c'}), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); sh = lambda c, s=60: v.sh(c, s); good = lambda out: re.search(r'mapping: (\d{3}) checks, 0 failed', out)
    out = sh('cd /home/src; chmod 755 clang; ./clang /home/src'); t.ok('compiled by clang, on the disk', good(out), out); out = sh('./clang /tmp'); t.ok('in the memory file system', good(out), out); out = sh('sudo ./clang /home/src'); t.ok('as the system', good(out), out)
    out = sh('xcc -o own mapping.c && ./own /home/src'); t.ok('compiled by xcc', good(out) and 'warning' not in out, out)
    want = bytes((i * 7 + i // 4096 * 13 + 1) & 255 for i in range(3 * 4096)); out = sh('./clang leave /home/src/left'); t.ok('a program changes a mapped file and ends without a word', 'written' in out, out); t.ok('the changes are in the file', in_image(v, 'users/user/src/left')[0] == want)
    v.send('./clang leave /home/src/kept wait\n'); v.expect('written', 10); time.sleep(5); v.close(); f, off, _ = novafs.open_image(v.image, 'rb'); fs = novafs.NovaFS(f, off); got = fs.read(fs.find('users/user/src/kept')); f.close(); t.ok('a power cut while the program is still running: what is older than a few seconds is on the disk', got == want, len(got))

@group(60)
def numbers(t):
    """The maths of the library and the way between numbers and digits, run on this computer and compared with a calculation that has 60 digits."""
    sys.path.insert(0, os.path.join(ROOT, "tools", "hwmodel")); import numbers_model; numbers_model.run(t)

@group(80)
def examples(t):
    """The examples of the SDK are built and used."""
    v = t.desktop(); sh = v.sh; out = ''.join(sh('cd /home; xdev new %s %s; cd %s; xdev build' % (p.lower(), p, p), 20) for p in ('Notes', 'Life', 'Fetch')); t.ok('all of them can be built without a warning', out.count('is ready') == 3 and 'error' not in out and 'warning' not in out, out)
    out = sh('cd /home/Life; xdev test'); t.ok('Life: its test passes', '1 of 1 passed' in out, out)
    v.sh('cd /home/Notes; xpkg run . &'); v.window('Notes'); v.sees('Ctrl+N makes a note'); v.key('ctrl-n'); v.sees('Empty Note'); v.type('milk and bread'); v.key('ctrl-n'); t.ok('Notes: the first line is the name', v.sees('milk and bread')); v.type('second'); time.sleep(2.2); t.shot(v, 'example-notes'); v.key('ctrl-w'); v.gone('Notes')
    v.sh('cd /home/Notes; xpkg run . &'); v.window('Notes'); t.ok('they are there again', v.sees('milk and bread') and v.sees('second')); v.press(':trash'); v.sees('Delete this note?'); v.press('Delete'); t.ok('one can be deleted', v.unseen('second') and v.sees('milk and bread')); v.key('ctrl-w'); v.gone('Notes')
    sh('echo from outside > /home/plan.note; echo secret > /home/other.note; cd /home/Notes; xdev package; xpkg install ../*.xvapp; open /home/plan.note'); v.window('Notes'); t.ok('a file that is opened with it is shown, without the permission for files', v.sees('from outside'), v.texts()); w = v.window('Notes'); v.click(w['x'] + 420, w['y'] + 200); v.type('and more'); v.key('ctrl-w'); v.gone('Notes'); out = sh('cat /home/plan.note'); t.ok('and it can be changed', 'from outside' in out and 'and more' in out, out)
    v.sh('cd /home/Fetch; xpkg run . &'); v.window('Fetch'); v.press('https://'); v.key('ctrl-a'); v.type('http://127.0.0.1:9/\n'); t.ok('Fetch: an error becomes a sentence', v.sees('The server refused the connection.'), v.texts()); v.key('ctrl-a'); v.key('alt-f4'); v.gone('Fetch')
    v.sh('open /sys/help/developers.html'); v.window('Guide for Developers'); t.ok('the guide opens', v.sees('Permissions') and v.sees('Developers'), v.texts()); t.shot(v, 'developers-guide'); v.key('ctrl-w'); v.gone('Guide for Developers')
    v.sh('open terminal'); v.window('Terminal'); v.type('cd /home/Life; ./life\n'); t.ok('Life runs in the Terminal', v.sees('Step*') or any('alive' in x for x in v.texts()), v.texts()); time.sleep(1); t.shot(v, 'example-life'); v.type('q'); time.sleep(.3); v.type('echo back again\n'); t.ok('and leaves it as it was', v.sees('back again*') or any('back again' in x for x in v.texts()), v.texts())
