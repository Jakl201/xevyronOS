#!/usr/bin/env python3
"""A compiler of Rust for programs of Xevyron OS that runs on another computer: rustc and cargo, with a standard library made for the system.

  python tools/xevrust.py -o hello hello.rs             a program; it understands the options of rustc
  python tools/xevrust.py cargo build --release         a package, in its folder; the program is in target/x86_64-unknown-xevyron/release
  python tools/xevrust.py --library                     only makes the standard library, which otherwise happens the first time

The standard library is the one that comes with the compiler (rustup component add rust-src), with the changes in third_party/config/rust/library.patch.
They fit one version of Rust, the one in third_party/config/rust/version.txt. What is made is kept in the build folder; the files of rustup stay as they are.
The program gets the library of the system, like those of tools/xevcc.py; C and C++ in a package (build.rs with the crate cc) are compiled by that.
Needs what build.py has built."""
import glob, hashlib, json, os, re, shutil, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [ROOT, ROOT + '/tools']
import xevcc
build = xevcc.build

HERE, CONFIG, TARGET = os.getcwd(), ROOT + '/third_party/config/rust', 'x86_64-unknown-xevyron'
SPEC, PATCH = '%s/%s.json' % (CONFIG, TARGET), CONFIG + '/library.patch'
OUT = build.OUT.replace('\\', '/') + '/rust'
SYSROOT = OUT + '/sysroot'
SETTINGS = dict(l.split(None, 1) for l in open(CONFIG + '/version.txt').read().splitlines() if l and l[0] != '#')

def find(name):
    p = shutil.which(name) or shutil.which(name, path=os.path.expanduser('~/.cargo/bin'))
    if not p: sys.exit('xevrust: %s is missing. Install rustup, see https://rustup.rs' % name)
    return p

def toolchain():
    """The way to call this version: the name of the day it was published, or the nightly one if that is it at the moment."""
    for name in SETTINGS['toolchain'], 'nightly':
        r = subprocess.run([find('rustc'), '+' + name, '-vV'], capture_output=True, text=True, env={**os.environ, 'RUSTUP_AUTO_INSTALL': '0'})
        if r.returncode == 0 and SETTINGS['commit'] in r.stdout: return '+' + name
    sys.exit('xevrust: Rust %s is missing. rustup toolchain install %s --profile minimal --component rust-src' % (SETTINGS['release'], SETTINGS['toolchain']))

def patched(text, hunks, name):
    """The lines of a file after the changes of a patch. What the patch does not find exactly where it should be is an error."""
    out, at = [], 0
    for start, lines in hunks:
        start = max(start - 1, 0); out += text[at:start]; at = start
        for l in lines:
            if l[0] == '+': out.append(l[1:]); continue
            if at >= len(text) or text[at] != l[1:]: sys.exit('xevrust: the patch does not fit %s, line %d' % (name, at + 1))
            if l[0] == ' ': out.append(text[at])
            at += 1
    return out + text[at:]

def apply(folder, patch):
    name, new, hunks, files = None, False, [], []
    for l in open(patch, encoding='utf-8', newline='').read().split('\n'):
        left = sum(x[0] != '+' for x in hunks[-1][1]) < hunks[-1][2] or sum(x[0] != '-' for x in hunks[-1][1]) < hunks[-1][3] if hunks else False
        if left: hunks[-1][1].append(l or ' ')
        elif l.startswith('--- '): new = l == '--- /dev/null'
        elif l.startswith('+++ '): name = l[4:].split('/', 1)[1].rstrip('\t'); hunks = []; files.append((name, new, hunks))
        elif m := re.match(r'@@ -(\d+)(?:,(\d+))? \+\d+(?:,(\d+))? @@', l): hunks.append((int(m[1]), [], int(m[2] or 1), int(m[3] or 1)))
    for name, new, hunks in files:
        p = '%s/%s' % (folder, name); os.makedirs(os.path.dirname(p), exist_ok=True)
        text = [] if new else open(p, encoding='utf-8', newline='').read().replace('\r\n', '\n').split('\n')
        r = '\n'.join(patched(text, [h[:2] for h in hunks], name)) + ('\n' if new else '')
        open(p, 'w', encoding='utf-8', newline='').write(r)
    return len(files)

