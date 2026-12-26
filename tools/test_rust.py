"""Tests of Rust: tools/xevrust.py, the definitions of the system that the crate libc got, and the standard library in the system."""
import os, re, shutil, subprocess, sys, threading, time
from testkit import *
from test_users import login
from test_developer import with_files

def rust(t, what, args, cwd=None):
    r = subprocess.run([sys.executable, '-B', ROOT + '/tools/xevrust.py'] + args, cwd=cwd or ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace'); t.ok(what, r.returncode == 0 and 'warning' not in r.stderr, r.stderr[-3000:]); return r

HEADERS = 'dirent dlfcn errno fcntl langinfo limits locale netdb poll pthread pwd sched semaphore signal spawn stdio stdlib string termios time unistd arpa/inet netinet/in netinet/tcp sys/file sys/ioctl sys/mman sys/resource sys/select sys/socket sys/stat sys/statvfs sys/time sys/uio sys/un sys/utsname sys/wait'.split()
def numbers(asm, name):
    """The values of a table of 64-bit numbers in what a compiler gives out as assembly"""
    body = re.search(r'^%s:\n((?:\s+\.(?:quad|zero|ascii|asciz)\s.*\n)+)' % name, asm, re.M)[1]; out = b''; short = {'n': 10, 't': 9, 'r': 13, 'b': 8, 'f': 12}
    for kind, value in re.findall(r'\.(\w+)\s+("(?:\\.|[^"\\])*"|[^\s#]+)', body):
        if kind == 'zero': out += bytes(int(value))
        elif kind == 'quad': out += (int(value, 0) & (1 << 64) - 1).to_bytes(8, 'little')
        else: out += bytes(int(o, 8) if o else short.get(e, ord(e)) if e else ord(c) for o, e, c in re.findall(r'\\([0-7]{1,3})|\\(.)|(.)', value[1:-1])) + bytes(kind == 'asciz')
    return [int.from_bytes(out[i:i+8], 'little') for i in range(0, len(out), 8)]

@group(120)
def rust_definitions(t):
    """What the crate libc says about the system is what its headers say: every number, and the size and the place of everything in a structure."""
    import xevcc; patch = open(ROOT + '/third_party/config/rust/library.patch', encoding='utf-8').read(); text = '\n'.join(l[1:] for l in re.search(r'\+\+\+ b/vendor/libc-[\d.]+/src/unix/xevyron/mod.rs\n(.*?)(?:\ndiff --git|\Z)', patch, re.S)[1].split('\n') if l[:1] == '+')
    names = [n for n, kind in re.findall(r'^pub const (\w+): ([\w:]+) =', text, re.M) if kind.split('::')[-1] in ('c_int', 'c_uint', 'c_short', 'c_ulong', 'c_long', 'c_uchar', 'c_char', 'usize', 'size_t', 'tcflag_t', 'speed_t', 'mode_t', 'nl_item', 'rlim_t', 'u8', 'u32', 'u64', 'i32', 'clockid_t', 'cc_t', 'in_addr_t', 'socklen_t', 'sa_family_t', 'c_ushort')]
    own = {'ip_mreq'} # only here so that the common part of the crate can be compiled
    structs = [(n, re.findall(r'^        pub (\w+):', b, re.M)) for n, b in re.findall(r'^    pub (?:struct|union) (\w+) \{\n(.*?)^    \}', text, re.M | re.S) if n not in own]
    plain = {n for n, _ in structs if n.endswith('_t') or n == 'fd_set'}; c = lambda n: n if n in plain or n == 'Dl_info' else 'struct ' + n; t.ok('there is something to compare', len(names) > 250 and len(structs) > 20, (len(names), len(structs)))
    def in_c(names):
        src = TMP + '/definitions.c'; asm = TMP + '/definitions.s'; have = [h for h in HEADERS if os.path.exists('%s/sdk/libc/%s.h' % (ROOT, h))]
        open(src, 'w').write(''.join('#include <%s.h>\n' % h for h in have) + '#include <stddef.h>\nconst unsigned long long table[] = {\n' + ''.join('(unsigned long long)(%s),\n' % n for n in names) + ''.join(''.join('%s,\n' % x for x in ['sizeof(%s)' % c(n), '_Alignof(%s)' % c(n)] + ['offsetof(%s, %s)' % (c(n), f.replace('sa_sigaction', 'sa_handler')) for f in fields]) for n, fields in structs) + '};\n')
        r = subprocess.run([xevcc.build.tool('clang')] + xevcc.FLAGS + xevcc.C_ONLY + ['-w', '-std=gnu17', '-ferror-limit=0', '-S', src, '-o', asm], capture_output=True, text=True); return r.stderr, asm
    err, asm = in_c(names); missing = sorted(set(re.findall(r"undeclared identifier '(\w+)'", err))); names = [n for n in names if n not in missing]
    err, asm = in_c(names); t.ok('the headers know all of it but %d numbers' % len(missing), not err and len(missing) < 25, err[-2000:] + ' '.join(missing))
    src = TMP + '/definitions.rs'; out = TMP + '/definitions-rust.s'
    values = ['libc::%s as u64' % n for n in names] + [x for n, fields in structs for x in ['size_of::<libc::%s>() as u64' % n, 'align_of::<libc::%s>() as u64' % n] + ['std::mem::offset_of!(libc::%s, %s) as u64' % (n, f) for f in fields]]
    open(src, 'w').write('#![feature(rustc_private)]\n#![allow(unnecessary_transmutes)]\nextern crate libc;\n#[unsafe(no_mangle)]\npub static table: [u64; %d] = [\n%s];\n' % (len(values), ''.join(v + ',\n' for v in values)))
    rust(t, 'the same in Rust', ['--crate-type', 'lib', '--emit', 'asm', '-A', 'non_upper_case_globals', '-o', out, src])
    a, b = numbers(open(asm).read(), 'table'), numbers(open(out).read(), 'table'); what = [v.replace(' as u64', '').replace('libc::', '') for v in values]
    t.eq('as many values', (len(a), len(b)), (len(what),) * 2); wrong = [(n, x, y) for n, x, y in zip(what, a, b) if x != y]; t.ok('%d numbers, sizes and places are the same' % len(what), not wrong, 'what, C, Rust: %r' % wrong[:40])

@group(150)
def rust_programs(t):
    """The standard library of Rust does in the system what it promises: files, processes, threads, connections, time, panics."""
    v = programs(t, 'rust', {'rtest': ['-O', 'tools/rust/rtest.rs'], 'rtest-debug': ['tools/rust/rtest.rs']})
    for name in 'rtest', 'rtest-debug':
        out = v.sh('./%s one "two words" ""' % name, 60); m = re.search(r'rtest: (\d+) checks, (\d+) failed', out); t.ok('%s finds nothing wrong (%s checks)' % (name, m[1] if m else '?'), m and m[2] == '0' and int(m[1]) > 140, out[-3000:])
    out = v.sh('./rtest --panic; echo =$?'); t.ok('a program that panics says so, and ends with 101', "panicked at" in out and 'rtest.rs' in out and 'on purpose' in out and '=101' in out, out)
    out = v.sh('export RUST_BACKTRACE=1; ./rtest-debug --panic', 40); t.ok('and shows the way there', 'rtest::fall' in out and 'rtest::main' in out, out)
    out = v.sh('./rtest --exit; echo =$?'); t.ok('the number at the end', '=7' in out, out); out = v.sh('./rtest --overflow; echo =$?'); t.ok('a stack that is too small ends the program', 'back again' not in out and '=0' not in out, out)
    out = v.sh('echo first line > in; echo second >> in; ./rtest --upper < in'); t.eq('standard input and output', out.replace('\r', ''), 'FIRST LINE\nSECOND\n')
    out = v.sh('./rtest --forever | head -n 1; echo over', 20); t.ok('a program whose reader has gone ends', 'over' in out, out)

def programs(t, name, what):
    made = {n: '%s/%s-%s' % (TMP, t.name, n) for n in what}; rust(t, 'the standard library is there', ['--library'])
    work = [threading.Thread(target=lambda n=n: rust(t, 'tools/xevrust.py makes ' + n, ['-o', made[n]] + what[n])) for n in what]; [w.start() for w in work]; [w.join() for w in work]
    v = t.vm(image=with_files(name, made), cmdline='nogui', snapshot=False, smp=4); login(v, 'user', 'secret'); v.sh('cd /home/src; chmod 755 *'); return v

@group(150)
def rust_packages(t):
    """cargo: a package of two crates, one of them with C in it and a build.rs, and the tests of a package as a program for the system."""
    d = TMP + '/rust-package'
    for p, _, _ in os.walk(d): os.chmod(p, 0o700) # OneDrive marks folders as read-only, and a copy of them is so as well
    if os.path.exists(d): shutil.rmtree(d)
    shutil.copytree(ROOT + '/tools/rust/package', d); rust(t, 'the standard library is there', ['--library'])
    rust(t, 'cargo build', ['cargo', 'build', '--release', '--offline'], d); r = rust(t, 'cargo test --no-run', ['cargo', 'test', '--no-run', '--offline', '--workspace'], d); tests = re.findall(r'Executable .*\((.*?)\)', r.stderr); t.eq('programs with tests', len(tests), 2)
    v = t.vm(image=with_files('rustpack', {'words': d + '/target/x86_64-unknown-xevyron/release/words', **{'test%d' % i: os.path.join(d, x) for i, x in enumerate(tests)}}), cmdline='nogui', snapshot=False); login(v, 'user', 'secret'); v.sh('cd /home/src; chmod 755 *')
    out = v.sh('./words the cat and the dog and the bird'); t.eq('it runs', out.replace('\r', ''), 'the 3\nand 2\nbird 1\ncat 1\ndog 1\nadded in C: 8\nfound by build.rs: xevyron\n')
    out = ''.join(v.sh('./test%d' % i) for i in range(len(tests))); t.ok('and so do its tests', len(re.findall(r'test result: ok. (\d+) passed; 0 failed', out)) == len(tests) and 'should panic ... ok' in out, out)
