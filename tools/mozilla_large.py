"""The large library of Firefox ("xul"): what it is made of, which of its files compile for the system, and the program made of it.
Mozilla's own reader for moz.build is used (python/mozbuild in the sources); only configure's answers are ours.

  python tools/mozilla_large.py describe            read all descriptions, write down what belongs to the library
  python tools/mozilla_large.py generate            make the sources and headers that scripts make
  python tools/mozilla_large.py check [WORDS]       let the compiler read every file (or those whose path has one of the words), without making anything
       --workers N   how many at once (default: three quarters of the processors)
       --again       only what was not right the last time
       --every N     only every Nth file, for a quick look
  python tools/mozilla_large.py rust                let the compiler check the packages in Rust; what it says is in firefox/large/rust.txt
  python tools/mozilla_large.py build               compile what has changed and link the program, firefox/large/dist/bin/firefox. The first time takes long
       --no-rust     the packages in Rust stay as they are
       --only-link   everything stays as it is and is only linked again, with the library of the system as it is now
  python tools/mozilla_large.py pack                put its pages, scripts, settings and texts beside it, firefox/large/dist/firefox; and all of it as a package to install, firefox/large/dist/Vulpes.xvapp
The report of check is in firefox/large/check.txt (for people) and check.json."""
import collections, concurrent.futures, glob, io, json, os, pickle, re, shutil, subprocess, sys, time, types
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.dirname(os.path.dirname(os.path.abspath(__file__)))]
import build, mozilla as M, packages, truefont, typefaces, xevcc
SRC, OBJ = M.SRC, M.HOME + '/large'
PORT = 'ports/vulpes'
NSS, NSPR = M.HOME + '/nss', M.HOME + '/nspr' # both are built already, and count as libraries of the system here

# --- the answers of configure ---------------------------------------------------------------------------------------------------------------------------------
NAME = re.search(r'(?m)^name=(.*)$', open(PORT + '/app.conf', encoding='utf-8').read())[1].strip(); BRANDING = 'browser/branding/' + NAME.lower() # Mozilla does not allow a changed Firefox to be called Firefox. This is the only place that has to change for another name; the pictures are beside it
version = M.VERSION['release']; NASM = ['-f', 'elf64', '-DPIC']
ANSWERS = {**M.CONFIG, **dict(JS_STANDALONE=None, MOZ_BUILD_APP='browser', MOZ_APP_NAME='firefox', MOZ_APP_BASENAME=NAME, MOZ_APP_DISPLAYNAME=NAME, MOZ_APP_VENDOR='Xevyron', MOZ_APP_REMOTINGNAME=NAME.lower(), MOZ_HAS_REMOTE=True, MOZ_APP_VERSION_DISPLAY=version, GRE_MILESTONE=version, MOZ_APP_UA_NAME='Firefox', MOZ_APP_ID='{ec8030f7-c20a-464f-9b0e-13a3a9e97384}',
    MOZ_WIDGET_TOOLKIT='xevyron', MOZ_BRANDING_DIRECTORY=BRANDING, MOZ_SYSTEM_NSS=True, MOZ_SYSTEM_NSPR=True, NSS_CFLAGS=['-I%s/dist/public/nss' % NSS], NSPR_CFLAGS=['-I%s/dist/include/nspr' % NSPR], NSS_LIBS=[], NSPR_LIBS=[], NSPR_INCLUDE_DIR=NSPR + '/dist/include/nspr', NSPR_LIB_DIR=NSPR,
    MOZ_TREE_FREETYPE=True, MOZ_ENABLE_CAIRO_FT=True, CAIRO_FT_CFLAGS=[], MOZ_TREE_PIXMAN=True, MOZ_PLACES=True, MOZ_VPX=True, MOZ_FFMPEG=True, MOZ_SAMPLE_TYPE_FLOAT32=True, MOZ_USE_PTHREADS=True, MOZ_DEVTOOLS='all', MOZ_PREF_EXTENSIONS=True, MOZ_SELECTABLE_PROFILES=True, MOZ_DEDICATED_PROFILES=True, MOZ_BLOCK_PROFILE_DOWNGRADE=True, MOZ_UNIVERSALCHARDET=True, MOZ_PDF_PRINTING=True, NS_PRINTING=True, MOZ_VORBIS=True, SKIA_INCLUDES=['/gfx/skia', '/gfx/skia/skia'], HTML_ACCEL_FLAGS=['-mavx', '-mbmi'], BROWSER_CHROME_URL='chrome://browser/content/browser.xhtml', MOZ_SERVICES_SYNC=True, MOZ_WEBRTC=True, MOZ_SCTP=True, MOZ_SRTP=True, MOZ_WEBRTC_SIGNALING=True, MOZ_PEERCONNECTION=True, MOZ_WEBRTC_ASSERT_ALWAYS=True, MOZ_OPTIMIZE='1', MOZ_OPTIMIZE_FLAGS=[], MOZ_JS_OPTIMIZE_FLAGS=[],
    INTEL_ARCHITECTURE=True, HAVE_64BIT_BUILD=True, RELEASE_OR_BETA=True, MOZ_ESR=True, CROSS_COMPILE=True, ENABLE_UNIFIED_BUILD=True, SSE_FLAGS=['-msse', '-mfpmath=sse'], SSE2_FLAGS=['-msse2', '-mfpmath=sse'], SSSE3_FLAGS=['-mssse3'], SSE4_2_FLAGS=['-msse4.2'], MMX_FLAGS=['-mmmx'], AVX2_FLAGS=['-mavx2'], FMA_FLAGS=['-mfma'],
    TARGET_XPCOM_ABI='x86_64-gcc3', TARGET_KERNEL='Xevyron', HOST_CPU_ARCH='x86_64', DLL_PREFIX='lib', DLL_SUFFIX='.so', LIB_PREFIX='lib', LIB_SUFFIX='a', OMNIJAR_NAME='omni.ja', ACCEPTED_MAR_CHANNEL_IDS='', MOZ_UPDATE_CHANNEL='esr', MOZ_CHILD_PROCESS_NAME='plugin-container', MOZ_UI_LOCALE='en-US', L10NBASEDIR='',
    target='x86_64-unknown-xevyron', RUSTC_VERSION='nightly', MOZ_CONFIGURE_OPTIONS='', CC='clang', CXX='clang++', CC_BASE_FLAGS=[], CXX_BASE_FLAGS=[], CARGO='cargo', RUSTC='rustc', CBINDGEN='cbindgen', RUST_TARGET='x86_64-unknown-xevyron', PYTHON3=sys.executable.replace('\\', '/'), WEBIDL_ROOT=OBJ + '/dom/bindings', IPDL_ROOT=OBJ + '/ipc/ipdl', XPCOM_ROOT=OBJ + '/xpcom/components', OS_CPPFLAGS=[],
    MOZ_ICU_VERSION=re.search(r'U_ICU_VERSION_MAJOR_NUM (\d+)', open(SRC + '/intl/icu/source/common/unicode/uvernum.h', encoding='utf-8').read())[1], MOZ_DEBUG_DEFINES=['NDEBUG', 'TRIMMED'], WARNINGS_AS_ERRORS='', PREPROCESS_OPTION='-E -o ', BIN_SUFFIX='', BINDGEN_SYSTEM_FLAGS=['--target=x86_64-unknown-none-elf'] + [w.replace('\\', '/') for w in xevcc.FLAGS[2:] + xevcc.CXX_ONLY + M.CXX] + ['-x', 'c++', '-DTRACING=1', '-DIMPL_LIBXUL', '-DMOZILLA_INTERNAL_API', '-DRUST_BINDGEN'], VISIBILITY_FLAGS=[], MOZ_BUILD_NSPR=None, NASM='nasm', NASM_ASFLAGS=NASM, VPX_USE_NASM=True, FFVPX_USE_NASM=True, LIBJPEG_TURBO_USE_NASM=True, MOZ_DAV1D_ASM=True, FFVPX_ASFLAGS=['-f', 'elf64', '-D__x86_64__', '-DPIC', '-DELF', '-Pconfig_unix64.asm'], VPX_ASFLAGS=NASM, LIBJPEG_TURBO_SIMD_FLAGS=NASM + ['-DPIC', '-DELF', '-D__x86_64__'], ICONV_LIBS=[], MOZ_EME_MODULES=[], MOZ_GLEAN_EXTRA_METRICS_FILES=[], MOZ_GLEAN_EXTRA_PINGS_FILES=[], MOZ_GLEAN_EXTRA_TAGS_FILES=[], MOZ_TELEMETRY_EXTRA_HISTOGRAM_FILES=[], MOZ_TELEMETRY_EXTRA_SCALAR_FILES=[], MOZ_TELEMETRY_EXTRA_EVENT_FILES=[])}
