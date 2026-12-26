//! What the standard library of Rust promises, checked in the system. Started by tools/test_rust.py with the arguments `one "two words" ""`.
#![feature(peer_credentials_unix_socket)]
use std::cell::{Cell, RefCell};
use std::collections::{BTreeMap, HashMap, HashSet};
use std::ffi::OsStr;
use std::fs::{self, File, OpenOptions};
use std::io::{self, BufRead, BufReader, BufWriter, ErrorKind, IoSlice, IoSliceMut, Read, Seek, SeekFrom, Write};
use std::net::{Ipv4Addr, Shutdown, SocketAddr, TcpListener, TcpStream, ToSocketAddrs, UdpSocket};
use std::os::fd::{AsRawFd, FromRawFd, IntoRawFd, OwnedFd};
use std::os::unix::ffi::OsStrExt;
use std::os::unix::fs::{FileExt, MetadataExt, OpenOptionsExt, PermissionsExt};
use std::os::unix::net::{UnixListener, UnixStream};
use std::os::unix::process::{CommandExt, ExitStatusExt};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Arc, Barrier, Condvar, LazyLock, Mutex, Once, OnceLock, RwLock, mpsc};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use std::{env, panic, thread};

static CHECKS: AtomicUsize = AtomicUsize::new(0);
static FAILED: AtomicUsize = AtomicUsize::new(0);

macro_rules! check {
    ($e:expr) => {{
        CHECKS.fetch_add(1, Ordering::Relaxed);
        if !$e {
            FAILED.fetch_add(1, Ordering::Relaxed);
            println!("rtest.rs:{}: {} (last error: {})", line!(), stringify!($e), io::Error::last_os_error());
        }
    }};
}
macro_rules! same {
    ($a:expr, $b:expr) => {{
        CHECKS.fetch_add(1, Ordering::Relaxed);
        match (&$a, &$b) {
            (a, b) if a == b => {}
            (a, b) => {
                FAILED.fetch_add(1, Ordering::Relaxed);
                println!("rtest.rs:{}: {} is {:?}, not {:?}", line!(), stringify!($a), a, b);
            }
        }
    }};
}
fn kind<T>(r: io::Result<T>) -> Option<ErrorKind> {
    r.err().map(|e| e.kind())
}

fn arguments() {
    let a: Vec<String> = env::args().skip(1).collect();
    same!(a, ["one", "two words", ""]);
    let me = env::current_exe().unwrap();
    check!(me.is_absolute() && me.file_name().unwrap().to_str().unwrap().starts_with("rtest"));
    unsafe { env::set_var("RTEST", "Grüße") };
    same!(env::var("RTEST").unwrap(), "Grüße");
    check!(env::vars_os().any(|(k, v)| k == "RTEST" && v == "Grüße"));
    unsafe { env::remove_var("RTEST") };
    check!(env::var_os("RTEST").is_none());
    same!(env::consts::OS, "xevyron");
    same!(env::consts::FAMILY, "unix");
    same!(env::consts::ARCH, "x86_64");
    check!(cfg!(target_os = "xevyron"));
    check!(env::temp_dir().is_dir());
    check!(env::home_dir().is_some_and(|h| h.is_dir()));
    let d = env::current_dir().unwrap();
    env::set_current_dir("/tmp").unwrap();
    same!(env::current_dir().unwrap(), Path::new("/tmp"));
    env::set_current_dir(&d).unwrap();
    same!(kind(env::set_current_dir("/does/not/exist")), Some(ErrorKind::NotFound));
}

