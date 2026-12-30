# Bringing programs from other systems

Many C and C++ programs without a window can be compiled as they are. Of the large ones Firefox runs under the name Vulpes, as an application with limited rights, but some things are still missing, and it has to be built from Mozilla's source; VLC and GIMP cannot run yet. The second half of this page lists what is missing for each of them and in which order it can be done.

## What is there

The library follows standard C and a part of POSIX. The headers are in `/sys/sdk/include`:

| Area | Headers |
|---|---|
| Text, messages | `regex syslog` |
| People, network cards | `pwd grp net/if ifaddrs` |
| Standard C | `assert ctype errno fenv float inttypes limits locale math setjmp signal stdint stdio stdlib string time uchar wchar wctype` |
| Files | `dirent fcntl libgen poll unistd sys/file sys/ioctl sys/select sys/stat sys/statvfs sys/types sys/time` |
| Processes and threads | `pthread sched semaphore spawn ucontext sys/wait` |
| Memory, limits, the system | `malloc sys/mman sys/resource sys/utsname` |
| Terminal, language, sound | `termios langinfo sys/soundcard` |
| C++, with `tools/xevcc.py` only | all of standard C++23 that libc++ 23 has, see [C++](#c) |
| Rust, with `tools/xevrust.py` only | the standard library of Rust 1.103, see [Rust](#rust) |
| Network and local sockets | `sys/socket sys/un sys/uio netinet/in netinet/tcp arpa/inet netdb` |

`printf`, `strtod` and the mathematics are complete and tested against an exact calculation (`tools/hwmodel/numbers_model.py`). The whole surface is tested by `tools/xcc/posix.c`, memory and local sockets by `tools/xcc/mapping.c`, wide characters and what else came with version 0.11 by `tools/xcc/wide.c`, time zones and Bessel functions by `tools/xcc/zones.c`, names of sockets, waiting with an end, semaphores and many threads by `tools/xcc/sockets.c`, handlers for faults by `tools/xcc/faults.c`, what programs hand each other and locks on files by `tools/xcc/sharing.c`, regular expressions by `tools/xcc/patterns.c`.

These things are different:

| | |
|---|---|
| `fork` | returns `ENOSYS`. Use `posix_spawn`, `system` or `popen`. `execv` starts the program, waits for it and ends with its result. |
| Signals | `raise`, and handlers for it and for the program's own faults (`SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`, `SIGTRAP`), with `sigaction`, `sigaltstack` and the registers in `ucontext_t`. `kill` and `^C` end a program; there are no handlers for that, no `SIGCHLD`, no `alarm`. |
| Links | there are neither symbolic nor hard ones; `link` and `symlink` fail |
| `mmap`, `mprotect` | Memory is never writable and executable at the same time (`EACCES`); write first, then change it with `mprotect`. Shared memory is never executable. An application needs the permission `code` for `PROT_EXEC`. |
| Shared libraries | do not exist. `dlopen` in `<dlfcn.h>` always fails, and `dlerror` says why. Programs are linked statically for a fixed address. |
| Characters | Text is UTF-8 everywhere, also in the locale "C", the only one `setlocale` knows. `wchar_t` has 32 bits. `iconv` is missing. |
| `long double` | is the same as `double`, 64 bits. This is allowed, but other systems on these processors have 80. |
| Special files | no `mkfifo`; `pipe` works |
| Descriptors for a new program | It gets 0, 1, 2 and what `posix_spawn_file_actions_adddup2` names. On other systems it gets everything that is not marked with `FD_CLOEXEC`; here every new descriptor has this mark, and `fcntl(fd, F_SETFD, 0)` takes it away. |
| Locks for files | whole files with `flock`, parts of them with `fcntl(fd, F_SETLK, …)`. The two do not know of each other. |
| Regular expressions | `regcomp` finds the longest match, as POSIX says, and never takes much longer for a difficult pattern. `\1` in a pattern is refused (`REG_ESUBREG`). |
| Time zones | `TZ` takes the notation of POSIX (`CET-1CEST,M3.5.0,M10.5.0/3`). There is no database of places, so `Europe/Berlin` counts as UTC. Without `TZ` the zone is the one of the settings. |
| Sound | `/dev/audio` takes 48,000 frames per second, 16 bit, two channels. `ioctl(fd, SNDCTL_DSP_GETODELAY, &bytes)` tells what has not been played yet. |
| AVX | The kernel keeps the registers of SSE only, so programs find no AVX. |
| Thread-local variables | with `tools/xevcc.py` only; `xcc` does not know them. `pthread_getspecific` works with both. |
| Local sockets | `SOCK_STREAM`, `SOCK_SEQPACKET`, and `SOCK_DGRAM` for `socketpair` only. A name is no file: it appears in no folder and is free again when its socket is closed. Only programs of the same user find it. One message holds at most 64 KB and 64 descriptors. |
| IPv6 | missing |
| Encryption (TLS) | `<tls.h>`, or the interface of Mbed TLS 4.1 directly (client only, TLS 1.2 and 1.3). The interface of OpenSSL is missing. |

These libraries of other projects are ready to use, with their usual headers: **zlib** 1.4, **libpng** 1.6.59, **libjpeg-turbo** 3.2.2 (the interface of libjpeg 6b, no TurboJPEG, no assembly) and **FreeType** 2.15.0 (TrueType, OpenType, Type 1, PCF and BDF; no WOFF2, no HarfBuzz). `-lz -lpng -ljpeg -lfreetype` may be said, but need not.

A source file includes either `<xev.h>`, `<gui.h>` or the POSIX headers such as `<unistd.h>`, because some names mean slightly different things. Standard C goes with both. A program that needs both has one file for the window and others for the rest. A program that draws every pixel itself, as games and large ports do, takes `<xevyron/window.h>` instead of `<gui.h>`: it goes together with everything, also with C++, see [API.md](API.md#windows-for-programs-that-draw-themselves).

## Two compilers

**`xcc` on Xevyron OS** compiles C11 without inline assembly, variable-length arrays, `<stdatomic.h>` and vectors.

**`tools/xevcc.py` on another computer** is clang with the headers and the library of Xevyron OS. It has everything clang has for C and C++, and its programs are as fast as clang makes them:

```powershell
python build.py
python tools/xevcc.py -o hello hello.c
python -m http.server
```

In a second window start Xevyron OS with `python run.py`. In its Terminal:

```sh
wget http://10.0.2.2:8000/hello
chmod 755 hello
./hello
```

It accepts the options of clang and ignores `-l…`, so a Makefile can use it: `make CC="python C:/os/tools/xevcc.py"`. For `configure` scripts and CMake name `x86_64-unknown-none-elf` as the target, say that programs cannot be run while configuring, and switch shared libraries off.

### C++

A file whose name ends in `.cpp`, `.cc`, `.cxx` or `.C` is compiled as C++, also together with files in C:

```powershell
python tools/xevcc.py -O2 -o hello hello.cpp part.c
```

The library is libc++ of LLVM 23 with libc++abi and libunwind, unchanged. Without `-std=` the language is C++23. Exceptions, `dynamic_cast`, threads, `thread_local`, atomics with waiting, streams, `<filesystem>`, `<format>`, `<print>`, `<regex>` and `<charconv>` work. An exception that nobody catches ends the program with its type and text.

| Different from other systems | |
|---|---|
| Missing | `import std`, time zones of `<chrono>`, parallel algorithms, `<stacktrace>` |
| Exceptions through functions in C | end the program, for example out of the function that `qsort` calls. Functions of the C library cannot be unwound. |
| Files of wide characters (`std::wfstream`) | cannot be moved to a place relative to the present one, because the characters in the file have different lengths |
| Memory | is given only when it is used for the first time. A program that uses more than there is ends with a segmentation fault and not with `std::bad_alloc`. |
| Windows | `gui.h` and `xev.h` are headers for C. Put the window into a file in C and call it through `extern "C"`. |

### Rust

`tools/xevrust.py` calls the rustc and cargo of [rustup](https://rustup.rs) with a target for Xevyron OS, `x86_64-unknown-xevyron`. It needs one certain version, because the standard library is changed for it:

```powershell
rustup toolchain install nightly-2026-12-24 --profile minimal --component rust-src
python build.py
python tools/xevrust.py -o hello hello.rs
python tools/xevrust.py cargo build --release
```

The first call makes the standard library, in about half a minute. A package needs no change for this; the program is in `target/x86_64-unknown-xevyron/release`. If it contains C or C++, `tools/xevcc.py` compiles that.

In a program `cfg(target_os = "xevyron")` and `cfg(unix)` are true. Many crates know the systems they run on by name and have to learn this one, above all those that call the system directly.

| Different from other systems | |
|---|---|
| Processes | `Command` works, also with `current_dir`. `pre_exec`, `uid`, `gid`, `groups`, `process_group` and `setsid` are refused with `Unsupported`, because there is no `fork`. `exec` starts the program, waits for it and ends with its result. |
| Files | no links and no `File::lock`. Times are kept in seconds. `canonicalize` goes by the text of a path. |
| Network | IPv4 only; no `set_ttl`, no `set_linger` |
| `UnixDatagram` | in pairs only |
| `dylib`, `cdylib`, procedural macros | Libraries become part of the program. Procedural macros run on the other computer and work as usual. |
| Too deep a recursion | ends the program with a segmentation fault, without the message other systems give |

## Steps for a port

1. Compile one source file and look which headers are missing.
2. Switch off what the system lacks: shared libraries, translations, `fork`, IPv6. Most projects have options for that.
3. Compile the tests of the project as well and run them here. A program that starts is not yet a program that works.
4. Write an `app.conf` ([APPLICATIONS.md](APPLICATIONS.md)) that asks for as few permissions as possible.
   The groups `lib_*` in `tools/test_libraries.py` show how: they compile the test programs of four projects, run them in the system and take the expected results from the files of the projects.
5. Keep changes as patches against a named version, together with the licence. Offer them to the project if they are useful to others.
6. Make a package with `xpkg build`.

Names and logos of other projects belong to them. Mozilla, for example, does not allow a changed Firefox to be called Firefox without permission. A port that is not official needs a name of its own.

## Three examples

The folder `ports` has three complete ports. The sources of the projects are unchanged in `third_party`; `tools/packages.py` says how they are compiled and packed.

**Lua** needs nothing but standard C. The port is one `app.conf` with `command=lua` and the icon. Three functions were missing in the C library (`flockfile`, `funlockfile`, `getc_unlocked`); they are there now for everybody. `^C` ends Lua instead of interrupting the script, because there are no signals.

**Freedoom** is the engine doomgeneric with a window, keys, sound and music of its own:

| File | |
|---|---|
| `window.c` | `gui.h`: the window, the picture at 4:3, keys, messages. The game runs in a second thread, because it does not return from its main loop. |
| `game.c` | POSIX: starts the engine, its time, pause without focus, settings, files of the user |
| `sound.c` | Mixes effects and music and writes them to `/dev/audio` |
| `music.c` | Reads MIDI and MUS and plays them with FM synthesis, with the instruments in the game's own file |

It shows how to keep the two families of headers apart, how a game gets every key (`WIN_KEYS` and `on_key`), and how an application works with only one permission.

**Cinema** is a window around the libraries of FFmpeg:

| File | |
|---|---|
| `window.c` | `gui.h`: picture, controls, menus, full screen |
| `media.c` | POSIX and FFmpeg: one thread reads the file, one makes pictures, one makes sound. How much has been heard sets the pace for the pictures. |

FFmpeg has a large `configure` for Unix. It was run once on another computer; its result is in `third_party/config/ffmpeg`, so building needs neither it nor `make`. The parts in assembly are used up to SSE 4.2. FFmpeg's own test suite FATE has 2,895 tests that need no additional files. 2,885 were run on Xevyron OS and all of them pass, checked against the reference files of FFmpeg. The other ten were left out: nine compare text files with `sed`, one checks FFmpeg's source. The tests that need the collection of sample files (about 1 GB) were not run.

## VLC, GIMP and Firefox

VLC and GIMP do not run on Xevyron OS. Firefox does in part. Nothing of the three is included in the system.

What they need, and whether it is there:

| | VLC | GIMP | Firefox | Xevyron OS |
|---|---|---|---|---|
| C library, threads, sockets | yes | yes | yes | present, with the gaps above |
| C++ with exceptions and its library | yes | some | yes | present |
| Rust | no | no | yes | present, with a patched standard library |
| Thread-local variables | yes | yes | yes | present |
| Files in memory (`mmap`), changing protection (`mprotect`) | yes | yes | yes | present |
| Code generated while running | no | no | for fast scripts | present, with the permission `code` |
| Shared libraries or everything linked in | plugins | plug-ins are programs | large parts | only linked in |
| Local sockets that pass descriptors | no | no | between its processes | present |
| Toolkit | Qt, or none for the command line | GTK, GEGL, Cairo, Pango and about 20 more libraries | a connection to the window system | Qt and GTK are missing; the connection for Firefox is there |
| Decoders | FFmpeg and others | PNG, JPEG, TIFF and others | brings its own | FFmpeg for films and music, PNG, JPEG, BMP |
| Encryption | for https | no | brings its own | present, for clients |
| Several processor cores | useful | useful | nearly necessary | programs and threads use all of them |
| Size of the volume and number of files | some 100 MB | some 100 MB | some 100 MB | 1 GB in the image for QEMU, 32,768 files |

Even with all of that they would be compiled on another computer: their build needs Python, Meson or `mach`, CMake and several gigabytes of memory.

### The order that makes sense

Each step is useful by itself, and each can be tested.

1. **Small libraries in C** – done in version 0.7: zlib, libpng, libjpeg-turbo without assembly, FreeType. Not one line of their sources had to be changed, and their own tests pass.
2. **Kernel** – done in version 0.10: files in memory, `mprotect` with the rule that nothing is writable and executable at the same time, thread-local variables, local sockets that pass descriptors. Larger volumes are still to come; they are needed when the first of the large programs is there.
3. **C++** – done in version 0.11: `libunwind`, `libc++abi` and `libc++` from LLVM, without a change in their sources, and what they needed in the C library: wide characters, exact condition variables, files in memory, times of files.
4. **FFmpeg** – done in version 0.12, without a change in its sources, and with it the player Cinema. After it **VLC** without Qt is possible: its core `libvlc`, plugins linked in, an output module for sound (`/dev/audio`) and one for pictures (a window of `gui.h`). This is the nearest of the three.
5. **GLib, Cairo, Pango, GTK** with a back end for the window system: the way to **GIMP**. GTK expects one back end per system, a clear but large task.
6. **TLS** – done in version 0.13 with Mbed TLS. **Rust with a target for Xevyron OS** – done in version 0.14: the way to **Firefox**.

### From here to Firefox

The languages, the kernel, the engine for scripts, the layer over the system and the encryption are ready for it. These are parts of Firefox itself:

1. **SpiderMonkey**, its engine for scripts, as a program for the Terminal – done in version 0.15, see [below](#spidermonkey).
2. **NSPR**, the layer over the system – done in version 0.16, see [below](#nspr). **NSS**, the library for encryption and certificates – done in version 0.17, see [below](#nss).
3. **The large library**, which contains nearly everything else – done in version 0.18, see [below](#the-large-library). Firefox loads it as a shared one; here it is linked in.
4. **A connection to the window system**: windows, keys, mouse, clipboard, typefaces and dialogs for files – done in version 0.18. Pictures are drawn by the processor, because there is no 3D acceleration. Sound came in version 0.19.
5. **Larger volumes**, and several processes with permissions of their own.

Projects of this size need a team for years; it has been done on other young systems with smaller browsers first.

What makes these ports hard is not the window system but the hundred libraries below them. For this reason the C library, the package format and the permissions came first.

### SpiderMonkey

`js` is the program with which Mozilla tests its engine: it runs a script, without a page or a window. It has everything Firefox has for scripts: the interpreters, both compilers, WebAssembly with SIMD, workers, languages and time zones, dates with `Temporal`.

```powershell
python tools/mozilla.py --unpack firefox-153.9.0esr.source.tar.xz
python tools/mozilla.py
```

The archive comes from Mozilla's server; address and checksum are in `third_party/config/mozilla/version.txt`. `configure` and `mach` of Mozilla are not used, because they do not know this system. Their files `moz.build` are Python and are carried out as they are. Copy the program `js` to a stick or into an image and call it in the Terminal: `js file.js`. It needs memory: a machine with 1 GB is enough for small scripts.

What the port has shown, for others that generate code or manage memory themselves:

- **Memory is never writable and executable at once.** The engine knows this rule from other systems and changes the protection back and forth. Where a port has a switch for it, it belongs on.
- **Faults are part of the plan.** WebAssembly does not check addresses; it reserves 4 GB and more and lets the processor find out. The handler gets the registers in `ucontext_t` and changes the address at which it goes on.
- **Ask for AVX the right way.** The processor has it, the system does not keep its registers. `CPUID` says so in the bit `OSXSAVE`. The engine looked at it for AVX, but not for FMA.

Mozilla's own tests run inside Xevyron OS with `python tools/mozilla_tests.py`; the results are in `DEVELOPMENT_LOG.md`.

### NSPR

NSPR gives Firefox and NSS files, threads, locks, connections and other programs under names that are the same on every system.

```powershell
python tools/mozilla.py --nspr
python tools/mozilla_tests.py nspr
```

This makes the libraries `libnspr4.a`, `libplc4.a` and `libplds4.a` and 163 test programs. With `--debug` both work with NSPR's own assertions. What does not exist here:

| | |
|---|---|
| `PR_LoadLibrary` and what belongs to it | There are no shared libraries. It fails with an error; what is linked in can be registered with `PR_LoadStaticLibrary`. |
| `PR_SuspendAll` | Threads cannot be stopped from outside. The program ends with a message. |
| `PR_CreateProcess` | uses `posix_spawn`. The new program gets the descriptors that `PR_SetFDInheritable` or `PR_ProcessAttrSetInheritableFD` have named, no others. |
| Options of sockets | no size of segments |
| IPv6 | missing in the system |

### NSS

NSS makes the encrypted connections of Firefox, checks certificates, and keeps keys and passwords in a database.

```powershell
python tools/mozilla.py --nss
python tools/mozilla_tests.py nss
```

This makes 30 libraries and 73 programs, among them `certutil`, `pk12util`, `tstclnt` and `selfserv`. With `--debug` both work with NSS's own assertions. NSS describes its parts for the tool gyp, which is in Mozilla's archive; `tools/mozilla.py` reads these files with it.

NSS usually is a handful of shared libraries that load each other while the program runs. It can also be linked as a whole, and Mozilla does so for some systems. What a program then needs has to be known before:

| | |
|---|---|
| The encryption itself (`softoken`, `freebl`) | is part of each program |
| Mozilla's list of authorities (`nssckbi`) | is linked into the programs that ask for it and found under its usual name `libnssckbi.so` |
| Modules of others, for smart cards for example | cannot be loaded; adding one ends with an error |
| Mode for FIPS 140 | missing: it checks the files of its own libraries, and there are none |
| AVX, AVX2 | not used, because the system does not keep the registers. The processor's instructions for AES, SHA-256 and carry-less multiplication are used. |
| The database | is SQLite, which comes with NSS, without its extensions. It uses the locks on parts of files. |

### The large library

**Firefox opens its windows and shows the web, but it is not a finished browser here.** Protected films (DRM) do not work, and nobody but us has examined its [sandbox](#the-sandbox). So it is a program to try out, not one for passwords and accounts. It is not in the system. `mozilla_large.py pack` makes a package to install, in which it is called **Vulpes**, because Mozilla does not allow a changed Firefox to be called Firefox. Name, picture and settings are in `ports/vulpes`; the name comes from `app.conf` there and nowhere else. To web pages it says that it is Firefox. It also makes pictures of pages without a window:

```
firefox --headless --screenshot /home/page.png --window-size 1100,800 https://de.wikipedia.org/wiki/Betriebssystem
```

The state of 2026-12-27 with Firefox 153.9 ESR:

```powershell
python tools/mozilla_large.py describe
python tools/mozilla_large.py generate
python tools/mozilla_large.py check
python tools/mozilla_large.py rust
python tools/mozilla_large.py build
python tools/mozilla_large.py pack
```

`describe` reads Mozilla's descriptions with Mozilla's own reader and our answers to the questions of `configure`. `generate` runs the scripts that make sources: 748 descriptions of interfaces in XPIDL, 250 in IPDL, those in WebIDL, and some 450 other jobs. It needs the program `cbindgen`, which makes 46 headers for C++ from sources in Rust and is not in Mozilla's archive: `cargo install cbindgen --version 0.29.4 --locked`. `check` lets the compiler read every file without making anything, `rust` does the same with the packages in Rust. `build` compiles all of it and links it to `firefox/large/dist/bin/firefox` in the folder for build products (`python build.py` has to come first, because the C library and FFmpeg are taken from there); with `--only-link` it takes what is there. `pack` lets Mozilla's own packer put pages, scripts, settings and texts (English) into two files `omni.ja`, and makes `firefox/large/dist/firefox`: 16 files, 223 MB. The same files are in the package `firefox/large/dist/Vulpes.xvapp`, with a picture and the licences. With one small page Firefox and its helpers use about 510 MB of memory; the checks also pass in a machine with 768 MB. Itself and a new profile take about 260 MB on the drive. `python tools/test.py firefox` tries it in the system: its options, a picture of a page, and `tools/firefox.html`, a page that checks scripts, WebAssembly, workers, databases, pictures, sounds and films from inside. `python tools/test.py firefox_windows` operates it in the desktop with mouse and keyboard. `python tools/test.py firefox_dragging` drags files, text and pictures between a page, the Finder, the Text Editor and the desktop. `python tools/test.py firefox_printing` makes PDF files of a page and reads them. `python tools/test.py firefox_printer` prints on two printers that the test plays, and on one that refuses. `python tools/test.py firefox_webgl` draws in three dimensions and looks at the points of the picture. `python tools/test.py firefox_sound` records what the sound card gets while a page plays sounds and a film, and examines the recording. `python tools/test.py firefox_films` plays H.264 whole, in the pieces that streaming sites send, and damaged. `python tools/test.py firefox_package` installs the package with a double click and looks at its rights.

| | right | of | what stops the others |
|---|---|---|---|
| C, C++ and assembler | 2,969 | 2,969 | |
| Packages in Rust | 566 | 566 | |
| Names when linking | all | | none is missing, none is there twice |

A file here is what the compiler gets at once, often 16 sources; the library itself is 2,769 files from 9,217 sources, the others are the program around it and the decoders. The first count was 1,932 of 2,734 files and 478 of 569 packages.

What the system does in its own way:

- **Processes.** Firefox starts its other processes with `posix_spawn` (`process_util_xevyron.cc`). No signal says that one of them has ended; while Firefox expects that, a thread looks 20 times in a second.
- **Memory for two processes** is made with `memfd_create`. A process that may only read gets a descriptor from `fcntl(fd, F_DUPFD_RDONLY, 0)`, a command that only this system has. There are no seals.
- **HTTP/3** sends and receives one packet at a time and does not see marks for congestion (ECN), because sockets here do not have these options.
- **Shaders** are not optimized while building: WebRender draws with the processor, and there is no 3D acceleration that would use them.
- **The lock for several processes** (`CrossProcessMutex`) is left out, as on NetBSD and OpenBSD.
- **The connection to the system**, `widget/xevyron`, is written for this system: 3,700 lines (for comparison: Android 11,800, GTK 51,500). With `--headless` Mozilla's `widget/headless` does its work instead.
  - *Windows* come from `<xevyron/window.h>`. WebRender draws with the processor into memory that the desktop reads too; only what has changed is drawn and shown. Firefox draws its own title bar and leaves room for the three buttons of the desktop. Menus, lists and hints are popups: they belong to their window and can stand out over its edge.
  - *Keys* carry the letter of the layout that the user has chosen, also with AltGr and dead keys. A shortcut looks at the letter and not at the place of the key.
  - *The clipboard* is the one of the system, for text. Formatted text stays inside Firefox, and pictures cannot be copied.
  - *Dragging* works inside Firefox: in pages, tabs from one place to another and out of the window. Files and text can be dropped on pages from other programs. Pictures, selected text and links of a page can be dragged to other programs: a picture is saved first and then handed over (`Delivery.cpp`), under the name that the page gives it, without signs that mean something. The file lies in a folder of its own until the other program takes it; what is left there is removed when Firefox ends. Of a dragged file a page learns only that it is one, until it is dropped.
  - *Files* are chosen with `/apps/choose`, a program that asks with the usual dialog and writes the answer to its standard output. It takes several files where the page allows it, and shows the kinds of files that the page wants; the user can always switch to all files. What a page says about kinds goes into it without line breaks and other signs that mean something there. It accepts nothing in its first half second, because a page could make the user click just there. *Colors* are chosen with the same program, among those the page offers or any other; the page hears of the choice once, at the end.
  - *When the desktop ends*, all windows are gone, and Firefox ends too.
  - *Printing* makes PDF files, and sends them to printers of the network. The dialog with its preview is Firefox's; `Printing.cpp` says where the output goes and which printers there are. For both it starts the program `print` of the system: `print -t` lists the printers, with `-p` also the papers of one, and `print -p PRINTER -j TITLE … FILE` sends a document. Printers that do not take PDF are left out. If a printer refuses, a message says so. As a file, a document gets its name when it is complete, so there is never half a one; if it cannot be written, a message says so. Vulpes shows PDF files, but no other program of the system does.
- **Typefaces.** The system has its own in a format that nobody else reads, so `tools/truefont.py` writes them as TrueType files, and Firefox brings these along in its folder `fonts`: Xevyron Sans in five weights and Xevyron Mono in two. For everything these do not have there are 56 files of **Noto**, 50 MB, which are not in this repository: `python tools/typefaces.py fetch` takes them from GitHub, with the checksums in `third_party/config/typefaces/files.txt`. Without them Firefox works as well, with boxes. It also looks in `/sys/fonts` and in the folder `fonts` of the profile. `gfxXevyronPlatform` and the list of typefaces that Android uses do the rest with FreeType, HarfBuzz and Skia from Mozilla's source, without hinting. There is no fontconfig: `serif` means Noto Serif, `monospace` Xevyron Mono, and all other general names mean Xevyron Sans. A letter that these do not have is looked up in a table of writing systems in `gfxXevyronPlatform`, and only then in every typeface. Chinese characters look different from country to country, so the language of the page decides between five versions; without one it is the Japanese. The emoji are Twemoji, from Mozilla's source. Only Noto Serif has real italics; elsewhere they are the upright letters, slanted. Arabic is the only other writing system with a version for `serif`. The group `firefox_letters` compares the width of words in 26 writing systems with what the files say.

- **One program.** Firefox loads its large library, and that one loads the decoders of FFmpeg, by name. Here both are in the program: the start calls the library directly, and the decoders are one object whose names nobody else sees, which announces itself to NSPR as the two libraries that Firefox asks for. The FFmpeg of Cinema is a second object of this kind, under the name `libavcodec.so.63`, for which Firefox looks on Linux. NSS and its list of certificate authorities are linked in as well. Left out are `clearkey` and OpenH264 (they need a process with a plugin), the models for artificial intelligence (`llama.cpp`) and the program `pingsender`.
- **Its other processes** are the same program with `-contentproc`.
- **Memory and time of its processes** come from `getprusage`, a function that only this system has. There is nothing about single threads.
- **A second start** hands what it was started with to the browser that is running, through a local socket (`nsXevyronRemote.cpp`), and ends.
- **Its data** are in the folder of the application (`APP_DATA`), so they go when it is removed, and it also works without the permission `files`. Started as a plain program it uses `~/.xevyron` and `~/.cache`.
- **Opening a file with another program** works only if a file `.mailcap` names it.
- **Its scripts take the system for Linux.** Many of them ask on which system they are and know three answers. What GNOME does there (the standard browser, entries in menus) is left out.
- **Is there a network?** On other systems a message says when a cable has been pulled out. Here Firefox looks with `getifaddrs` every three seconds.
- **Films and sounds** are decoded in a process of their own, as elsewhere: VP8, VP9, AV1, Opus, Vorbis, AAC, MP3, FLAC, WAV and H.264. For H.264 Firefox has no decoder of its own; it uses the FFmpeg of Cinema, version 9.1 from `third_party/ffmpeg`, as it uses the FFmpeg of the system on Linux. H.264 with AAC, VP8, VP9 with Opus, and WAV are played in tests, for the others Firefox says that it can. A film with 1920 × 1080 points and 25 pictures per second was decoded in QEMU on four virtual cores without leaving out a picture; about 22 of the 25 reached the page. There is no HEVC, which is switched off in this FFmpeg, and no protected films (DRM).
- **Sound** goes to `/dev/audio` through `cubeb_xevyron.c`, an output for Mozilla's own library for sound. Each sound of a page is a writer of its own, and the driver mixes them. Everything is converted to 48,000 frames in two channels. About 0.1 seconds are handed over in advance. Firefox learns what has been heard, so pictures keep pace with the sound. If there is no sound card, films play without sound. Recording comes from `/dev/microphone`; it is switched on by the first `read()` and off with the last `close()`. If the sound of a film begins more than about 0.4 seconds after its pictures, Firefox loses the first 0.2 seconds of it. That lies in its own `AudioSink.cpp`, which is unchanged here.
- **Code for pages** is written first and made executable afterwards, also in the processes for pages, where Firefox usually wants both at once. OpenBSD has the same switch.
- **WebGL** needs OpenGL ES, and the system has neither that nor a driver for a graphics card. `gfx/xgl` is an implementation of our own for the processor, 5,600 lines: OpenGL ES 3.0 with the extensions that WebGL offers. The language of shaders is read by the compiler of Mesa, which Mozilla's source contains to optimize its own shaders; `Shader.cpp` makes a list of simple commands out of its result, and `Exec.cpp` carries them out for sixteen points at a time with SSE. `Raster.cpp` divides the picture into tiles, which all cores fill together. Edges are smoothed with four samples. Compressed textures (S3TC, ETC2, EAC) are unpacked when they arrive.
  - *Tests.* `python tools/webgl_conformance.py` runs the official ones of Khronos, which come with Mozilla's source, in several machines at once. **3,768 of 3,815 tests pass, with 1,018,015,722 single checks.** 47 are wrong. 41 of them Mozilla itself lists as failing or leaves out on every system: 26 with pictures of ten bits for each color, 6 that want 16 GB of memory for WebAssembly, and 9 others. Two more it lists for some systems only. In one of these, `preservedrawingbuffer-leak`, a drawing area of ours was given up to save memory. The last four are not on that list: `negativeshaderapi`, `negativestateapi` and `negativetextureapi` get another error than they want, or none, and `shaderstatequery` gets wrong answers to two questions about shaders. These answers come from Mozilla's code (`ClientWebGLContext.cpp`), before `gfx/xgl` is asked.
  - *Memory.* Pictures may use half of the memory of the computer and leave an eighth of it free. Above a quarter, or when less than a third is free, a new picture makes Firefox give up those that nobody has used for longest. Without this a page could end the whole browser. `AvailableMemoryWatcherXevyron.cpp` does the same for everything else: Mozilla has such a watcher for Windows, macOS and Linux only, and without one Firefox collects its garbage as if there were always enough.
  - *Speed.* Measured in QEMU on four virtual cores with a turning ring that has a picture on it and is lit for each point: 60 pictures per second with 1,600 triangles at 640 × 480, 45 with smooth edges; with 40,000 triangles and smooth edges 36 at 640 × 480 and 20 at 1280 × 720. So models and simple scenes are fine, and large games are not.
- **Calls** (WebRTC) use Mozilla's copy of libwebrtc. Its lists of files were made by a program for certain systems, so `mozilla_large.py` reads them as if this were OpenBSD, which is nearest.
  - *Who does what.* Only the process for sockets reaches the network. The process of the page codes sound and pictures, and it opens the microphone itself. The main process asks the user, but the system cannot tell a page that was allowed from one that was not: a process for pages that a stranger has taken over could listen. The orange sign in the menu bar would show it. The camera is different: only the main process can open it, and it hands the pictures to the pages that the user has allowed.
  - *Addresses.* A page gets a random name like `a1b2….local` instead of the address in the own network, and the other end asks for it by multicast (mDNS). This needed groups in the kernel's network. A page that was allowed to use the camera or the microphone does get the address; that is a rule of Mozilla's, and it makes calls more reliable.
  - *The camera.* `video_capture_xevyron.cc` connects libwebrtc with `<sys/camera.h>`. It offers what the camera offers, and looks every second whether one has been plugged in or pulled out. The question for the permission already shows the picture of the camera, but only to the user.
  - *Left out* are sharing the screen or a window, and `usrsctp`, the older of the two libraries for data channels.
  - *Tests.* `firefox_calls` calls itself inside of one page; `firefox_call_two` lets two virtual machines call each other, and `firefox_asks` answers the question for the microphone. `firefox_camera` does the same for a camera at USB, reads its pictures in the page and pulls it out. One of the two machines in `firefox_call_two` has such a camera too; the other cameras are made up by Firefox. The one at USB is played by `tools/camera.py`. The virtual microphone hears silence. No service in the web was tried, and no way through a router (TURN).
- **Left out** are updates, Mozilla's experiments (Normandy), reports about crashes and its use, and help for blind people. The settings of Vulpes (`ports/vulpes/prefs.js`) switch off reports to Mozilla about the browser and its use, studies, settings changed from afar, updates and sold advertisements. What Firefox asks computers of Mozilla for by itself was recorded in its first minute, and this is left: lists of withdrawn certificates and dangerous extensions, the list of experiments that one can switch on oneself in the settings under Labs, the country, whether there is a way out into the network, the service for messages from pages, and extensions.
- **The first start with a new profile** keeps the drive busy for about half a minute in QEMU, because Firefox makes its databases with many small writes that it wants confirmed. After that it is quiet.

### The sandbox

The scripts of pages run in processes of their own. If a page finds a mistake in Firefox and takes over such a process, the kernel decides what it can do then. Firefox says what each process is denied when it starts it (`GeckoChildProcessHost.cpp`), and nothing gives that back:

| Process | May | Is denied |
|---|---|---|
| The first one: windows, files, profile | what the user has allowed the application | `system`, and what the user has taken away |
| Pages | play and record sound, compile scripts | network, the camera, all files, starting programs, `system`, and reaching any other program |
| Pages from the drive of the user (`file://`) | the same, and read and write files as the first one | network, the camera, starting programs, `system` |
| Connections | use the network, and the folder of the application | files of the user, sound, the microphone, the camera, code, starting programs, `system` |
| Decoding films and sounds, helpers | calculate | everything that pages are denied, and sound, the microphone and code |

"Reaching any other program" is `XEV_DENY_OUTSIDE`: no messages to other programs, no list of them, no local sockets by name, no file except those of its own program and the typefaces, and these only to read. What such a process needs, a font, a file for upload, a picture on the screen, it gets from the first process as an open descriptor or as shared memory. `ps -d` shows what each process is denied.

Limits: the first process checks what the others ask of it, and that is Mozilla's code; a mistake there is not caught by this. A process for pages holds pages of one site, but the kernel has no protection against reading memory through the timing of the processor beyond what the compiler of scripts does. Programs of this system are not at random addresses yet. Nobody but us has examined it.

What has to be done, in this order:

1. **Cameras and printers** of real makes: so far only programs have played them.