DEFINES = {k: v for k, v in M.DEFINES.items() if k not in ('JS_STANDALONE', 'JS_WITHOUT_NSPR', 'MOZ_BUILD_APP')}
DEFINES.update({k: 1 for k in 'MOZ_HAS_REMOTE MOZ_FFMPEG MOZ_TREE_FREETYPE MOZ_TREE_PIXMAN MOZ_HAVE_FREETYPE2 HAVE_FT_LOAD_SFNT_TABLE HAVE_FT_GLYPHSLOT_EMBOLDEN MOZ_SAMPLE_TYPE_FLOAT32 MOZ_PDF_PRINTING NS_PRINTING MOZ_PLACES MOZ_LOGGING FORCE_PR_LOG HAVE_STATVFS HAVE_MEMFD_CREATE MOZ_SELECTABLE_PROFILES MOZ_DEDICATED_PROFILES MOZ_BLOCK_PROFILE_DOWNGRADE MOZ_WIDGET_XEVYRON SK_BUILD_FOR_UNIX EGL_NO_PLATFORM_SPECIFIC_TYPES MOZ_WEBRTC MOZ_PEERCONNECTION MOZ_WEBRTC_ASSERT_ALWAYS MOZ_RAW'.split()})
DEFINES.update(MOZ_BUILD_APP='browser', MOZ_DLL_PREFIX='"lib"', MOZ_DLL_SUFFIX='".so"', BROWSER_CHROME_URL='chrome://browser/content/browser.xhtml', BROWSER_CHROME_URL_QUOTED='"chrome://browser/content/browser.xhtml"', TARGET_XPCOM_ABI='"x86_64-gcc3"', MOZ_APP_UA_VERSION='"%s"' % version, MOZ_USER_DIR='".xevyron"', MOZ_DISTRIBUTION_ID='"org.xevyron"', FMT_API='', FMT_ENFORCE_COMPILE_STRING=1, FMT_USE_EXCEPTIONS=0, FMT_USE_LOCALE=0, FMT_USE_WRITE_CONSOLE=0)

def substs(): return {k: '1' if v is True else v for k, v in ANSWERS.items() if v is not None and v is not False}
def paths():
    """What Mozilla's own build puts in Python's path (python/sites/*.txt)."""
    out, seen = [], set()
    def site(file):
        if file in seen: return
        seen.add(file)
        for l in open(SRC + '/' + file).read().splitlines():
            k, _, v = l.partition(':')
            if k in ('requirements', 'packages.txt'): site(v)
            elif k in ('pth', 'vendored'): out.extend([v, v + '/src'])
    site('python/sites/mach.txt'); site('python/sites/build.txt')
    return [p for p in dict.fromkeys(M.norm(SRC + '/' + p) for p in out + ['python/mozshellutil', 'xpcom/ds/tools', 'xpcom/idl-parser', 'ipc/ipdl', 'dom/bindings', 'dom/bindings/parser', 'dom/bindings/mozwebidlcodegen', 'config', 'build']) if os.path.isdir(p)]