fn files(dir: &Path) {
    let p = dir.join("Datei mit Ümlaut");
    let mut f = File::create(&p).unwrap();
    f.write_all(b"0123456789").unwrap();
    same!(f.seek(SeekFrom::Current(-4)).unwrap(), 6);
    same!(f.write_vectored(&[IoSlice::new(b"ab"), IoSlice::new(b"cde")]).unwrap(), 5);
    f.sync_all().unwrap();
    f.sync_data().unwrap();
    same!(f.metadata().unwrap().len(), 11);
    drop(f);
    same!(fs::read_to_string(&p).unwrap(), "012345abcde");
    let f = OpenOptions::new().read(true).write(true).open(&p).unwrap();
    let mut b = [0; 4];
    f.read_exact_at(&mut b, 3).unwrap();
    same!(&b, b"345a");
    f.write_all_at(b"XY", 9).unwrap();
    same!((&f).stream_position().unwrap(), 0);
    let (mut x, mut y) = ([0; 3], [0; 5]);
    same!((&f).read_vectored(&mut [IoSliceMut::new(&mut x), IoSliceMut::new(&mut y)]).unwrap(), 8);
    same!((&x, &y), (b"012", b"345ab"));
    f.set_len(4).unwrap();
    same!(fs::read(&p).unwrap(), b"0123");
    f.set_len(6).unwrap();
    same!(fs::read(&p).unwrap(), b"0123\0\0");
    let g = f.try_clone().unwrap();
    (&g).seek(SeekFrom::Start(2)).unwrap();
    same!((&f).stream_position().unwrap(), 2);
    OpenOptions::new().append(true).open(&p).unwrap().write_all(b"!").unwrap();
    same!(fs::read(&p).unwrap(), b"0123\0\0!");
    same!(kind(OpenOptions::new().write(true).create_new(true).open(&p)), Some(ErrorKind::AlreadyExists));
    same!(kind(File::open(dir.join("none"))), Some(ErrorKind::NotFound));
    same!(kind(fs::read_dir(&p)), Some(ErrorKind::NotADirectory));
    same!(kind(fs::write(dir, "")), Some(ErrorKind::IsADirectory));
    check!(File::open(dir.join("none")).unwrap_err().raw_os_error() == Some(2));

    let m = fs::metadata(&p).unwrap();
    check!(m.is_file() && !m.is_dir() && !m.file_type().is_symlink());
    check!(m.ino() != 0 && m.mode() & 0o777 == m.permissions().mode() & 0o777);
    let old = m.modified().unwrap();
    check!(old.elapsed().unwrap() < Duration::from_secs(60));
    f.set_modified(UNIX_EPOCH + Duration::from_secs(1_000_000_000)).unwrap();
    same!(fs::metadata(&p).unwrap().modified().unwrap().duration_since(UNIX_EPOCH).unwrap().as_secs(), 1_000_000_000);
    fs::set_permissions(&p, fs::Permissions::from_mode(0o400)).unwrap();
    same!(fs::metadata(&p).unwrap().permissions().mode() & 0o777, 0o400);
    check!(fs::metadata(&p).unwrap().permissions().readonly());
    fs::set_permissions(&p, fs::Permissions::from_mode(0o644)).unwrap();
    same!(OpenOptions::new().write(true).create(true).mode(0o600).open(dir.join("secret")).unwrap().metadata().unwrap().mode() & 0o777, 0o600);

    let q = dir.join("copy");
    same!(fs::copy(&p, &q).unwrap(), 7);
    same!(fs::read(&q).unwrap(), fs::read(&p).unwrap());
    fs::rename(&q, dir.join("moved")).unwrap();
    check!(!q.exists() && dir.join("moved").exists());
    check!(fs::hard_link(&p, &q).is_err());
    check!(std::os::unix::fs::symlink(&p, &q).is_err());
    fs::create_dir_all(dir.join("deep/er/and/deeper")).unwrap();
    same!(fs::canonicalize(dir.join("deep/../moved")).unwrap(), dir.join("moved"));
    fs::write(dir.join("deep/er/file"), "x").unwrap();
    same!(kind(fs::remove_dir(dir.join("deep"))), Some(ErrorKind::DirectoryNotEmpty));
    same!(kind(fs::create_dir(dir.join("deep"))), Some(ErrorKind::AlreadyExists));
    let mut names: Vec<_> = fs::read_dir(dir).unwrap().map(|e| e.unwrap()).map(|e| (e.file_name().into_string().unwrap(), e.file_type().unwrap().is_dir(), e.metadata().unwrap().len())).collect();
    names.sort();
    same!(names.iter().map(|n| (n.0.as_str(), n.1)).collect::<Vec<_>>(), [("Datei mit Ümlaut", false), ("deep", true), ("moved", false), ("secret", false)]);
    same!(names[2].2, 7);
    fs::remove_dir_all(dir.join("deep")).unwrap();
    check!(!dir.join("deep").exists());

    let big = dir.join("big");
    let mut w = BufWriter::new(File::create(&big).unwrap());
    for i in 0..100_000 {
        writeln!(w, "line {i}").unwrap();
    }
    w.flush().unwrap();
    let r = BufReader::new(File::open(&big).unwrap());
    same!(r.lines().map(|l| l.unwrap()[5..].parse::<u64>().unwrap()).sum::<u64>(), 4_999_950_000);
    // Many threads read one file, each at places of its own
    let f = File::open(&big).unwrap();
    let whole = fs::read(&big).unwrap();
    thread::scope(|s| {
        for t in 0..4u64 {
            let (f, whole) = (&f, &whole);
            s.spawn(move || {
                let mut good = true;
                for i in 0..500 {
                    let at = (i * 1931 + t * 777) % (whole.len() as u64 - 64);
                    let mut b = [0; 64];
                    f.read_exact_at(&mut b, at).unwrap();
                    good &= b[..] == whole[at as usize..at as usize + 64];
                }
                check!(good);
            });
        }
    });
    let a = File::open(&big).unwrap();
    same!(kind(a.lock_shared()), Some(ErrorKind::Unsupported)); // the system has no locks for files
}

