#!/usr/bin/env python3
"""Runs Mozilla's own tests of SpiderMonkey, NSPR and NSS inside Xevyron OS.

  python tools/mozilla_tests.py jit [part of a path]...        js/src/jit-test
  python tools/mozilla_tests.py js [part of a path]...         js/src/tests/non262
  python tools/mozilla_tests.py test262 [part of a path]...    js/src/tests/test262, the tests of the language's standard
  python tools/mozilla_tests.py nspr [name]...                 nsprpub/pr/tests and nsprpub/lib/tests, one after the other on each machine. --debug: NSPR with its assertions
  python tools/mozilla_tests.py nss [part of a name]...        what gtests.sh, ssl_gtests.sh, cipher.sh, mpi.sh and ectest.sh of security/nss/tests do. Also with --debug
    --jitflags NAME   the sets of switches of Mozilla's lib/tests.py: none (as in Firefox, the default), ion, all, interp ...
    --slow            also what Mozilla marks as slow
    --every N         only each Nth test
    --machines N, --workers N, --mem MB, --timeout SECONDS     how much at the same time (3 machines with 6 programs each and 4096 MB), and how long one may take (150, as at Mozilla)
    --again           only what did not pass the last time
    --js FILE         another program than the one that `python tools/mozilla.py --test` built

Which tests there are, how each is called and what counts as passed is decided by Mozilla's own Python files in js/src/tests/lib. Only the running is done here: the files and a list
of commands go into images of the system, tools/xcc/suite.c works through the list there, and its answers are read from the images. The end says every test that did not pass."""
import collections, copy, json, os, re, struct, sys, threading, time, types

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
sys.path[:0] = [ROOT, ROOT + '/tools']
import mozilla, novafs, vm, xevcc
from test_developer import with_files
from test_users import login
from testkit import TMP

SRC = mozilla.SRC; HERE = SRC + '/js/src/tests'; THERE = '/tmp/m'
sys.path.append(HERE)
from lib import jittests, manifest, results, tests as mozilla_tests

SYSTEM = 'xevyron'; jittests.sys = types.SimpleNamespace(platform=SYSTEM) # what the tests get to know as their platform
def there(word):
    """A path of this computer as the system has it; any other word stays"""
    w = word.replace('\\', '/'); return THERE + w[len(SRC):] if w.lower().startswith(SRC.lower() + '/') else word

class Job:
    def __init__(self, test, cmd, heavy=False, first=False): self.test = test; self.cmd = cmd; self.heavy = heavy; self.first = first; self.rc = None