# --- describe -------------------------------------------------------------------------------------------------------------------------------------------------
def describe():
    """-> what is left of the descriptions: plain lists, kept in described.pkl, so that the other steps need not read 3000 files again"""
    branding(); sys.path[:0] = paths(); os.makedirs(OBJ + '/js/src', exist_ok=True)
    for at in '', '/js/src': M.write(OBJ + at + '/config.status', 'topsrcdir = %r\ntopobjdir = %r\nmozconfig = None\ndefines = %r\nsubsts = %r\n__all__ = ["topobjdir", "topsrcdir", "defines", "substs", "mozconfig"]\n' % (SRC, OBJ, DEFINES, substs()))
    import mozbuild.testing as lists # of tests, most of which are not unpacked
    lists.read_manifestparser_manifest = lists.read_reftest_manifest = lambda *_: None
    from mozbuild.backend.configenvironment import ConfigEnvironment
    from mozbuild.backend.common import CommonBackend
    from mozbuild.frontend import data as D
    from mozbuild.frontend.emitter import TreeMetadataEmitter
    from mozbuild.frontend.reader import BuildReader
    env = ConfigEnvironment.from_config_status(OBJ + '/config.status'); got = dict(files=[], flags={}, own={}, made=[], exports=[], pp=[], idl={}, ipdl=None, rust=[], members=[], libraries={}, kinds=collections.Counter())
    class Backend(CommonBackend):
        def _init(self): super()._init(); self.libs = []
        def consume_object(self, o):
            got['kinds'][type(o).__name__] += 1
            if isinstance(o, D.ComputedFlags): got['flags'].setdefault(o.objdir, {}).update({k: list(map(str, v)) for k, v in o.get_flags()})
            elif isinstance(o, D.VariablePassthru): got['flags'].setdefault(o.objdir, {}).update({k: v for k, v in o.variables.items() if k == 'AS'})
            elif isinstance(o, D.PerSourceFlag): got['own'].setdefault((o.objdir, str(o.file_name)), []).extend(o.flags)
            elif isinstance(o, D.GeneratedFile): got['made'].append(dict(at=o.objdir, src=o.srcdir, script=o.script, method=o.method, outputs=list(map(str, o.outputs)), inputs=[i.full_path if hasattr(i, 'full_path') else str(i) for i in o.inputs], flags=[str(f) for f in o.flags], localized=bool(o.localized)))
            elif isinstance(o, D.Exports): got['exports'] += [(p, f.full_path, f.target_basename) for p, fs in o.files.walk() for f in fs]
            elif isinstance(o, D.FinalTargetPreprocessedFiles): got['pp'] += [(M.norm('%s/%s/%s' % (OBJ, o.install_target, p)), f.full_path, dict(getattr(getattr(o, 'defines', None), 'defines', {}))) for p, fs in o.files.walk() for f in fs]
            elif isinstance(o, (D.HostSources, D.WasmSources)): pass
            elif isinstance(o, D.UnifiedSources):
                names = [(o.objdir + '/' + u, list(map(str, ss))) for u, ss in o.unified_source_mapping] if o.have_unified_mapping else [(str(f), [str(f)]) for f in o.files]
                got['files'] += [(o.objdir, o.relsrcdir, o.canonical_suffix, u, ss) for u, ss in names]
            elif isinstance(o, D.Sources): got['files'] += [(o.objdir, o.relsrcdir, o.canonical_suffix, str(f), [str(f)]) for f in o.files]
            elif isinstance(o, D.RustLibrary): got['rust'].append((o.relsrcdir, o.basename, list(o.features or [])))
            if isinstance(o, D.Library): self.libs.append(o)
            return super().consume_object(o) or True
        def _handle_idl_manager(self, m): got['idl'] = {n: sorted(map(str, x.idl_files)) for n, x in m.modules.items()}
        def _handle_ipdl_sources(self, at, every, made, plain): got['ipdl'] = (at, list(map(str, made)), list(map(str, plain)))
        def _handle_ipdl_unified(self, *_): pass
        def _handle_webidl_build(self, at, unified, webidls, *_):
            got['webidl'] = (at, sorted(map(str, webidls.all_preprocessed_sources()))); got['files'] += [(at, 'dom/bindings', '.cpp', at + '/' + u, [at + '/' + s for s in ss]) for u, ss in unified] + [(at, 'dom/bindings', '.cpp', at + '/' + f, [at + '/' + f]) for f in _[1] if f.endswith('.cpp')]
        def consume_finished(self):
            super().consume_finished()
            for l in self.libs: got['libraries'][l.relobjdir + ':' + l.basename] = [x.relobjdir + ':' + x.basename for x in l.linked_libraries]
            seen, look = set(), [l for l in self.libs if l.basename in ('xul', 'xul_s', 'xul-real')]
            while look:
                l = look.pop()
                if id(l) in seen: continue
                seen.add(id(l)); got['members'].append(l.objdir); look += [x for x in l.linked_libraries if isinstance(x, D.Library)] # also what is a library of its own elsewhere: this system loads none
    class Emitter(TreeMetadataEmitter):
        def _process_test_manifests(self, context): return ()
        def emit_from_context(self, context):
            if 'TEST_HARNESS_FILES' in context: dict.__delitem__(context, 'TEST_HARNESS_FILES')
            return super().emit_from_context(context)
    class Reader(BuildReader):
        """The lists of WebRTC were made by a program and know only certain systems; the one that is most like this one is OpenBSD"""
        def read_mozbuild(self, path, config, *a, **k):
            at = M.norm(str(path))
            config = like if any(x in at for x in ('/third_party/libwebrtc/', '/dom/media/webrtc/', '/dom/media/systemservices/')) and '/transport/third_party/' not in at else env
            return super().read_mozbuild(path, config, *a, **k)
    like = ConfigEnvironment.from_config_status(OBJ + '/config.status'); like.substs = type(like.substs)({**like.substs, 'OS_TARGET': 'OpenBSD'})
    from mozbuild.backend.fastermake import FasterMakeBackend
    class Files(FasterMakeBackend):
        """What lies beside the program: pages, scripts, settings, texts"""
        def _write(self):
            for at, lines in self._manifest_entries.items():
                base = max((b for b in self._install_manifests if at.startswith(b + '/')), key=len); self._install_manifests[base].add_content(''.join(l + '\n' for l in sorted(lines)), at[len(base) + 1:])
            shutil.rmtree(OBJ + '/faster', ignore_errors=True); os.makedirs(OBJ + '/faster/.deps')
            for base, m in self._install_manifests.items(): m.write(OBJ + '/faster/install_' + base.replace('/', '_')); got['install'][str(base)] = len(m)
        def consume_finished(self): self._write()
    b = Backend(env); t = time.time(); every = list(Emitter(env).emit(Reader(env).read_topsrcdir())); b.consume(every); got['install'] = {}; Files(env).consume(every)
    pickle.dump(got, open(OBJ + '/described.pkl', 'wb')); inside = set(got['members']); mine = [f for f in got['files'] if f[0] in inside]
    print('described in %.0f s: %d folders with files, %d files to compile from %d sources; %d of them from %d sources belong to the library' % (time.time() - t, len({f[0] for f in got['files']}), len(got['files']), sum(len(f[4]) for f in got['files']), len(mine), sum(len(f[4]) for f in mine)))
    print('to be made by scripts: %d, XPIDL %d, IPDL %d, headers to hand out %d, Rust libraries %s' % (len(got['made']), sum(map(len, got['idl'].values())), sum(map(len, got['ipdl'][1:])) if got['ipdl'] else 0, len(got['exports']), got['rust']))
    print('to lie beside the program: %s' % ', '.join('%s %d' % x for x in sorted(got['install'].items())))
    return got

def described(): sys.path[:0] = paths(); return pickle.load(open(OBJ + '/described.pkl', 'rb'))

# --- generate -------------------------------------------------------------------------------------------------------------------------------------------------
RUN = r"""import json, os, sys, types, importlib.util
if __name__ == '__main__' or True:
    job = json.load(open(os.environ['XEV_JOB'], encoding='utf-8')); every = json.load(open(job['every'], encoding='utf-8')); sys.path[:0] = every['path']
    b = types.ModuleType('buildconfig'); b.substs, b.defines, b.topsrcdir, b.topobjdir = every['substs'], every['defines'], every['src'], every['obj']; b.get_dependencies = lambda: []; b.config = b; sys.modules['buildconfig'] = b
def load(p):
    sys.path.append(os.path.dirname(p)); s = importlib.util.spec_from_file_location('script', p); m = importlib.util.module_from_spec(s); s.loader.exec_module(m); return m
if __name__ == '__main__':
    k = job['kind']
    if k == 'made':
        from mozbuild.util import FileAvoidWrite
        with FileAvoidWrite(job['out'], readmode='rb') as o:
            try: r = getattr(load(job['script']), job['method'])(o, *job['args'], **job['named'])
            except BaseException: o.avoid_writing_to_file(); raise
            if isinstance(r, int) and r: o.avoid_writing_to_file(); sys.exit('the script says %r' % r)
    elif k == 'main': sys.argv = [job['script']] + job['args']; import runpy; sys.path.insert(0, os.path.dirname(job['script'])); runpy.run_path(job['script'], run_name='__main__')
    elif k == 'webidl':
        from mozwebidlcodegen import create_build_system_manager
        create_build_system_manager(every['src'], every['obj'], every['obj'] + '/dist').generate_build_files()
"""
def run(kind, name, quiet=True, **k):
    """-> what went wrong, or ''. The settings are the same for all and lie in one file."""
    j = '%s/jobs/%s.json' % (OBJ, re.sub(r'[^\w.]', '_', name)); at = k.pop('at', OBJ); os.makedirs(at, exist_ok=True); M.write(j, json.dumps(dict(kind=kind, every=OBJ + '/jobs/every.json', **k)))
    stamp = open(SRC + '/sourcestamp.txt').read().split()[0]
    r = subprocess.run([sys.executable, OBJ + '/jobs/run.py'], cwd=at, capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'XEV_JOB': j, 'PYTHONUTF8': '1', 'PYTHONDONTWRITEBYTECODE': '1', 'MOZ_BUILD_DATE': stamp if re.fullmatch(r'\d{14}', stamp) else '20260101000000'})
    return (r.stdout + r.stderr)[-3000 if quiet else 0:] or 'exit %d' % r.returncode if r.returncode or not quiet else ''