fn threads() {
    check!(thread::available_parallelism().unwrap().get() >= 1);
    let n = Arc::new(Mutex::new(0));
    let all: Vec<_> = (0..8).map(|i| { let n = n.clone(); thread::Builder::new().name(format!("number {i}")).spawn(move || { for _ in 0..10_000 { *n.lock().unwrap() += 1 } thread::current().name().unwrap().to_string() }).unwrap() }).collect();
    let names: HashSet<String> = all.into_iter().map(|t| t.join().unwrap()).collect();
    same!((*n.lock().unwrap(), names.len()), (80_000, 8));

    thread_local! {
        static MINE: Cell<u32> = const { Cell::new(1) };
        static LAST: RefCell<Option<Tell>> = const { RefCell::new(None) };
    }
    struct Tell(mpsc::Sender<u32>);
    impl Drop for Tell { fn drop(&mut self) { self.0.send(MINE.get()).unwrap() } }
    MINE.set(5);
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || { MINE.set(MINE.get() + 1); LAST.with_borrow_mut(|l| *l = Some(Tell(tx))) }).join().unwrap();
    same!((rx.recv(), rx.recv().is_err(), MINE.get()), (Ok(2), true, 5));

    let pair = (Mutex::new(false), Condvar::new());
    let t0 = Instant::now();
    let (g, late) = pair.1.wait_timeout(pair.0.lock().unwrap(), Duration::from_millis(50)).unwrap();
    check!(late.timed_out() && !*g && t0.elapsed() >= Duration::from_millis(50) && t0.elapsed() < Duration::from_millis(500));
    drop(g);
    thread::scope(|s| {
        s.spawn(|| { thread::sleep(Duration::from_millis(20)); *pair.0.lock().unwrap() = true; pair.1.notify_all() });
        check!(*pair.1.wait_while(pair.0.lock().unwrap(), |ready| !*ready).unwrap());
    });
    let lock = RwLock::new(vec![0; 4]);
    thread::scope(|s| for i in 0..4 { let lock = &lock; s.spawn(move || for _ in 0..1000 { if lock.read().unwrap()[i] < 1000 { lock.write().unwrap()[i] += 1 } }); });
    same!(*lock.read().unwrap(), [1000; 4]);
    let (barrier, leaders) = (Barrier::new(5), AtomicUsize::new(0));
    thread::scope(|s| for _ in 0..5 { s.spawn(|| for _ in 0..100 { if barrier.wait().is_leader() { leaders.fetch_add(1, Ordering::Relaxed); } }); });
    same!(leaders.into_inner(), 100);
    static ONCE: Once = Once::new();
    static CELL: OnceLock<u32> = OnceLock::new();
    static LAZY: LazyLock<String> = LazyLock::new(|| "made when needed".into());
    let runs = AtomicUsize::new(0);
    thread::scope(|s| for i in 0..4 { let runs = &runs; s.spawn(move || { ONCE.call_once(|| { runs.fetch_add(1, Ordering::Relaxed); }); CELL.get_or_init(|| i); }); });
    same!((runs.into_inner(), CELL.get().is_some(), LAZY.as_str()), (1, true, "made when needed"));

    let (tx, rx) = mpsc::sync_channel(3);
    let t = thread::spawn(move || (0..1000).for_each(|i| tx.send(i).unwrap()));
    same!(rx.iter().sum::<i32>(), 499_500);
    t.join().unwrap();
    same!(rx.recv_timeout(Duration::from_millis(1)), Err(mpsc::RecvTimeoutError::Disconnected));
    let flag = Arc::new(AtomicBool::new(false));
    let f = flag.clone();
    let t = thread::spawn(move || { while !f.load(Ordering::Acquire) { thread::park() } 3 });
    thread::sleep(Duration::from_millis(10));
    flag.store(true, Ordering::Release);
    t.thread().unpark();
    same!(t.join().unwrap(), 3);
    let deep = thread::Builder::new().stack_size(16 << 20).spawn(|| { fn down(n: u32) -> u64 { let pad = std::hint::black_box([n as u8; 1000]); if n == 0 { 0 } else { down(n - 1) + pad[7] as u64 / 255 + 1 } } down(4_000) }).unwrap();
    check!(deep.join().unwrap() >= 4_000);
    for _ in 0..600 { thread::spawn(|| ()).join().unwrap() } // more than there may be at a time
}