def run(name, jobs, files, js, machines=3, workers=6, mem=4096, timeout=150, smp=4, quiet=False, base=SRC, inside='js/src/tests', least=40, where=None):
    """Runs the jobs in the system; afterwards each has rc, out, err, ms and late. files: function from a list of jobs to the files that they need, which are below base, or to a dictionary from their names in the system;
    those that come first are done on every machine;
    where, inside: the folder in the system and the one in it in which the jobs begin; least: a machine for fewer jobs than that is not worth it"""
    suite = '%s/suite-%s-%d' % (TMP, name, os.getpid())
    if xevcc.compile_link(['-O2', '-Wall', '-Wextra', '-Werror', '-o', suite, 'tools/xcc/suite.c']): sys.exit('mozilla_tests: suite.c')
    machines = min(machines, max(1, len(jobs) // least)); said = []
    def machine(k):
        mine = [j for j in jobs if j.first] + [j for j in jobs if not j.first][k::machines]; own = '%s/%s-%d-%d' % (TMP, name, os.getpid(), k); v = img = None
        try:
            with open(own + '.pack', 'wb') as f:
                need = files(mine); need = need if isinstance(need, dict) else {p[len(base) + 1:]: p for p in need}
                for n in sorted(need): d = open(need[n], 'rb').read(); n = n.encode(); f.write(struct.pack('<2I', len(n), len(d)) + n + d)
            with open(own + '.jobs', 'wb') as f:
                for j in mine: d = (b'F' if j.first else b'H' if j.heavy else b'L') + b''.join(w.encode() + b'\0' for w in j.cmd); f.write(struct.pack('<I', len(d)) + d)
            img = with_files(os.path.basename(own), {**({'js': js} if js else {}), 'suite': suite, 'pack': own + '.pack', 'jobs': own + '.jobs'})
            v = vm.VM(image=img, snapshot=False, cmdline='nogui', mem=mem, smp=smp, limit=3 * 3600, log=open(own + '.log', 'wb')); login(v, 'user', 'secret')
            begin = time.time(); v.pos = len(v.log); v.send('cd /home/src; chmod 755 %s suite; ./suite pack %s jobs results %d %d %s; sync; echo su""ite-end\n' % ('js' if js else '', where or THERE, workers, timeout, inside))
            while True:
                m = v.expect(r'(\d+ files in [^\n]*|\d+ of \d+|suite: [^\n]*|suite-end)\r?\n', 1800)[1].decode()
                if m == 'suite-end': break
                if not quiet: print('  machine %d, %4d s: %s' % (k, time.time() - begin, m), flush=True)
            v.sh('sync')
        except Exception as e: said.append('machine %d: %s' % (k, str(e)[-3000:]))
        finally:
            if v: v.p.kill(); v.p.wait()
        if not img: return
        f, off, size = novafs.open_image(img, 'r+b'); fs = novafs.NovaFS(f, off); node = fs.find('users/user/src/results'); d = fs.read(node) if node else b''; f.close(); at = 0
        while at + 24 <= len(d):
            i, rc, ms, late, a, b = struct.unpack_from('<6i', d, at); at += 24; j = mine[i]; rc = rc or j.rc or 0 if j.first else rc; j.rc = rc; j.ms = ms; j.late = bool(late)
            j.out = d[at:at+a].decode('utf-8', 'replace'); j.err = d[at+a:at+a+b].decode('utf-8', 'replace'); at += a + b
        for p in img, own + '.pack', own + '.jobs': os.remove(p)
    work = [threading.Thread(target=machine, args=(k,)) for k in range(machines)]; [w.start() for w in work]; [w.join() for w in work]; os.remove(suite)
    return said

def below(folder): return [os.path.join(r, f).replace('\\', '/') for r, _, fs in os.walk(folder) for f in fs]

# --- jit-test -------------------------------------------------------------------------------------------------------------------------------------------------
def jit_jobs(parts, flags, slow):
    o = types.SimpleNamespace(valgrind=False, valgrind_all=False, test_reflect_stringify=None); found = [p for part in parts or [None] for p in jittests.find_tests(part and part.replace('/', os.sep))]
    tests = [jittests.JitTest.from_file(p, o) for p in dict.fromkeys(found)]; tests = [t for t in tests if slow or not t.slow]; r = []
    for t in (v for t in tests for v in t.copy_variants(mozilla_tests.get_jitflags(flags))):
        name = t.path; t.path = there(name); lib = THERE + '/js/src/jit-test/lib/'
        r.append(Job(t, t.command(['/home/src/js', '-p', lib + 'prologue.js'], lib, THERE + '/js/src/jit-test/modules/', '/tmp'), t.heavy)); t.path = name
    return r
def jit_files(jobs): return [p for d in ('tests', 'lib', 'modules') for p in below(SRC + '/js/src/jit-test/' + d)] + [HERE + '/shell.js'] + below(HERE + '/non262')
def jit_judge(j):
    o = types.SimpleNamespace(ignore_timeouts=set(), unusable_error_status=False); r = jittests.check_output(j.out, j.err, j.rc, j.late, j.test, o)
    return 'skipped' if r == jittests.OutputStatus.SKIPPED else 'passed' if r else 'failed'

# --- tests ----------------------------------------------------------------------------------------------------------------------------------------------------
class Asked:
    """Conditions such as skip-if(...) are JavaScript: the first time they are only collected, then the engine in the system answers them all."""
    def __init__(self): self.info = manifest.XULInfo('x86_64-gcc3', SYSTEM, False).as_js(); self.known = {}
    def test(self, cond, options=[]): return self.known.setdefault((cond, tuple(options)), False)
    def answer(self, js):
        jobs = [Job(k, ['/home/src/js', *k[1], '--no-baseline', '--no-blinterp', '-e', self.info, '-e', 'print(!!(%s))' % k[0]]) for k in self.known]; said = run('conditions', jobs, lambda _: [HERE + '/shell.js'], js, 1, quiet=True)
        for j in jobs:
            if j.rc != 0 or j.out not in ('true\n', 'false\n'): sys.exit('mozilla_tests: the condition %r: %r %s' % (j.test, j.rc, said or j.out + j.err))
            self.known[j.test] = j.out == 'true\n'
def js_jobs(kind, parts, flags, slow, js, take=lambda t: t):
    class Paths:
        @staticmethod
        def should_run(name): name = name.replace('\\', '/'); return name.startswith(kind + '/') and (not parts or any(p in name for p in parts))
    asked = Asked(); list(manifest.load_reftests(HERE.replace('/', os.sep), Paths, asked))
    if asked.known: asked.answer(js)
    tests = take([t for t in manifest.load_reftests(HERE.replace('/', os.sep), Paths, asked) if not t.random and (slow or not t.slow)]); r = []
    for t in tests:
        for f in mozilla_tests.get_jitflags(flags, none=[[]]):
            v = copy.copy(t); v.jitflags = t.jitflags + f
            r.append(Job(v, [there(w) for w in v.get_command(['/home/src/js'], '/tmp')], t.heavy))
    return [j for j in r if j.test.enable], sum(not j.test.enable for j in r)
def js_files(kind):
    every = [HERE + '/shell.js'] + below(HERE + '/' + kind)
    def files(jobs):
        mine = {(HERE + '/' + j.test.path).replace('\\', '/') for j in jobs}; look = [p for p in mine if '/module-code/' in p or '/import/' in p or '/dynamic-import/' in p or '/export/' in p]
        while look: # a test may import another one that is not run itself
            p = look.pop(); more = {mozilla.norm(os.path.dirname(p) + '/' + i) for i in re.findall(r'''['"](\.\.?/[\w./-]+\.js)['"]''', open(p, encoding='utf-8', errors='replace').read())} - mine; more = {m for m in more if os.path.exists(m)}; mine |= more; look += more
        leave = {p for p in every if p.endswith('.js') and not p.endswith(('/shell.js', '_FIXTURE.js')) and p not in mine} if kind == 'test262' else ()
        return [p for p in every if p not in leave]
    return files
def js_judge(j):
    if j.late: return 'failed'
    r = results.TestResult.from_output(types.SimpleNamespace(test=j.test, out=j.out, err=j.err, rc=j.rc)).result
    return 'passed' if (r == 'PASS') == j.test.expect and r != 'CRASH' else 'failed'

# --- NSPR -----------------------------------------------------------------------------------------------------------------------------------------------------
HELPERS = 'pipepong pipepong2 semapong sockpong semaerr1 thrpool_client'.split() # started by other tests
WORDS = {'getai': ['localhost'], 'mbcs': ['.'], 'cvar': ['-c', '20000']} # the first two do nothing without; cvar fails when 1,000 switches take less than the millisecond its clock can tell
SERVERS = 'select2 thruput tmoacc'.split() # wait for a client that somebody else starts
LIMITS = {'dlltest': 'no libraries that are loaded later', 'libfilename': 'the same: it loads one to ask for its file', 'forktest': 'no fork()', 'suspend': 'other threads cannot be stopped', 'sockopt': 'no TTL, type of service, multicast and segment size',
    'bigfile3': 'only for Windows: elsewhere nothing writes the file that it reads', 'op_noacc': 'expects an error that POSIX does not have', 'poll_er': 'expects that a socket without a connection says nothing'}
LIMITS_DEBUG = {**LIMITS, 'multiwait': LIMITS['poll_er']} # it looks at that only with its assertions
LONG = 'inrval alarm multiacc multiwait lock peek y2ktmo prpollml intrio ranfile provider'.split() # one of them for each machine first, so that they do not come one after the other
def nspr(parts=(), debug=False, machines=8, timeout=200, quiet=False):
    """As Mozilla's runtests.pl: passed is what ends with 0. They use the same files, ports and semaphores, so there is only one at a time on a machine."""
    base = mozilla.HOME + mozilla.Nspr.places[debug]; names = sorted(n[:-4] for n in os.listdir(base + '/bin') if n.endswith('.elf')); jobs = [Job(types.SimpleNamespace(path=n, jitflags=[]), ['./' + n, *WORDS.get(n, [])]) for n in sorted(names, key=lambda n: LONG.index(n) if n in LONG else 99) if n not in HELPERS + SERVERS and (not parts or n in parts)]
    if not jobs: sys.exit('mozilla_tests: no such tests')
    said = run('nspr', jobs, lambda _: [base + '/bin/' + n for n in names], None, machines, 1, 1024, timeout, quiet=quiet, base=base, inside='bin', least=8, where='/home/src/nspr') # not in /tmp: there a file ends at 1 GB
    limits = LIMITS_DEBUG if debug else LIMITS
    for j in jobs: bad = j.rc or j.late; j.verdict = 'no answer' if j.rc is None else ('known limit' if bad else 'passed although not expected') if j.test.path in limits else 'failed' if bad else 'passed'
    return collections.Counter(j.verdict for j in jobs), [j for j in jobs if j.verdict not in ('passed', 'known limit')], said, jobs

# --- NSS ------------------------------------------------------------------------------------------------------------------------------------------------------
NSS = SRC + '/security/nss'
SHARDS = {'ssl_gtest': 24, 'pk11_gtest': 12, 'freebl_gtest': 4, 'mozpkix_gtest': 2, 'softoken_gtest': 1, 'smime_gtest': 1, 'cryptohi_gtest': 1, 'der_gtest': 1, 'certdb_gtest': 1, 'certhigh_gtest': 1, 'util_gtest': 1, 'base_gtest': 1}
def answers(uses): return ''.join('%s\n' % {'sign': 0, 'kex': 2, 'ca': '5\n6'}[u] for u in uses) + '9\nn\n%s\n\nn\n' % ('y' if 'ca' in uses else 'n') # what certutil asks; certscript of tests/common/certsetup.sh
KINDS = {'rsa': '-k rsa -g 1024', 'rsa2048': '-k rsa -g 2048', 'rsa8192': '-k rsa -g 8192', 'rsapss': '-k rsa -g 1024 --pss', 'rsapss384': '-k rsa -g 1024 --pss -Z SHA384', 'rsapss512': '-k rsa -g 2048 --pss -Z SHA512', 'rsapss_noparam': '-k rsa -g 2048 --pss -Z', 'dsa': '-k dsa -g 1024',
    'p256': '-k ec -q nistp256', 'p384': '-k ec -q secp384r1', 'p521': '-k ec -q secp521r1', 'rsa_ca': '-t CT,CT,CT -k rsa -g 1024', 'rsa_chain': '-c rsa_ca -k rsa -g 1024', 'rsapss_ca': '-t CT,CT,CT -k rsa -g 1024 --pss', 'rsapss_chain': '-c rsa_pss_ca -k rsa -g 1024', 'rsa_ca_rsapss_chain': '-c rsa_ca -k rsa -g 1024 --pss-sign',
    'ecdh_rsa': '-c rsa_ca -k ec -q nistp256', **{'delegator_' + n: a + ' --extGeneric 1.3.6.1.4.1.44363.44:not-critical:in/empty' for n, a in (('p256', '-k ec -q nistp256'), ('rsae2048', '-k rsa -g 2048'), ('rsa_pss2048', '-k rsa -g 2048 --pss'))}}
def make_cert(db, number, name, kind, *uses): # as make_cert there
    k = KINDS[kind]; k = k[:-3] if k.endswith(' -Z') else k if '-Z' in k else k + ' -Z SHA256'
    return 'bin/certutil -S -z in/noise -d %s -n %s -s CN=%s %s%s -m %d -w -2 -v 120 %s -1 -2 < in/%s' % (db, name, name, '' if '-t ' in k else '-t ,, ', '' if '-c ' in k else '-x', number, k, '-'.join(uses))
SSL_CERTS = '''client rsa sign,rsa rsa sign kex,rsa2048 rsa2048 sign kex,rsa8192 rsa8192 sign kex,rsa_sign rsa sign,rsa_pss rsapss sign,rsa_pss384 rsapss384 sign,rsa_pss512 rsapss512 sign,rsa_pss_noparam rsapss_noparam sign,rsa_decrypt rsa kex,ecdsa256 p256 sign,ecdsa384 p384 sign,
ecdsa521 p521 sign,ecdh_ecdsa p256 kex,rsa_ca rsa_ca ca,rsa_chain rsa_chain sign,rsa_pss_ca rsapss_ca ca,rsa_pss_chain rsapss_chain sign,rsa_ca_rsa_pss_chain rsa_ca_rsapss_chain sign,ecdh_rsa ecdh_rsa kex,dsa dsa sign,delegator_ecdsa256 delegator_p256 sign,
delegator_rsae2048 delegator_rsae2048 sign,delegator_rsa_pss2048 delegator_rsa_pss2048 sign'''
def step(name, line, first=False, want=0, heavy=False, **more): return Job(types.SimpleNamespace(path=name, jitflags=[], want=want, **more), ['/bin/sh', '-c', 'export NSS_STRICT_SHUTDOWN=1; export NSS_DEFAULT_DB_TYPE=sql; export NSS_MAX_MP_PBE_ITERATION_COUNT=100; ' + line], heavy, first)
def ssl_certs():
    yield step('certificates for ssl_gtest', 'mkdir ssl && bin/certutil -N -d ssl --empty-password', True)
    for i, c in enumerate(SSL_CERTS.replace('\n', '').split(',')): yield step('certificate ' + c, make_cert('ssl', i + 1, *c.split()), True)
def gtests():
    for name, n in SHARDS.items():
        for i in range(n):
            d = '%s-%d' % (name, i); part = 'export GTEST_TOTAL_SHARDS=%d; export GTEST_SHARD_INDEX=%d; ' % (n, i) if n > 1 else ''; own = 'mkdir %s && bin/certutil -N -d %s --empty-password && %s && ' % (d, d, make_cert(d, 1, 'dummy', 'p256', 'sign')) # tests/gtests/gtest_db.sh
            yield step(d, part + ('mkdir %s && cd %s && ../bin/ssl_gtest -d ../ssl' % (d, d) if name == 'ssl_gtest' else own + ('unset NSS_MAX_MP_PBE_ITERATION_COUNT; ' if name == 'softoken_gtest' else '') + 'bin/%s -s src/gtests/%s -d %s -w' % (name, name, d)), heavy=name == 'smime_gtest', gtest=True)
def ciphers(): # tests/cipher/cipher.sh, tests/mpi/mpi.sh, tests/ec/ectest.sh
    for l in open(NSS + '/tests/cipher/cipher.txt'):
        w = l.split()
        if not w or w[0] == '#': continue
        line = 'bin/bltest -T -m %s -d src/cmd/bltest' % w[1].replace('_-', ' -'); many = not re.match('ecdsa|sha3', w[1])
        yield step('cipher ' + w[2], ' && '.join('%s -1 %d -2 %d -8' % (line, a, b) for a in range(8) for b in range(8)) if many else line)
    for l in open(NSS + '/tests/cipher/gcm.txt'):
        w = l.split()
        if w and w[0] != '#': yield step('gcm ' + w[2], 'bin/pk11gcmtest aes kat gcm src/cmd/pk11gcmtest/tests/' + w[1])
    yield step('rsapoptst', 'bin/rsapoptst -t e_n_p,d_n_q,d_p_q,e_d_n -r 10')
    for n in re.findall(r'^\s+\{ "([\w-]+)", test_\w+,', open(NSS + '/cmd/mpitests/mpi-test.c').read(), re.M):
        if n != 'list': yield step('mpi ' + n, 'bin/mpi_tests ' + n, want=None, never='(?i)error|Assertion failure')
    for n in 'fbectest', 'pk11ectest': yield step(n, 'bin/%s -n -d' % n, never='(?i)not okay|Assertion failure')
def certs(): # what cert.sh prepares for the other scripts: a database with all keys and authorities, one for the server, one for the user
    yield step('databases', 'mkdir ca srv user copy && ' + ' && '.join('bin/certutil -N -d %s -f in/pw' % d for d in ('ca', 'srv', 'user', 'copy')), True)
    n = 0; key = {'': '-k rsa -g 2048', '-ec': '-k ec -q nistp256', '-dsa': '-k dsa -g 1024'}
    def one(name, subject, by, kind, rest):
        nonlocal n; n += 1; return step('certificate ' + name, 'bin/certutil -S -z in/noise -d ca -f in/pw -n %s -s "%s" -c TestCA%s -t ,, -m %d -w -2 -v 60 %s -Z SHA256 %s' % (name, subject, by, n, key[kind], rest), True)
    for a in key: n += 1; yield step('authority TestCA' + a, 'bin/certutil -S -z in/noise -d ca -f in/pw -n TestCA%s -s "CN=NSS Test CA%s,O=BOGUS NSS,C=US" -t CTu,CTu,CTu -x -m %d -w -2 -v 60 %s -Z SHA256 -1 -2 < in/ca && ' % (a, a, n, key[a])
        + 'bin/certutil -L -d ca -n TestCA%s -a > ca%s.pem && ' % (a, a) + ' && '.join('bin/certutil -A -d %s -f in/pw -n TestCA%s -t TC,C,C -a -i ca%s.pem' % (d, a, a) for d in ('srv', 'user')), True)
    for who, subject, db in ('localhost', 'CN=localhost,OU=server%s,O=BOGUS NSS,C=US', 'srv'), ('TestUser', 'CN=Test User%s,E=TestUser%s@bogus.com,O=BOGUS NSS,C=US', 'user'):
        for end, by, kind in ('', '', ''), ('-ec', '-ec', '-ec'), ('-dsa', '-dsa', '-dsa'), ('-ecmixed', '', '-ec'), ('-dsamixed', '', '-dsa'):
            yield one(who + end, subject.replace('%s', end), by, kind, ''); yield step('pk12util ' + who + end, 'bin/pk12util -o %s.p12 -n %s -d ca -k in/pw -w in/pw && bin/pk12util -l %s.p12 -w in/pw && bin/pk12util -i %s.p12 -d %s -k in/pw -w in/pw' % ((who + end,) * 4 + (db,)), True)
def utilities():
    """The parts of tools.sh, smime.sh, sdr.sh and cert.sh that ask for one answer each, with the files in which Mozilla keeps those of other versions and of OpenSSL"""
    T = 'src/tests/tools/'; S = 'src/tests/smime/'; first = lambda *a, **k: step(*a, first=True, **k); pk = lambda n, o='': 'bin/pk12util -i %s%s.p12 -d copy -k in/pw %s' % (T, n, o)
    yield first('certutil -V', 'bin/certutil -V -d srv -f in/pw -n localhost -u V -e && bin/certutil -V -d user -f in/pw -n TestUser -u C -e'); yield first('certutil -V: not for that', 'bin/certutil -V -d user -f in/pw -n TestUser -u L -e', want=255)
    yield first('certutil -K', 'bin/certutil -K -d user -f in/pw', has='(?s)rsa.*TestUser'); yield first('certutil: wrong password', 'bin/certutil -K -d user -f in/wrong', want=255)
    for n, o in ('TestOldCA', '-w in/pw'), ('TestOldAES128CA', '-w in/pw'), ('PKCS5WithImplicitKDF', '-W password'), ('pbmac1-valid-sha256', '-W 1234'), ('pbmac1-valid-sha256-sha512', '-W 1234'), ('pbmac1-valid-sha512', '-W 1234'), ('TestRSAPSS', '-W ""'): yield first('pk12util ' + n, pk(n, o))
    for i in 768, 1024:
        for j in 'seed', 'priv', 'both': yield first('pk12util ml-kem-%d-%s' % (i, j), pk('openssl-ml-kem-%d-%s' % (i, j), '-W test'))
    for n in 'bad-iter', 'bad-salt', 'no-length': yield first('pk12util pbmac1-invalid-' + n, 'bin/pk12util -l %spbmac1-invalid-%s.p12 -d copy -k in/pw -W 1234 -I' % (T, n), want=19)
    # tools.sh asks for corrupted_cert_bag.p12, which is not there under this name, and so for 17, the answer to a file that cannot be opened. The one that is there is refused a step later
    yield first('pk12util corrupted_cert_bag', 'bin/pk12util -I -l %scorrupted_cert_bag.pk12 -W start' % T, want=19, has='decode iterate bags failed'); yield first('pk12util: no such file', 'bin/pk12util -I -l %scorrupted_cert_bag.p12 -W start' % T, want=17); yield first('certutil -K: rsaPss', 'bin/certutil -d copy -K -f in/pw', has=r'<[0-9 ]*> *rsaPss')
    for h in 'SHA1', 'SHA256', 'SHA384', 'SHA512':
        for who in 'TestUser', 'TestUser-ec':
            f = '%s.%s' % (who, h); sign = 'bin/cmsutil -S -G%%s -N %s -H %s -i %salice.txt -d user -p nss -o %s' % (who, h, S, f)
            yield first('cmsutil -S -T ' + f, sign % ' -T' + ' && bin/cmsutil -D -i %s -c %salice.txt -d srv' % (f, S)); yield first('cmsutil -S ' + f, sign % '' + ' && bin/cmsutil -D -i %s -d srv' % f, has='(?i)message')
            yield first('cmsutil -D: other text ' + f, sign % ' -T' + ' && bin/cmsutil -D -i %s -c %sbob.txt -d srv' % (f, S), want=1)
    yield first('cmsutil -E', 'bin/cmsutil -E -r TestUser@bogus.com -i %salice.txt -d user -p nss -o mail.env && bin/cmsutil -D -i mail.env -d user -p nss' % S, has='(?i)message')
    yield first('pk12util Fran', 'bin/pk12util -d user -i %sinterop-openssl/Fran.p12 -W nss -K nss && bin/pk12util -d user -i %sinterop-openssl/Fran-ec.p12 -W nss -K nss' % (S, S))
    for n in sorted(os.listdir(NSS + '/tests/smime/interop-openssl')):
        if n.endswith('.env'): yield first('cmsutil -D ' + n, 'bin/cmsutil -D -i %sinterop-openssl/%s -d user -p nss' % (S, n), has='This is a test message to Fran')
    yield first('p7sign', 'bin/p7sign -d user -k TestUser -i %salice.txt -o p7 -p nss -e && bin/p7verify -d srv -c %salice.txt -s p7' % (S, S), has='Signature is valid'); yield first('p7env', 'bin/p7env -d user -r TestUser -i %salice.txt -o p7e && bin/p7content -d user -i p7e -p nss' % S, has='(?i)message')
    for i, (text, o) in enumerate((('Test1', ''), ('The quick brown fox jumped over the lazy dog', ''), ('1234567', ''), ('TestDES3', ' -m des3'))): yield first('sdrtest %d' % (i + 1), 'bin/sdrtest -d copy -o sdr%d -t "%s" -f in/pw%s && bin/sdrtest -d copy -i sdr%d -t "%s" -f in/pw' % (i, text, o, i, text))
    yield first('modutil', 'bin/modutil -force -dbdir copy -add mine -libfile libpkcs11testmodule.so && bin/modutil -dbdir copy -list', has='Test PKCS11 Public Certs Token'); yield first('modutil: no such library', 'bin/modutil -force -dbdir copy -add none -libfile libnone.so', want=None, has='(?i)error'); yield first('built-in authorities', 'bin/certutil -L -d copy -h "Builtin Object Token"', want=None)
def connections():
    """sslauth.txt, sslstress.txt and sslcov.txt of ssl.sh, without the lines for more than one name of a server"""
    port = 20000; rows = lambda n: [l.split(None, k) for l in open(NSS + '/tests/ssl/%s.txt' % n) if l.strip() and l.lstrip()[0] != '#']; var = {}; words = lambda w: re.sub(r'(?<!\\)_', ' ', w).replace(r'\\_', '_').split()
    for n, v in re.findall(r'^ *(\w*(?:SUITES|GROUPS))="(.*)"$', open(NSS + '/tests/ssl/ssl.sh').read(), re.M): var[n] = re.sub(r'\$\{(\w+)\}', lambda m: var.get(m[1], ''), v) # as the shell does it, one line after the other
    def one(name, server, client, vs='ssl3:tls1.2', want=0):
        nonlocal port; port += 1; s = ['bin/selfserv', '-D', '-p', port, '-d', 'srv', '-n', 'localhost', '-e', 'localhost-ecmixed', '-e', 'localhost-ec', '-S', 'localhost-dsa', '-w', 'nss', *server, '-V', vs, '-H', '1']
        j = step(name, '', want=want); j.cmd = ['/home/src/suite', 'pair', str(port), 'src/tests/ssl/sslreq.dat', *map(str, s), '--', *(str(port) if w == 'PORT' else w for w in client)]; return j
    k = 4
    for ec, value, sp, cp, name in rows('sslauth'):
        if ec == 'SNI': continue
        yield one('connection ' + name.strip(), words(sp), ['bin/tstclnt', '-4', '-p', 'PORT', '-h', 'localhost', '-f', *words(cp), '-d', 'user'], 'tls1.0:tls1.3' if 'TLS 1.3' in name else 'ssl3:tls1.2', int(value) and 'any')
    for ec, value, sp, cp, name in rows('sslstress'):
        if ec == 'SNI': continue
        yield one('many connections ' + name.strip(), words(sp), ['bin/strsclnt', '-4', '-q', '-p', 'PORT', '-d', 'user', '-w', 'nss', *words(cp), '-V', 'ssl3:tls1.2', 'localhost'], want=int(value))
    for ec, most, param, sig, name in rows('sslcov'):
        if sig == 'RSA-PSS': continue
        new = most == 'TLS13'; groups = {'XYBER': 'xyber768d00', 'MLKEM219': 'x25519mlkem768', 'MLKEM256': 'secp256r1mlkem768'}.get(ec) or var['NON_PQ_GROUPS']; top = {'TLS10': 'tls1.0', 'TLS11': 'tls1.1', 'TLS12': 'tls1.2', 'TLS13': 'tls1.3'}.get(most, 'ssl3')
        yield one('cipher suite ' + name.strip(), var['TLS13_CIPHER_SUITES' if new else 'CIPHER_SUITES'].split(), ['bin/tstclnt', '-4', '-p', 'PORT', '-h', 'localhost', '-c', param, '-I', groups, '-V', ('tls1.0:' if new else 'ssl3:') + top, '-f', '-d', 'user', '-v', '-w', 'nss'], 'tls1.0:tls1.3' if new else 'ssl3:tls1.2')
def nss_files(jobs):
    base = mozilla.HOME + mozilla.Nss.places[jobs[0].debug] + '/bin/'; used = {n for j in jobs for n in re.findall(r'(?<![\w/])(?:\.\./)?bin/([\w-]+)', ' '.join(j.cmd)) if n != 'sh'}; own = TMP + '/nss-in-%d' % os.getpid(); os.makedirs(own, exist_ok=True); r = {'bin/' + n: base + n for n in sorted(used)}
    write = lambda n, d: open(own + '/' + n, 'wb').write(d); write('noise', os.urandom(2048)); write('empty', b''); write('pw', b'nss\n'); write('wrong', b'bogus\n')
    for u in ('sign',), ('kex',), ('sign', 'kex'), ('ca',): write('-'.join(u), answers(u).encode())
    r.update({'in/' + n: own + '/' + n for n in os.listdir(own)})
    for d in 'gtests/common', 'gtests/pk11_gtest', 'gtests/freebl_gtest/kat', 'gtests/der_gtest', 'cmd/bltest/tests', 'cmd/pk11gcmtest/tests', 'tests/tools', 'tests/smime', 'tests/ssl': r.update({'src' + p[len(NSS):]: p for p in below(NSS + '/' + d) if not p.endswith(('.cc', '.h', '.gyp', '.mn'))})
    return r
NSS_LIMITS = {'Pkcs11PbeTest.Pbes2AesGcmCryptoMechanismParams': 'the same everywhere: PK11_ParamFromAlgid() of this version does not know the parameters of GCM that the test wants from it'}
def nss(parts=(), debug=False, machines=2, workers=8, mem=6144, timeout=600, quiet=False):
    """What gtests.sh, ssl_gtests.sh, cipher.sh, mpi.sh and ectest.sh below security/nss/tests call: those need bash. Large programs are done in parts, side by side"""
    jobs = []
    for before, those in (ssl_certs, gtests), (tuple, ciphers), (certs, utilities), (certs, connections):
        those = [j for j in those() if not parts or any(p in j.test.path for p in parts)]; done = {j.test.path for j in jobs}
        if any('ssl_gtest' in j.test.path for j in those) if before is ssl_certs else those: jobs += [j for j in before() if j.test.path not in done]
        jobs += those
    if not jobs: sys.exit('mozilla_tests: no such tests')
    for j in jobs: j.debug = debug
    jobs.sort(key=lambda j: (not j.first, not j.heavy)); said = run('nss', jobs, nss_files, None, machines, workers, mem, timeout, 8, quiet, NSS, '.', 20, '/tmp/m'); tests = 0
    for j in jobs:
        if j.rc is None: j.verdict = 'no answer'; continue
        text = j.out + j.err; j.verdict = 'failed' if j.late or (j.test.want is not None and (j.rc == 0 if j.test.want == 'any' else j.rc != j.test.want)) or not re.search(getattr(j.test, 'has', ''), text) or re.search(getattr(j.test, 'never', '(?!)'), text) else 'passed'
        if hasattr(j.test, 'gtest'):
            m = re.search(r'Running (\d+) tests? from', text); tests += int(m[1]) if m else 0; bad = set(re.findall(r'\[  FAILED  \] ([\w/]+\.[\w/]+)', text)); known = {b for b in bad if any(re.match(k, b) for k in NSS_LIMITS)}
            if bad and bad == known and j.rc == 1: j.verdict = 'known limit'
            j.test.bad = sorted(bad - known) or re.findall(r'\[ RUN      \] (.*)', text)[-1:]
    if not quiet: print('%d tests in the programs of gtest' % tests)
    return collections.Counter(j.verdict for j in jobs), [j for j in jobs if j.verdict not in ('passed', 'known limit')], said, jobs

def called(j): return [there(j.test.path).replace('\\', '/'), *j.test.jitflags]
def suite(kind, parts=(), flags='none', slow=False, every=1, js=None, quiet=False, again=False, alone=True, **kw):
    """-> (Counter of passed, failed, skipped, no answer; the jobs that did not pass; what went wrong with the machines)"""
    js = js or mozilla.HOME + '/test/bin/js'; skipped = 0; take = lambda l: l[::every]
    if kind == 'jit': jobs = take(jit_jobs(parts, flags, slow)); files = jit_files; judge = jit_judge
    else: folder = {'js': 'non262', 'test262': 'test262'}[kind]; jobs, skipped = js_jobs(folder, parts, flags, slow, js, take); files = js_files(folder); judge = js_judge
    if again: last = json.load(open(mozilla.HOME + '/tests-%s.json' % kind)); jobs = [j for j in jobs if called(j) in last]
    if not jobs: sys.exit('mozilla_tests: no such tests')
    if not quiet: print('%d tests' % len(jobs), flush=True)
    said = run(kind, jobs, files, js, quiet=quiet, **kw); verdict = lambda j: 'no answer' if j.rc is None else judge(j)
    for j in jobs: j.verdict = verdict(j)
    bad = [j for j in jobs if j.verdict in ('failed', 'no answer')]
    if bad and alone and len(bad) < 300: # some want more memory than there is when others run beside them
        if not quiet: print('%d did not pass: once more, one after the other, with 12 GB' % len(bad), flush=True)
        said += run(kind, bad, files, js, 1, 1, 12288, kw.get('timeout', 150), quiet=quiet)
        for j in bad: j.verdict = verdict(j); j.verdict = 'passed alone' if j.verdict == 'passed' else j.verdict
    count = collections.Counter(j.verdict for j in jobs); count['skipped'] += skipped; bad = [j for j in bad if j.verdict in ('failed', 'no answer')]
    return count, bad, said, jobs

def main(a):
    if not a or a[0] not in ('jit', 'js', 'test262', 'nspr', 'nss'): sys.exit(__doc__)
    kind = a.pop(0); parts = []; kw = {}; begin = time.time()
    while a:
        x = a.pop(0)
        if x in ('--slow', '--again', '--debug'): kw[x[2:]] = True
        elif x in ('--every', '--machines', '--workers', '--mem', '--timeout'): kw[x[2:]] = int(a.pop(0))
        elif x == '--jitflags': kw['flags'] = a.pop(0)
        elif x == '--js': kw['js'] = a.pop(0)
        elif x[:2] == '--': sys.exit(__doc__)
        else: parts.append(x)
    count, bad, said, jobs = {'nspr': nspr, 'nss': nss}[kind](parts, **kw) if kind[0] == 'n' else suite(kind, parts, **kw); report = mozilla.HOME + '/tests-%s.txt' % kind; json.dump([called(j) for j in bad], open(report[:-3] + 'json', 'w'), indent=0)
    with open(report, 'w', encoding='utf-8') as f:
        for j in bad: f.write('=== %s%s\n%s, code %s%s\n%s\n--- out\n%s\n--- err\n%s\n' % (j.test.path, ' ' + ' '.join(j.test.jitflags) if j.test.jitflags else '', j.verdict, j.rc, ', too late' if j.rc is not None and j.late else '', ' '.join(j.cmd), *((j.out[-2000:], j.err[-3000:]) if j.rc is not None else ('', ''))))
    for j in bad[:60]:
        if getattr(j.test, 'bad', None): print('  %s: code %s%s, %s' % (j.test.path, j.rc, ' too late' if j.late else '', ', '.join(j.test.bad[:12]))); continue
        lines = [l for l in (j.err or j.out).splitlines() if l.strip() and 'Successfully compiled asm.js' not in l] if j.rc is not None else []
        print('  %-9s %s %s: code %s%s  %s' % (j.verdict, there(j.test.path).replace(THERE + '/js/src/', '').replace('\\', '/'), ' '.join(j.test.jitflags), j.rc, ' too late' if j.rc is not None and j.late else '', (lines or [''])[0][:170]))
    if len(bad) > 60: print('  and %d more' % (len(bad) - 60))
    for s in said: print(s)
    slowest = sorted((j for j in jobs if j.rc is not None), key=lambda j: -j.ms)[:5]; print('slowest:', ', '.join('%s %.1f s' % (os.path.basename(j.test.path), j.ms / 1000) for j in slowest))
    print('%s: %s in %d s; the failures are in %s' % (kind, ', '.join('%d %s' % (n, k) for k, n in count.items() if n), time.time() - begin, report)); return bool(bad or said)

if __name__ == '__main__': sys.stdout.reconfigure(encoding='utf-8', errors='replace'); sys.exit(main(sys.argv[1:]))