class Alone:
    """Only one at a time makes the library; the others wait for it. The system takes the lock back when its owner ends, however that happens."""
    def __enter__(self):
        self.f = open(OUT + '/lock', 'a+b')
        while True:
            try:
                self.f.seek(0)
                if os.name == 'nt': import msvcrt; msvcrt.locking(self.f.fileno(), msvcrt.LK_NBLCK, 1)
                else: import fcntl; fcntl.flock(self.f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                return self
            except OSError: time.sleep(.2)
    def __exit__(self, *_): self.f.close()

def library(tool, loud=True):
    """Makes the standard library if it is not there yet, or if the compiler, the patch or the target have changed."""
    with Alone(): make_library(tool, loud)
def make_library(tool, loud):
    mark, want = SYSROOT + '/made', hashlib.sha256(b''.join(open(f, 'rb').read() for f in (SPEC, PATCH, CONFIG + '/version.txt'))).hexdigest()
    if os.path.exists(mark) and open(mark).read() == want: return
    if loud: print('xevrust: making the standard library', file=sys.stderr, flush=True)
    own = subprocess.run([find('rustc'), tool, '--print', 'sysroot'], capture_output=True, text=True, check=True).stdout.strip(); source = own + '/lib/rustlib/src/rust/library'
    if not os.path.exists(source): sys.exit('xevrust: the source of the library is missing. rustup component add rust-src --toolchain %s' % tool[1:])
    for d in ('/library', '/target', '/sysroot'): shutil.rmtree(OUT + d, ignore_errors=True)
    shutil.copytree(source, OUT + '/library'); apply(OUT + '/library', PATCH)
    env = {**os.environ, 'RUSTC_BOOTSTRAP': '1', 'RUSTFLAGS': '-Zforce-unstable-if-unmarked --remap-path-prefix=%s=/rust/library' % (OUT + '/library').replace('/', os.sep), 'CARGO_TARGET_DIR': OUT + '/target', '__CARGO_DEFAULT_LIB_METADATA': 'xevyron'}
    r = subprocess.run([find('cargo'), tool, 'build', '--release', '--offline', '--locked', '-Zjson-target-spec', '--target', SPEC, '--manifest-path', OUT + '/library/sysroot/Cargo.toml', '--features', 'backtrace', '--message-format=json-render-diagnostics'], cwd=OUT + '/library', env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding='utf-8')
    if r.returncode: sys.exit(r.stderr + '\nxevrust: the standard library could not be made')
    to = '%s/lib/rustlib/%s/lib' % (SYSROOT, TARGET); os.makedirs(to)
    for l in r.stdout.splitlines():
        m = json.loads(l) if l.startswith('{') else {}
        if m.get('reason') == 'compiler-artifact':
            for f in m['filenames']:
                if f.endswith(('.rlib', '.rmeta')) and '/%s/' % TARGET in f.replace('\\', '/'): shutil.copy(f, to)
    host = '%s/lib/rustlib/%s' % (own, re.search(r'host: (\S+)', subprocess.run([find('rustc'), tool, '-vV'], capture_output=True, text=True).stdout)[1])
    shutil.copytree(host + '/lib', SYSROOT + host[len(own):] + '/lib') # for build.rs and macros, which run here
    shutil.rmtree(OUT + '/target', ignore_errors=True); open(mark, 'w').write(want)

def flags():
    """What rustc has to know to link a program: the same as xevcc.py. In a file, because there are many objects."""
    words = ['-T', ROOT + '/user/user.ld', '-z', 'max-page-size=4096'] + xevcc.library() + ['--start-group'] + sorted(glob.glob(build.OUT + '/obj/third/lib*.a')) + ['--end-group']
    text = '\n'.join('"%s"' % w.replace('\\', '/') for w in words) + '\n'; p = OUT + '/link.txt'
    if not os.path.exists(p) or open(p).read() != text: open('%s.%d' % (p, os.getpid()), 'w').write(text); os.replace('%s.%d' % (p, os.getpid()), p)
    return ['--sysroot', SYSROOT, '-Zunstable-options', '-Clinker=' + build.tool('ld.lld').replace('\\', '/'), '-Clink-arg=@' + p]

def main(args):
    if not args: sys.exit(__doc__)
    tool = toolchain(); os.makedirs(OUT, exist_ok=True); library(tool)
    if args == ['--library']: return 0
    if args[0] != 'cargo': return subprocess.call([find('rustc'), tool, '--target', SPEC] + flags() + ([] if any(a.startswith('--edition') for a in args) else ['--edition', '2024']) + args, cwd=HERE)
    us = ' '.join(x.replace('\\', '/') for x in (sys.executable, ROOT + '/tools/xevcc.py')); name = TARGET.replace('-', '_')
    made = '--cfg=xevyron_library="%s"' % open(SYSROOT + '/made').read()[:16] # cargo does not look whether the standard library is another one, but it does look at the options
    env = {**os.environ, 'CARGO_ENCODED_RUSTFLAGS': '\x1f'.join(flags() + [made]), 'CC_' + name: us, 'CXX_' + name: us, 'AR_' + name: build.tool('llvm-ar'), 'CRATE_CC_NO_DEFAULTS': '1'}
    return subprocess.call([find('cargo'), tool] + args[1:2] + ['-Zjson-target-spec', '--target', SPEC] + args[2:], cwd=HERE, env=env)

if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