fn panics() {
    panic::set_hook(Box::new(|_| ()));
    struct Count<'a>(&'a Cell<u32>);
    impl Drop for Count<'_> { fn drop(&mut self) { self.0.set(self.0.get() + 1) } }
    let n = Cell::new(0);
    let e = panic::catch_unwind(panic::AssertUnwindSafe(|| { let _a = Count(&n); let _b = Count(&n); if n.get() == 0 { panic!("number {}", std::hint::black_box(5)) } })).unwrap_err();
    same!((e.downcast_ref::<String>().map(|s| s.as_str()), n.get()), (Some("number 5"), 2));
    let e = panic::catch_unwind(|| panic::panic_any(77u8)).unwrap_err();
    same!(e.downcast_ref::<u8>(), Some(&77));
    let v: Vec<u8> = vec![];
    check!(panic::catch_unwind(|| v[std::hint::black_box(3)]).is_err());
    check!(panic::catch_unwind(|| 1 / std::hint::black_box(0)).is_err());
    check!(thread::spawn(|| panic!("in a thread")).join().is_err());
    let m = Arc::new(Mutex::new(1));
    let k = m.clone();
    let _ = thread::spawn(move || { let _g = k.lock().unwrap(); panic!() }).join();
    check!(m.is_poisoned() && *m.lock().unwrap_err().into_inner() == 1);
    extern "C-unwind" fn back(f: extern "C-unwind" fn()) { f() }
    extern "C-unwind" fn thrown() { panic!("through C") }
    check!(panic::catch_unwind(|| back(thrown)).is_err());
    let _ = panic::take_hook();
    check!(std::backtrace::Backtrace::force_capture().to_string().contains("rtest"));
}