def preprocess(source, out, defines=(), substitute=False):
    from mozbuild.preprocessor import Preprocessor
    import io
    o = io.StringIO(); pp = Preprocessor(defines={**DEFINES, **dict(defines)}); pp.out = o; pp.do_filter('substitution') if substitute or source.endswith('.in') else None; pp.do_include(source); M.write(out, o.getvalue())

def workspace():
    """The packages in Rust as Mozilla published them: tools/mozilla.py makes a small workspace of its own for the engine, this library needs all of it."""
    for n in 'Cargo.toml', 'Cargo.lock':
        if os.path.exists('%s/%s.published' % (SRC, n)): M.write('%s/%s' % (SRC, n), open('%s/%s.published' % (SRC, n), 'rb').read())
    M.crates(OBJ + '/rust'); text = open(SRC + '/.cargo/config.toml.in', encoding='utf-8').read(); text = re.sub(r'(?m)^#(?!\s).*\n', '', text); text = text[:text.rindex('[source."@REPLACE_NAME@"]')]; text = text.replace('"third_party/rust"', '"%s/third_party/rust"' % SRC)
    M.write(OBJ + '/cargo.toml', text); M.write(OBJ + '/.cargo/config.toml', text) # the second one is found by a cargo that is started in a folder below
    r = subprocess.run(['cargo', 'metadata', '--all-features', '--format-version', '1', '--offline', '--config', OBJ + '/cargo.toml', '--manifest-path', SRC + '/Cargo.toml'], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'RUSTC_BOOTSTRAP': '1'}) # brings Cargo.lock up to date: a package less is needed here, and the scripts do not allow a change
    if r.returncode: sys.exit(r.stderr[-3000:])