fn processes(dir: &Path) {
    let me = env::current_exe().unwrap();
    let out = Command::new("echo").args(["a b", "c"]).output().unwrap();
    same!((out.status.success(), out.stdout.as_slice(), out.stderr.as_slice()), (true, b"a b c\n".as_slice(), b"".as_slice()));
    same!(Command::new(&me).arg("--exit").status().unwrap().code(), Some(7));
    let out = Command::new(&me).arg("--panic").env_remove("RUST_BACKTRACE").output().unwrap();
    same!((out.status.code(), String::from_utf8_lossy(&out.stderr).contains("on purpose")), (Some(101), true));
    let mut c = Command::new(&me).arg("--upper").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap();
    c.stdin.take().unwrap().write_all("durch die Röhre".as_bytes()).unwrap();
    let mut s = String::new();
    c.stdout.take().unwrap().read_to_string(&mut s).unwrap();
    same!((c.wait().unwrap().success(), s.trim_end()), (true, "DURCH DIE RÖHRE"));
    let out = Command::new(&me).arg("--where").current_dir(dir).env_clear().env("ONLY", "this").output().unwrap();
    same!(String::from_utf8_lossy(&out.stdout), format!("{}\nONLY=this\n", dir.display()));
    same!(kind(Command::new("no-such-program").spawn()), Some(ErrorKind::NotFound));
    same!(kind(Command::new("/etc").spawn()), Some(ErrorKind::PermissionDenied));
    same!(kind(Command::new("echo").current_dir("/none").spawn()), Some(ErrorKind::NotFound));
    let log = File::create(dir.join("log")).unwrap();
    check!(Command::new(&me).arg("--both").stdout(log.try_clone().unwrap()).stderr(log).status().unwrap().success());
    same!(fs::read_to_string(dir.join("log")).unwrap(), "out\nerr\n");
    let mut c = Command::new(&me).arg("--forever").stdout(Stdio::null()).spawn().unwrap();
    same!(c.try_wait().unwrap(), None);
    c.kill().unwrap();
    let s = c.wait().unwrap();
    check!(!s.success() && (s.code().is_some() || s.signal().is_some()));
    c.kill().unwrap(); // it is over, that is no error
    same!(kind(Command::new("echo").uid(1).spawn()), Some(ErrorKind::Unsupported));
    let out = Command::new(&me).arg("--exec").output().unwrap();
    same!((out.status.code(), out.stdout.as_slice()), (Some(0), b"replaced\n".as_slice()));
    let (mut r, w) = io::pipe().unwrap();
    let mut c = Command::new("echo").arg("pipe").stdout(w).spawn().unwrap();
    let mut s = String::new();
    r.read_to_string(&mut s).unwrap();
    same!((c.wait().unwrap().success(), s.as_str()), (true, "pipe\n"));
    // More than fits into a pipe, in both directions at once
    let mut c = Command::new("cat").stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap();
    let mut i = c.stdin.take().unwrap();
    let t = thread::spawn(move || i.write_all(&vec![b'x'; 1_000_000]).unwrap());
    same!(c.wait_with_output().unwrap().stdout.len(), 1_000_000);
    t.join().unwrap();
}

fn network() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let at = l.local_addr().unwrap();
    check!(at.ip() == Ipv4Addr::LOCALHOST && at.port() != 0);
    let t = thread::spawn(move || {
        let (mut s, from) = l.accept().unwrap();
        same!(s.peer_addr().unwrap(), from);
        same!(s.local_addr().unwrap(), l.local_addr().unwrap());
        let mut all = Vec::new();
        s.read_to_end(&mut all).unwrap();
        s.write_all(&all.iter().rev().copied().collect::<Vec<u8>>()).unwrap();
        l
    });
    let mut s = TcpStream::connect(at).unwrap();
    same!((s.peer_addr().unwrap(), s.local_addr().unwrap().ip().to_string()), (at, "127.0.0.1".to_string()));
    s.set_nodelay(true).unwrap();
    check!(s.nodelay().unwrap());
    let data: Vec<u8> = (0..300_000u32).map(|i| (i.wrapping_mul(i) >> 7) as u8).collect();
    s.write_all(&data).unwrap();
    s.shutdown(Shutdown::Write).unwrap();
    let mut first = [0; 10];
    same!(s.peek(&mut first).unwrap(), 10);
    let mut back = Vec::new();
    s.read_to_end(&mut back).unwrap();
    back.reverse();
    check!(first[0] == *data.last().unwrap() && back == data);
    let l = t.join().unwrap();

    l.set_nonblocking(true).unwrap();
    same!(kind(l.accept()), Some(ErrorKind::WouldBlock));
    l.set_nonblocking(false).unwrap();
    let mut s = TcpStream::connect_timeout(&at, Duration::from_secs(2)).unwrap();
    let (o, _) = l.accept().unwrap();
    s.set_read_timeout(Some(Duration::from_millis(60))).unwrap();
    same!(s.read_timeout().unwrap(), Some(Duration::from_millis(60)));
    same!(s.write_timeout().unwrap(), None);
    let t0 = Instant::now();
    check!(matches!(kind(s.read(&mut first)), Some(ErrorKind::WouldBlock | ErrorKind::TimedOut)) && t0.elapsed() >= Duration::from_millis(55));
    s.set_nonblocking(true).unwrap();
    same!(kind(s.read(&mut first)), Some(ErrorKind::WouldBlock));
    s.set_nonblocking(false).unwrap();
    s.set_write_timeout(Some(Duration::from_millis(100))).unwrap();
    let mut sent = 0;
    let e = loop { match s.write(&[7; 50_000]) { Ok(n) => sent += n, Err(e) => break e } };
    check!(matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::TimedOut) && sent >= 65_536);
    drop(s);
    let mut n = 0;
    for b in o.bytes() { check_quiet(b.unwrap() == 7); n += 1 }
    same!(n, sent);
    drop(l);
    same!(kind(TcpStream::connect(at)), Some(ErrorKind::ConnectionRefused));
    same!(kind(TcpStream::connect_timeout(&at, Duration::from_secs(2))), Some(ErrorKind::ConnectionRefused));
    let l = TcpListener::bind(at).unwrap(); // although somebody was connected there a moment ago
    same!(kind(TcpListener::bind(at)), Some(ErrorKind::AddrInUse));
    same!(kind(TcpListener::bind("1.2.3.4:80")), Some(ErrorKind::AddrNotAvailable));
    drop(l);

    let (a, b) = (UdpSocket::bind("127.0.0.1:0").unwrap(), UdpSocket::bind("127.0.0.1:0").unwrap());
    same!(a.send_to(b"hello", b.local_addr().unwrap()).unwrap(), 5);
    let mut buf = [0; 100];
    same!(b.peek_from(&mut buf).unwrap(), (5, a.local_addr().unwrap()));
    same!(b.recv_from(&mut buf).unwrap(), (5, a.local_addr().unwrap()));
    same!(&buf[..5], b"hello");
    b.connect(a.local_addr().unwrap()).unwrap();
    same!(b.peer_addr().unwrap(), a.local_addr().unwrap());
    b.send(b"back").unwrap();
    same!(a.recv(&mut buf).unwrap(), 4);
    b.set_nonblocking(true).unwrap();
    same!(kind(b.recv(&mut buf)), Some(ErrorKind::WouldBlock));
    a.set_read_timeout(Some(Duration::from_millis(30))).unwrap();
    check!(matches!(kind(a.recv_from(&mut buf)), Some(ErrorKind::WouldBlock | ErrorKind::TimedOut)));
    a.set_broadcast(true).unwrap();
    check!(a.broadcast().unwrap());

    same!("127.0.0.1:80".to_socket_addrs().unwrap().collect::<Vec<_>>(), [SocketAddr::from(([127, 0, 0, 1], 80))]);
    check!(("localhost", 80).to_socket_addrs().unwrap().any(|a| a.ip().is_loopback()));
    check!(("no.such.name.invalid", 80).to_socket_addrs().is_err());
    check!(TcpListener::bind("[::1]:0").is_err());
}
fn check_quiet(good: bool) {
    if !good { check!(good) }
}

fn local_sockets(dir: &Path) {
    let (mut a, mut b) = UnixStream::pair().unwrap();
    a.write_all(b"over there").unwrap();
    let mut buf = [0; 10];
    b.read_exact(&mut buf).unwrap();
    same!(&buf, b"over there");
    b.set_read_timeout(Some(Duration::from_millis(20))).unwrap();
    check!(matches!(kind(b.read(&mut buf)), Some(ErrorKind::WouldBlock | ErrorKind::TimedOut)));
    let p = dir.join("socket");
    let l = UnixListener::bind(&p).unwrap();
    same!(l.local_addr().unwrap().as_pathname(), Some(p.as_path()));
    let q = p.clone();
    let t = thread::spawn(move || { let mut s = UnixStream::connect(&q).unwrap(); same!(s.peer_addr().unwrap().as_pathname(), Some(q.as_path())); s.write_all(b"x").unwrap(); });
    let (mut s, from) = l.accept().unwrap();
    check!(from.is_unnamed());
    same!(s.peer_cred().unwrap().pid, Some(std::process::id() as i32));
    let mut v = vec![];
    s.read_to_end(&mut v).unwrap();
    same!(v, b"x");
    t.join().unwrap();
    same!(kind(UnixStream::connect(dir.join("nobody"))), Some(ErrorKind::ConnectionRefused));
}