def generate():
    got = described(); wrong = {}; t0 = time.time(); workspace()
    M.write(OBJ + '/jobs/run.py', RUN); clang = build.tool('clang').replace('\\', '/'); M.write(OBJ + '/jobs/every.json', json.dumps(dict(path=paths(), substs={**substs(), 'CXX': '"%s" -target x86_64-unknown-none-elf' % clang}, defines={**{k: str(v) for k, v in DEFINES.items()}, 'ALLDEFINES': {k: str(v) for k, v in DEFINES.items()}}, src=SRC, obj=OBJ)))
    def configured(template):
        return re.sub(r'(?m)^(\s*#\s*)undef\s+(\w+)', lambda m: '\n'.join(sorted('#define %s %s' % x for x in DEFINES.items())) if m[2] == 'ALLDEFINES' else '%sdefine %s %s' % (m[1], m[2], DEFINES[m[2]]) if m[2] in DEFINES else '/* %sundef %s */' % (m[1], m[2]), open(SRC + '/' + template, encoding='utf-8').read())
    for n in 'mozilla-config.h', 'js/src/js-config.h', 'js/src/js-confdefs.h': M.write('%s/%s' % (OBJ, n), configured(n + '.in'))
    def stage(name, jobs):
        """All jobs of a stage at once. A job is (what it is called, what to do)"""
        t = time.time()
        with concurrent.futures.ThreadPoolExecutor(max(2, os.cpu_count() * 3 // 4)) as ex: rs = list(ex.map(lambda j: j[1](), jobs))
        bad = {j[0]: r for j, r in zip(jobs, rs) if r}; wrong.update(bad); print('%-28s %4d, %d went wrong, %.0f s' % (name, len(jobs), len(bad), time.time() - t), flush=True)
    inc = OBJ + '/dist/include'; xpt = OBJ + '/config/makefiles/xpidl'; dirs = sorted({os.path.dirname(i) for ii in got['idl'].values() for i in ii})
    for d in inc, xpt + '/.deps', OBJ + '/dist/xpcrs/rt', OBJ + '/dist/xpcrs/bt', OBJ + '/xpcom/reflect/xptinfo', OBJ + '/dom/bindings': os.makedirs(d, exist_ok=True)
    stage('XPIDL', [('xpidl ' + n, lambda n=n, ii=ii: run('main', 'xpidl-' + n, script=SRC + '/python/mozbuild/mozbuild/action/xpidl-process.py', at=xpt, args=['--depsdir', '.deps', '--bindings-conf', SRC + '/dom/bindings/Bindings.conf'] + ['-I' + d for d in dirs] + [inc, OBJ + '/dist/xpcrs', '.', n] + ii)) for n, ii in got['idl'].items()])
    stage('what XPIDL knows', [('xptdata', lambda: run('main', 'xptdata', script=SRC + '/xpcom/reflect/xptinfo/xptcodegen.py', at=xpt, args=[OBJ + '/xpcom/reflect/xptinfo/xptdata.cpp', inc + '/xptdata.h'] + ['%s/%s.xpt' % (xpt, n) for n in sorted(got['idl'])]))])
    M.write(OBJ + '/toolkit/library/build/libxul_so.list', '') # Mozilla's build writes down here what the library is made of, so that its number changes with it; ours is the day of the sources
    for n in '', '.gtest': M.write(OBJ + '/toolkit/library/build/dependentlibs.list' + n, '') # what the program has to load before the library: nothing
    at, made, plain = got['ipdl']
    for p in made: preprocess(p, at + '/' + os.path.basename(p))
    M.write(at + '/ipdlsrcs.txt', '\n'.join([os.path.basename(p) for p in made] + plain) + '\n'); wat, wpp = got['webidl']
    for p in wpp: preprocess(p, wat + '/' + os.path.basename(p))
    left = [m for m in got['made'] if m['method']]; have = shutil.which('cbindgen'); blocked = [] if have else [m for m in left if m['script'].endswith('RunCbindgen.py')]; left = [m for m in left if m not in blocked and not m['outputs'][0].endswith(('mozilla-config.h', 'js-config.h', 'js-confdefs.h', 'dependentlibs.list'))]; # these are written above
    full = lambda m: [M.norm(m['at'] + '/' + o) if not o.startswith('/') else M.norm(OBJ + o) for o in m['outputs']]
    def one(m):
        outs = full(m)
        for o in outs: os.makedirs(os.path.dirname(o), exist_ok=True)
        return run('made', '-'.join(outs)[len(OBJ):][:120], script=m['script'], method=m['method'], out=outs[0], args=m['inputs'] + m['flags'], named=dict(locale='en-US') if m['localized'] else {}, at=OBJ if m['script'].endswith('/file_generate_wrapper.py') else m['at'])
    late = {o for m in blocked for o in full(m)}; n = 0
    while left: # those whose inputs are there; then those that needed them
        open_ = {o for m in left for o in full(m)}; now = [m for m in left if not any(M.norm(i) in open_ for i in m['inputs']) ]
        if not now: wrong.update({'waits: ' + full(m)[0]: 'for ' + ' '.join(m['inputs']) for m in left}); break
        n += 1; stage('scripts, round %d' % n, [(full(m)[0][len(OBJ) + 1:], lambda m=m: one(m)) for m in now]); left = [m for m in left if m not in now]
    stage('WebIDL and IPDL', [('webidl', lambda: run('webidl', 'webidl', at=wat)), ('ipdl', lambda: run('main', 'ipdl', script=SRC + '/ipc/ipdl/ipdl.py', at=at, args=['--sync-msg-list=%s/ipc/ipdl/sync-messages.ini' % SRC, '--msg-metadata=%s/ipc/ipdl/message-metadata.ini' % SRC, '--outheaders-dir=_ipdlheaders', '--outcpp-dir=.'] + ['-I' + d for d in [at] + sorted({os.path.dirname(p) for p in plain})] + ['--file-list', at + '/ipdlsrcs.txt']))])
    gone = []
    for to, p, name in got['exports']:
        if os.path.exists(p): M.write(M.norm('%s/%s/%s' % (inc, to, name)), open(p, 'rb').read())
        else: gone.append(p)
    letters()
    M.write(OBJ + '/generate.txt', '\n'.join('=== %s\n%s' % x for x in sorted(wrong.items())) + '\n=== headers that are missing\n' + '\n'.join(sorted(gone)) + '\n'); json.dump(sorted(late), open(OBJ + '/cbindgen.json', 'w'))
    print('made in %.0f s. Headers to hand out that are missing: %d%s' % (time.time() - t0, len(gone), '' if have else '; %d jobs need cbindgen (cargo install cbindgen), which is not here' % len(blocked)))
    for n, r in sorted(wrong.items())[:40]: print('  %s: %s' % (n, [l for l in r.splitlines() if l.strip()][-1][:200]))

# --- check ----------------------------------------------------------------------------------------------------------------------------------------------------
APP = 'browser/app', 'xpcom/glue/standalone' # the program around the library. Of the second folder only the file that gets hold of the library: the others are in it already
CODECS = 'media/ffvpx/libav' # Mozilla's libraries for films and sounds, loaded elsewhere while it runs
def commands(got, make=False):
    """-> [(folder in the sources, file, the compiler's words)] for the files of the program. make: with an object as the result, whose name is the last word"""
    clang = build.tool('clang').replace('\\', '/'); inside = set(got['members']); out = []; c = xevcc.FLAGS + xevcc.C_ONLY; cxx = xevcc.FLAGS + xevcc.CXX_ONLY + M.CXX; common = [f for f in M.FLAGS if not f.startswith('-ferror-limit')] + ['-ferror-limit=20'] + ([] if make else ['-fsyntax-only'])
    def ends(file):
        if not make: return [file]
        o = '%s/o/%s.o' % (OBJ, file.replace(OBJ + '/', 'made/').replace(SRC + '/', '')); return [file, '-MD', o + '.d', '-o', o] if file.endswith('.asm') else ['-c', file, '-MD', '-MF', o + '.d', '-o', o]
    for at, rel, suffix, file, parts in got['files']:
        if at not in inside and not rel.startswith(CODECS) and not (rel in APP and not file.endswith(('/FileUtils.cpp', '/MemUtils.cpp'))): continue
        fl = got['flags'].get(at, {}); own = got['own'].get((at, parts[0]), []) + got['own'].get((at, os.path.relpath(parts[0], SRC + '/' + rel).replace('\\', '/') if parts[0].startswith(SRC) else ''), []) if len(parts) == 1 else []
        conf = ['-include', OBJ + ('/js/src/js-confdefs.h' if rel.startswith('js/src') else '/mozilla-config.h')]
        if file.endswith(('.asm', '.S', '.s')): # -fsyntax-only does not look at these, so they are really assembled
            words = [build.tool('nasm')] + ([] if make else ['-o', os.devnull]) + fl.get('ASFLAGS', []) if fl.get('AS') == 'nasm' else [clang] + c + ['-x', 'assembler-with-cpp', '-w'] + ([] if make else ['-c', '-o', os.devnull]) + fl.get('SFLAGS', [])
            out.append((rel, file, words + own + ends(file))); continue
        words = c + ['-std=gnu17'] + common + conf + fl.get('CFLAGS', []) if suffix == '.c' else cxx + common + conf + fl.get('CXXFLAGS', [])
        out.append((rel, file, [clang] + words + own + ends(file)))
    return out

def check(only=(), workers=0, every=1, again=False):
    """again: only what was not right the last time, or was not there; the rest of the report is taken over"""
    got = described(); todo = [x for x in commands(got) if not only or any(w in x[1] or w in x[0] for w in only)][::every]; old = {r['file']: r for r in json.load(open(OBJ + '/check.json'))} if again else {}
    now = {x[1] for x in todo}; todo = [x for x in todo if not old.get(x[1], {}).get('ok')]; keep = [r for f, r in old.items() if r['ok'] and f in now]; t0 = time.time(); os.makedirs(OBJ + '/args', exist_ok=True); res = []
    def one(x):
        i, (rel, file, words) = x; a = '%s/args/%d' % (OBJ, i); nasm = 'nasm' in os.path.basename(words[0]); open(a, 'w', encoding='utf-8').write('\n'.join('"%s"' % w.replace('\\', '/').replace('"', '\\"') for w in words[1:]))
        r = subprocess.run(words if nasm else [words[0], '@' + a], capture_output=True, text=True, encoding='utf-8', errors='replace'); os.remove(a); return dict(folder=rel, file=file, ok=not r.returncode, text=r.stderr)
    with concurrent.futures.ThreadPoolExecutor(workers or max(2, os.cpu_count() * 3 // 4)) as ex:
        for n, r in enumerate(ex.map(one, enumerate(todo)), 1):
            res.append(r)
            if n % 200 == 0: print('%d of %d, %d right, %.0f s' % (n, len(todo), sum(x['ok'] for x in res), time.time() - t0), flush=True)
    res += keep; json.dump(res, open(OBJ + '/check.json', 'w')); report(res, time.time() - t0)

def report(res, took=0):
    late = {os.path.basename(p) for p in json.load(open(OBJ + '/cbindgen.json'))}; out = []; say = out.append; ok = sum(r['ok'] for r in res); by = {}; missing = collections.defaultdict(set); errors = collections.defaultdict(set); blocked = 0
    for r in res:
        top = '/'.join(r['folder'].split('/')[:2 if r['folder'].startswith(('dom/', 'third_party/', 'toolkit/', 'gfx/', 'media/', 'netwerk/', 'js/', 'intl/', 'security/')) else 1]); b = by.setdefault(top, [0, 0]); b[0] += r['ok']; b[1] += 1
        gone = re.findall(r"error: '([^']+)' file not found", r['text']); [missing[g].add(r['file']) for g in gone]; blocked += any(os.path.basename(g) in late for g in gone)
        for m in set(re.findall(r'(?m)^(.*?): (?:fatal )?error: (.*)$', r['text'])):
            if 'file not found' not in m[1]: errors[re.sub(r':\d+:\d+$', '', m[0]).replace(SRC + '/', '').replace(OBJ + '/', '!') + ': ' + m[1]].add(r['file'])
    say('%d of %d files are right (%.0f %%), %d wait for a header of cbindgen, %d in assembler, %.0f s' % (ok, len(res), 100 * ok / max(1, len(res)), blocked, sum(r['file'].endswith(('.asm', '.S', '.s')) for r in res), took)); say('\nfolder: right of all')
    out += ['  %-34s %4d of %4d' % (k, *v) for k, v in sorted(by.items(), key=lambda x: x[1][0] - x[1][1])]
    say('\nmissing headers, and how many files stop there'); out += ['  %4d  %s%s' % (len(v), k, '  (cbindgen)' if os.path.basename(k) in late else '') for k, v in sorted(missing.items(), key=lambda x: -len(x[1]))]
    say('\nerrors, and in how many files'); out += ['  %4d  %s' % (len(v), k) for k, v in sorted(errors.items(), key=lambda x: -len(x[1]))]
    M.write(OBJ + '/check.txt', '\n'.join(out) + '\n'); print('\n'.join(l[:230] for l in out[:110]))

# --- the Rust part --------------------------------------------------------------------------------------------------------------------------------------------
def rust(jobs=0, make=False):
    """Lets the compiler check every package that toolkit/library/rust is made of. With --keep-going: one that does not compile stops only those that need it. make: makes the library -> its place"""
    got = described(); features = next(f for at, name, f in got['rust'] if name == 'gkrust'); clang = build.tool('clang').replace('\\', '/')
    workspace(); t = time.time()
    flags = ' '.join(M.CXX + ['-DMOZ_HAS_MOZGLUE', '-include', OBJ + '/mozilla-config.h', '-I%s/dist/include' % OBJ] + substs()['NSPR_CFLAGS'] + substs()['NSS_CFLAGS'])
    host = OBJ + '/host/dlltool.exe' # on Windows rustc wants this program for the packages that run while building; LLVM's does the same
    if os.name == 'nt': M.write(host, open(os.path.dirname(os.path.realpath(clang)) + '/llvm-dlltool.exe', 'rb').read())
    env = {**os.environ, 'PATH': os.environ['PATH'] + os.pathsep + os.path.dirname(host), 'CARGO_TARGET_DIR': OBJ + '/rust', 'MOZ_TOPOBJDIR': OBJ, 'PYTHONPATH': os.pathsep.join(paths()), 'PYTHONDONTWRITEBYTECODE': '1', 'PYTHON3': substs()['PYTHON3'], 'LIBCLANG_PATH': os.path.dirname(os.path.realpath(clang)), 'CLANG_PATH': clang, 'CXXFLAGS_x86_64_unknown_xevyron': flags, 'RUSTC_BOOTSTRAP': '1', 'LIBZ_RS_SYS_PREFIX': 'MOZ_Z_', 'BINDGEN_EXTRA_CLANG_ARGS': '--target=x86_64-unknown-none-elf'}
    words = [sys.executable, M.ROOT + '/tools/xevrust.py', 'cargo', 'build' if make else 'check', '--release', '--offline', '--keep-going', '--config', OBJ + '/cargo.toml', '--manifest-path', SRC + '/toolkit/library/rust/Cargo.toml', '--features', ' '.join(features), '--message-format=json-render-diagnostics'] + (['-j', str(jobs)] if jobs else [])
    if make:
        r = subprocess.run([w for w in words if w != '--keep-going' and not w.startswith('--message')], cwd=SRC + '/toolkit/library/rust', stderr=subprocess.PIPE, text=True, encoding='utf-8', errors='replace', env=env); M.write(OBJ + '/rust-build.txt', r.stderr); print('Rust: exit %d, %.0f s' % (r.returncode, time.time() - t), flush=True)
        if r.returncode: sys.exit('\n'.join(l[:300] for l in re.findall(r'(?m)^error.*(?:\n\s+--> .*)?', r.stderr)[:30]))
        return RUST_LIBRARY
    graph = subprocess.run([w for w in words if not w.startswith('--message')] + ['--unit-graph', '-Z', 'unstable-options'], cwd=SRC + '/toolkit/library/rust', capture_output=True, text=True, encoding='utf-8', errors='replace', env=env); every = {u['pkg_id'] for u in json.loads(graph.stdout)['units']} if not graph.returncode else set()
    r = subprocess.run(words, cwd=SRC + '/toolkit/library/rust', capture_output=True, text=True, encoding='utf-8', errors='replace', env=env); M.write(OBJ + '/rust.txt', r.stderr); done = set()
    for l in r.stdout.splitlines():
        if l[:1] == '{' and (m := json.loads(l)).get('reason') == 'compiler-artifact': done.add(m['package_id'])
    bad = re.findall(r'(?m)^error: (?:could not compile|failed to run custom build command for) `([^`]+)`', r.stderr)
    print('Rust: exit %d, %d of %d packages are right, %d wait for others, these are not right: %s, %.0f s' % (r.returncode, len(done), len(every), len(every - done) - len(set(bad)), ', '.join(sorted(set(bad))) or 'none', time.time() - t)); json.dump(sorted(every - done), open(OBJ + '/rust.json', 'w'), indent=0); print('\n'.join(l[:300] for l in re.findall(r'(?m)^error.*(?:\n\s+--> .*)?', r.stderr)[:50]))

# --- the program ----------------------------------------------------------------------------------------------------------------------------------------------
def announced(objects, name, libraries):
    """Codecs as one object, whose names nobody else sees: Mozilla's and those of FFmpeg have the same ones. When the program begins, it tells NSPR what is in it, as if libraries with these names had been loaded."""
    objects = [o for o in objects if not o.endswith(('/libavcodec/log2_tab.c.o', '/libavcodec/reverse.c.o'))] # only repeat a table of libavutil, for a library of its own
    out = OBJ + '/o/' + name; M.write(out + '.txt', '\n'.join('"%s"' % o for o in objects)); words = open(SRC + '/dom/media/platforms/ffmpeg/FFmpegLibWrapper.cpp', encoding='utf-8').read(); has = {l.split()[-1] for l in subprocess.run([build.tool('llvm-nm'), '--defined-only', '-g', '@' + out + '.txt'], capture_output=True, text=True, check=True).stdout.splitlines() if ' T ' in l}
    names = [n for n in dict.fromkeys(['avcodec_version'] + re.findall(r'\bAV_FUNC(?:_OPTION|_OPTION_SILENT)?\(\s*(\w+),', words)) if n in has]
    M.write(out + '.c', '#include <stddef.h>\n#include "prlink.h"\n#define EACH(X) %s\n#define X(n) extern void n(void);\nEACH(X)\n#undef X\n#define X(n) {#n, n},\nstatic const PRStaticLinkTable t[] = {EACH(X) {NULL, NULL}};\n__attribute__((constructor)) static void here(void) { %s }\n' % (' '.join('X(%s)' % n for n in names), ' '.join('PR_LoadStaticLibrary("%s", t);' % l for l in libraries)))
    for r in [build.tool('clang')] + xevcc.FLAGS + xevcc.C_ONLY + M.FLAGS + ['-DNO_NSPR_10_SUPPORT'] + substs()['NSPR_CFLAGS'] + ['-c', out + '.c', '-o', out + '.1.o'], [build.tool('ld.lld'), '-r', '--force-group-allocation', '-o', out + '.2.o', out + '.1.o', '@' + out + '.txt'], [build.tool('llvm-objcopy'), '--keep-global-symbol=nobody_else_sees_it', out + '.2.o', out + '.o']: subprocess.run(r, check=True)
    return out + '.o'

def ffmpeg():
    """The FFmpeg of Cinema (third_party/ffmpeg) for H.264, which Mozilla's own codecs do not have. Firefox knows its version and looks for it under the name it has on Linux."""
    objects = ['%s/obj/ports/third_party_ffmpeg_%s.o' % (build.OUT.replace('\\', '/'), n.replace('/', '_')) for n in open('third_party/config/ffmpeg/sources.txt').read().split() if n.startswith(('libavcodec/', 'libavutil/', 'libswresample/'))]
    if not all(map(os.path.exists, objects)): sys.exit('FFmpeg is missing: run build.py first')
    major = re.search(r'LIBAVCODEC_VERSION_MAJOR +(\d+)', open('third_party/ffmpeg/libavcodec/version_major.h').read())[1]
    return announced(objects, 'ffmpeg', ['libavcodec.so.' + major])

RUST_LIBRARY = OBJ + '/rust/x86_64-unknown-xevyron/release/libgkrust.a'
def rust_as_it_is():
    """The library in Rust from before. It has numbers in it that belong to files made by generate(); with others of today the program calls something else"""
    old = [os.path.join(r, f) for d in ('/dist', '/xpcom', '/toolkit', '/modules', '/build', '/tools') for r, _, fs in os.walk(OBJ + d) for f in fs if f.endswith('.rs') and os.path.getmtime(os.path.join(r, f)) > os.path.getmtime(RUST_LIBRARY)]
    if old: sys.exit('the packages in Rust are older than %s: leave --no-rust and --only-link out' % old[0])
    return RUST_LIBRARY
def make(workers=0, with_rust=True, only_link=False):
    got = described(); todo = list({w[-1]: (f, w[-1], w) for _, f, w in reversed(commands(got, True))}.values())[::-1]; t = time.time(); workers = workers or max(2, os.cpu_count() * 3 // 4)
    # the thread-locals of RLBox are in two libraries of Mozilla; in one program they are there once
    if not with_rust or only_link: rust_as_it_is()
    if only_link: return link([o for _, o, _ in todo], RUST_LIBRARY)
    for d in {os.path.dirname(o) for _, o, _ in todo}: os.makedirs(d, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(1) as ex: # cargo has a share of the processors for itself
        lib = ex.submit(rust, max(2, workers // 3), True) if with_rust else None; M.compile_all(OBJ, todo, workers - workers // 3 if with_rust else workers); lib = lib.result() if lib else RUST_LIBRARY
    print('compiled after %.0f s' % (time.time() - t), flush=True); link([o for _, o, _ in todo], lib)

def branding():
    """Mozilla's folder for programs that are not official, with our name and our pictures instead of its own"""
    from PIL import Image; old = SRC + '/browser/branding/unofficial'; new = SRC + '/' + BRANDING; icon = Image.open(PORT + '/icon.png').convert('RGBA')
    for r, _, names in os.walk(old):
        for n in names:
            at = os.path.relpath(os.path.join(r, n), old).replace('\\', '/'); to = new + '/' + at; os.makedirs(os.path.dirname(to), exist_ok=True)
            if at.startswith(('msix/', 'stubinstaller/')) or n.endswith(('.icns', '.car', '.bmp', '.nsi')) or n in ('dsstore', 'background.png'): continue # for other systems
            if n.endswith(('.png', '.ico')):
                size = Image.open(os.path.join(r, n)).size; k = min(size); p = Image.new('RGBA', size); p.paste(icon.resize((k, k), Image.LANCZOS), ((size[0] - k) // 2, (size[1] - k) // 2)); data = io.BytesIO(); p.save(data, 'PNG' if n.endswith('.png') else 'ICO', **({} if n.endswith('.png') else {'sizes': [size]})); data = data.getvalue()
            elif n == 'about-logo.svg': data = open(PORT + '/logo.svg', 'rb').read()
            elif n.endswith('wordmark.svg'): data = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 372 99"><text x="186" y="76" text-anchor="middle" font-family="Xevyron Sans, sans-serif" font-weight="600" font-size="84" fill="context-fill #20123a">%s</text></svg>\n' % NAME).encode()
            elif n == 'firefox-branding.js': data = open(PORT + '/prefs.js', 'rb').read()
            else: data = open(os.path.join(r, n), encoding='utf-8').read().replace('Nightly', NAME).replace('-brand-product-name = Firefox', '-brand-product-name = ' + NAME).replace('trademarkInfo = { " " }', 'trademarkInfo = It does not come from Mozilla. Firefox is a trademark of the Mozilla Foundation.').replace('nightlyunofficial', NAME.lower()).encode()
            if not os.path.exists(to) or open(to, 'rb').read() != data: open(to, 'wb').write(data)

def package():
    """dist/firefox as an application of Xevyron OS"""
    at = OBJ + '/dist/firefox/'; out = OBJ + '/dist/%s.xvapp' % NAME; exe = NAME.lower(); names = sorted(os.path.relpath(os.path.join(r, n), at).replace('\\', '/') for r, _, ns in os.walk(at) for n in ns); read = lambda p: open(p, 'rb').read()
    rule = '\n\n' + '=' * 78 + '\n\n'; note = rule.join([open(PORT + '/NOTICE.txt', encoding='utf-8').read()] + [open(p, encoding='utf-8', errors='replace').read() for p in (SRC + '/LICENSE', packages.FF + '/LICENSE.md', packages.FF + '/COPYING.LGPLv2.1')])
    packages.pack([('app.conf', read(PORT + '/app.conf').replace(b'@VERSION@', version.encode()), 0), (exe, read(at + 'firefox'), 1), ('icon.png', read(PORT + '/icon.png'), 0), ('LICENSE.txt', note.encode(), 0)] + [(n, read(at + n), 0) for n in names if n not in ('firefox', 'precomplete')], out)
    print('%s, %.1f MB' % (out, os.path.getsize(out) / 1e6))

def letters():
    """The typefaces. Firefox looks in this folder, and without a single one it does not start: those of the system, Mozilla's emoji, and Noto for other writing systems"""
    to = OBJ + '/dist/bin/fonts'; shutil.rmtree(to, ignore_errors=True); truefont.write(to); shutil.copyfile(SRC + '/browser/fonts/TwemojiMozilla.ttf', to + '/TwemojiMozilla.ttf'); noto = typefaces.fonts()
    if not noto: print('without Noto, so most writing systems will be boxes: python tools/typefaces.py fetch'); return
    for p in noto: shutil.copyfile(p, to + '/' + os.path.basename(p))
    whose = {}
    for p in noto: n = typefaces.names(p); whose.setdefault(n[0].strip(), set()).add(re.sub(r' CJK JP$', ' CJK', n.get(16) or n[1]))
    M.write(to + '/OFL-Noto.txt', '\n'.join('%s\n  %s' % (', '.join(sorted(v)), k) for k, v in sorted(whose.items())) + '\n\n' + open(typefaces.HOME + '/LICENSE', encoding='utf-8').read())
def pack():
    """Puts the files beside the program, first one by one into dist/bin, then as Mozilla ships them, most of them inside omni.ja, into dist/firefox"""
    letters(); got = described(); from mozpack.copier import FileCopier; from mozpack.manifests import InstallManifest; from mozbuild.preprocessor import Preprocessor; t = time.time(); n = 0; bad = []
    for base in sorted(got['install']):
        if '/gmp-' in base or base.endswith('/gtest'): continue # plugins for protected films, which are programs of their own; Mozilla's tests
        c = FileCopier(); InstallManifest(OBJ + '/faster/install_' + base.replace('/', '_')).populate_registry(c, defines_override={**DEFINES, 'AB_CD': 'en-US'}, link_policy='copy')
        while True: # all that is wrong at once, not one after the other
            try:
                n += c.copy(OBJ + '/' + base, remove_unaccounted=False).updated_files_count
                break
            except FileNotFoundError as e: bad.append(e.filename); c.remove(next(x for x, f in c if getattr(f, 'path', None) == e.filename))
            except Preprocessor.Error as e:
                bad.append(str(e.args[0])); c.remove(next(x for x, f in c if getattr(f, 'path', None) == e.args[0][0].replace('$SRCDIR', SRC)))
    if bad: sys.exit('these cannot be made:\n' + '\n'.join(bad))
    preprocess(SRC + '/browser/app/profile/channel-prefs.js', OBJ + '/dist/bin/defaults/pref/channel-prefs.js', substitute=True)
    M.write(OBJ + '/dist/bin/res/multilocale.txt', 'en-US\n'); from mozbuild.action import locale_manifest
    locale_manifest.main(['--output', OBJ + '/browser/installer/locale-manifest.in', '--base-path', '@RESPATH@', '--locales', 'en-US', '--locale-entries', '@RESPATH@/browser/chrome/', '@RESPATH@/chrome/'])
    print('%d files are new or have changed, %.0f s' % (n, time.time() - t), flush=True); to = OBJ + '/dist/firefox'; shutil.rmtree(to, ignore_errors=True)
    names = dict(MOZ_APP_NAME='firefox', PREF_DIR='defaults/preferences', MOZ_APP_DISPLAYNAME=ANSWERS['MOZ_APP_DISPLAYNAME'], MOZ_SYSTEM_NSPR=1, MOZ_SYSTEM_NSS=1, JAREXT='', MOZ_CHILD_PROCESS_NAME='plugin-container', BINPATH='bin', RESPATH='bin', LPROJ_ROOT='en', AB_CD='en-US', PKG_LOCALE_MANIFEST=OBJ + '/browser/installer/locale-manifest.in', DLL_PREFIX='lib', DLL_SUFFIX='.so', BIN_SUFFIX='', ENABLE_WEBDRIVER=1)
    said = run('main', 'pack', quiet=False, script=SRC + '/toolkit/mozapps/installer/packager.py', args=['-D%s=%s' % x for x in names.items()] + ['--format', 'omni', '--ignore-errors', SRC + '/browser/installer/package-manifest.in', OBJ + '/dist', to]); M.write(OBJ + '/pack.txt', said)
    print(said[-6000:]); files = [os.path.join(r, f) for r, _, ns in os.walk(to) for f in ns]; print('packed in %.0f s: %s, %d files, %.1f MB' % (time.time() - t, to, len(files), sum(map(os.path.getsize, files)) / 1e6)); package()

ARCHIVES = {'js_static': 'js/src/', 'mozglue_static': 'mozglue/static/'} # Mozilla gives these to the linker as archives, from which it takes what is still missing: some names are in the library as well
def link(objects, rust_library):
    """One program. All objects of the library are named, as Mozilla does: some are reached only by what they register themselves with"""
    t = time.time(); out = OBJ + '/dist/bin/firefox'; codecs = [announced([o for o in objects if '/o/' + CODECS in o], 'codecs', ['libmozavutil.so', 'libmozavcodec.so']), ffmpeg()]; of = {n: [o for o in objects if o.replace('/o/made/', '/o/').startswith(OBJ + '/o/' + at)] for n, at in ARCHIVES.items()}; apart = {o for os_ in of.values() for o in os_}; archives = [M.Maker.archive(types.SimpleNamespace(obj=OBJ), n, os_) for n, os_ in of.items()]
    M.write(OBJ + '/o/objects.txt', '\n'.join('"%s"' % o for o in objects if '/o/' + CODECS not in o and o not in apart))
    nss = [l.replace('\\', '/') for l in sorted(glob.glob(NSS + '/lib*.a')) if not re.search(r'gtest|testlib|sectool|cpputil', l)]; nspr = ['%s/lib%s.a' % (NSPR, n) for n in M.Nspr.LIBS]
    wrong = M.Maker.program(None, out, ['@' + OBJ + '/o/objects.txt', *codecs, NSS + '/o/module-nssckbi.o', '--error-limit=0', '--start-group'] + archives + [rust_library] + nss + nspr + ['--end-group'] + xevcc.library() + ['--start-group'] + sorted(glob.glob(build.OUT + '/obj/third/lib*.a')) + ['--end-group'])
    if wrong:
        M.write(OBJ + '/link.txt', wrong); missing = collections.Counter(re.findall(r'undefined symbol: (.*)', wrong)); twice = re.findall(r'duplicate symbol: (.*)', wrong); other = [l for l in wrong.splitlines() if 'error:' in l and 'undefined symbol' not in l and 'duplicate symbol' not in l]
        print('\n'.join([l[:300] for l in other[:20]] + ['twice: ' + n for n in sorted(set(twice))[:60]] + ['missing: ' + n for n in sorted(missing)[:200]])); sys.exit('linking failed after %.0f s: %d names are missing, %d are there twice; all of it is in %s/link.txt' % (time.time() - t, len(missing), len(set(twice)), OBJ))
    print('linked in %.0f s: %s, %.1f MB' % (time.time() - t, out, os.path.getsize(out) / 1e6))

if __name__ == '__main__':
    what = sys.argv[1:2]; opt = lambda n, d: int(sys.argv[sys.argv.index(n) + 1]) if n in sys.argv else d
    if what == ['describe']: describe()
    elif what == ['generate']: generate()
    elif what == ['pack']: pack()
    elif what == ['rust']: rust(opt('--workers', 0))
    elif what == ['build']: make(opt('--workers', 0), '--no-rust' not in sys.argv, '--only-link' in sys.argv)
    elif what == ['check']: check([a for i, a in enumerate(sys.argv[2:], 2) if not a.startswith('--') and not sys.argv[i - 1].startswith('--')], opt('--workers', 0), opt('--every', 1), '--again' in sys.argv)
    else: print(__doc__)