fn rest() {
    let t0 = Instant::now();
    thread::sleep(Duration::from_millis(30));
    check!((30..300).contains(&t0.elapsed().as_millis()));
    check!(SystemTime::now().duration_since(UNIX_EPOCH).unwrap().as_secs() > 1_780_000_000);
    let m: HashMap<_, _> = (0..10_000).map(|i| (format!("key {i}"), i)).collect();
    check!((0..10_000).all(|i| m[&format!("key {i}")] == i));
    same!(BTreeMap::from_iter((0..1000).rev().map(|i| (i, i * 2))).range(10..12).map(|x| *x.1).collect::<Vec<_>>(), [20, 22]);
    let (a, b) = (HashMap::<u8, u8>::new(), HashMap::<u8, u8>::new());
    use std::hash::BuildHasher;
    check!(a.hasher().hash_one(1) != b.hasher().hash_one(1));
    same!(format!("{:.3} {:e} {:?} {}", 2.0f64.sqrt(), 1234.5f64, 0.1f32 + 0.2f32, f64::MAX.ln()), "1.414 1.2345e3 0.3 709.782712893384");
    check!((1.0f64.exp().ln() - 1.0).abs() < 1e-15 && (0.5f64.sin().asin() - 0.5).abs() < 1e-15 && (2.5f32.powf(1.5) - 3.952_847).abs() < 1e-5);
    same!("Straße".to_uppercase(), "STRASSE");
    let v = vec![1u8; 300 << 20]; // comes from the system as pages of zeros and goes back
    same!(v.iter().map(|x| *x as u64).sum::<u64>(), 300 << 20);
    drop(v);
    #[repr(align(4096))]
    struct Page([u8; 4096]);
    check!((0..20).map(|i| Box::new(Page([i; 4096]))).all(|p| (&raw const *p) as usize % 4096 == 0 && p.0[4095] < 20));
    check!(Vec::<u8>::new().try_reserve_exact(1 << 46).is_err());
    let f = File::open("/bin").unwrap();
    let fd = f.into_raw_fd();
    let f = unsafe { OwnedFd::from_raw_fd(fd) };
    check!(f.as_raw_fd() == fd && f.try_clone().unwrap().as_raw_fd() != fd);
    same!(io::Error::from_raw_os_error(2).to_string(), io::Error::from_raw_os_error(2).to_string());
    check!(io::Error::from_raw_os_error(13).to_string().ends_with("(os error 13)"));
    same!(OsStr::from_bytes(b"\xff").to_string_lossy(), "\u{fffd}");
    check!(!std::io::IsTerminal::is_terminal(&File::open("/bin").unwrap()));
}

#[inline(never)]
fn fall() {
    panic!("on purpose")
}
#[allow(unconditional_recursion)]
fn overflow(n: u64) -> u64 {
    std::hint::black_box([n; 100])[3] + overflow(n + 1)
}

fn main() {
    match env::args().nth(1).as_deref() {
        Some("--panic") => fall(),
        Some("--exit") => std::process::exit(7),
        Some("--overflow") => println!("{} back again", overflow(0)),
        Some("--upper") => return io::stdin().lines().for_each(|l| println!("{}", l.unwrap().to_uppercase())),
        Some("--where") => { println!("{}", env::current_dir().unwrap().display()); return env::vars().for_each(|(k, v)| println!("{k}={v}")) }
        Some("--both") => { println!("out"); return eprintln!("err") }
        Some("--forever") => loop { println!("again") },
        Some("--exec") => panic!("{}", Command::new("echo").arg("replaced").exec()),
        _ => {}
    }
    let dir = PathBuf::from(format!("/tmp/rtest-{}", std::process::id()));
    fs::create_dir(&dir).unwrap();
    let parts: [(&str, &dyn Fn()); 8] = [("arguments", &arguments), ("files", &|| files(&dir)), ("threads", &threads), ("panics", &panics), ("processes", &|| processes(&dir)), ("network", &network), ("local sockets", &|| local_sockets(&dir)), ("the rest", &rest)];
    for (name, part) in parts {
        if panic::catch_unwind(panic::AssertUnwindSafe(part)).is_err() {
            FAILED.fetch_add(1, Ordering::Relaxed);
            println!("rtest: {name} was not finished");
        }
    }
    fs::remove_dir_all(&dir).unwrap();
    println!("rtest: {} checks, {} failed", CHECKS.load(Ordering::Relaxed), FAILED.load(Ordering::Relaxed));
}
