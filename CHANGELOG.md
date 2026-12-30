# Changelog

## 0.29 (2026-12-30)

Cameras at USB, for photographs in the shell and for calls in Vulpes, the browser made from the source of Firefox. This was tested with cameras that a program on the test computer plays and with a strict model of the USB controller, **not with a real one yet**. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **Cameras** that follow the standard UVC, as nearly all webcams do, also those in notebooks: with pictures as JPEG, YUY2 or NV12. `photo FILE.jpg` in the shell takes a photograph, `photo -l` lists the cameras and what they can do. Several programs can look at the same time, if they want the same size.
- **The permission `camera`** for applications. While a camera is on, the menu bar shows a green sign, which no program can hide, and System Settings names the cameras on the page Sound.
- **The camera in Vulpes**, for calls and other pages. Vulpes asks the user first, and a process that shows pages cannot reach the camera by itself.
- **Transfers at fixed times** (isochronous) in the driver for USB, and `<sys/camera.h>` for programs in C and C++.

Cameras that only send H.264 are not supported, and brightness or focus cannot be changed.

### Fixed

- **A printer that did not answer in time** was taken by Vulpes for one with black ink and A4 only. It is asked up to three times now.

Programs made for older versions run unchanged. The new version of the package Vulpes needs this version of the system.

## 0.28 (2026-12-30)

Printers in the network, for the shell and for Vulpes, the browser made from the source of Firefox. This was tested with printers that a program on the test computer plays, **not with a real one yet**. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **Printing on paper.** `print` finds the printers of the network by itself and needs no drivers: printers that know AirPrint or IPP Everywhere take whole documents. `print` alone lists them, `print FILE` sends a PDF, a JPEG or a text, with a number of copies, on both sides, without color or on another paper, if the printer can do it. Texts may contain the letters of Western Europe.
- **Printers in the dialog of Vulpes**, beside "Save to PDF": with the papers, colors and sides that each of them offers. If a printer does not take a page, Vulpes says so.

There are no printers at USB, none that want a password or an encrypted connection, and none that need a driver of their own. The other applications do not print yet.

### Fixed

- **`scanf` read "210x297" as one hexadecimal number.** A `0` before an `x` in the middle of a number was taken for the beginning of one. Programs that contain the C library have to be linked again.

Programs made for older versions run unchanged. The new version of the package Vulpes needs this version of the system.

## 0.27 (2026-12-30)

The microphone, and calls in Vulpes, the browser made from the source of Firefox. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **The microphone** of Intel HD Audio: one that is plugged in, or the one that is built in. Programs read `/dev/microphone`; applications need the new permission `microphone`. While anybody listens, the menu bar shows an orange sign, which no program can hide. `record FILE.wav` in the shell records. System Settings has a switch for each application.
- **Calls in Vulpes** (WebRTC): sound and pictures between two browsers, encrypted from one end to the other, and data channels for texts and files. Pages can ask for the microphone, and Vulpes asks the user first. There is **no camera**: the system has no driver for one, so in a call one can be heard and can see the others.
- **Multicast** for sockets: joining and leaving groups, IGMP version 2, the time to live and the type of service, and several sockets at one port (`SO_REUSEPORT`). Two computers in the same network find each other this way without telling their addresses to a page.
- In the C library: `<endian.h>`, `IP_TOS` to `IP_DROP_MEMBERSHIP`, `IN_MULTICAST`, `in6addr_any` and `in6addr_loopback`; `struct timeval` is known after `<sys/types.h>`, and that after `<stdlib.h>`, as in other systems.

Programs made for older versions run unchanged. The new version of the package Vulpes needs this version of the system.

## 0.26 (2026-12-29)

WebGL in Vulpes, the browser made from the source of Firefox: pages can draw in three dimensions. No graphics card is used, the processor does all of it. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **WebGL 1 and 2 in Vulpes**, with an implementation of OpenGL ES 3 of our own. 3,768 of 3,815 of the official conformance tests pass; what is wrong in the others is in [docs/PORTING.md](docs/PORTING.md). Simple scenes run smoothly, large games do not.
- **A limit for its memory.** Without a graphics card pictures lie in the memory that all programs share. When there is too little left, the picture that nobody has used for longest is given up, and the page hears of it.
- **Vulpes tidies up in time.** It now watches how much memory is free: below a quarter it throws away what it can make again, below a tenth it also gives up tabs in the background. Before, it grew until a program ended.
- `sysconf(_SC_AVPHYS_PAGES)` in the C library: how much memory is free.

Programs made for older versions run unchanged.

## 0.25 (2026-12-28)

Printing in Vulpes, the browser made from the source of Firefox, into PDF files. The system knows no printers. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **Printing in Vulpes:** `Ctrl+P`, or a page itself, opens Firefox's dialog with its preview, page range, paper, orientation, margins and scale. The result is a PDF file, whose text can be selected and searched. The paper is A4 until another one is chosen.

### Fixed

- **A full `/tmp` stopped the computer.** Files there could take all of the memory; then no program could start any more, not even the one to delete them. A sixteenth of the memory, at most 32 MB, now stays free of them.
- **A full drive went unnoticed.** `cat file > copy` ended without a mistake although the copy was not complete, and so did every program that writes to its standard output. They now say so and end with 1.

Programs made for older versions run unchanged. Those that contain the C library have to be linked again to notice a full drive.

## 0.24 (2026-12-28)

Dragging between programs: text as well as files, and also to and from programs that draw everything themselves, above all Vulpes, the browser made from the source of Firefox. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **Dragging text.** Selected text in the Text Editor and in Studio can be dragged to another place, with `Ctrl` as a copy, and to other programs. Every text field takes it where the pointer is. In the Terminal it is typed, and nothing starts before `Enter`.
- **Vulpes and the other programs.** Files from the Finder can be dropped on pages, and text too. Pictures of a page can be dragged into the Finder, onto the desktop or to another program, and selected text and links into every field for text. A picture is saved completely before the other program gets it.
- **`<xevyron/window.h>`** has the same for programs that draw everything themselves: `XW_ENTER`, `XW_CARRY` and `XW_DROP` for what comes, `xw_carry` and `xw_give` for what goes. For programs with the toolkit there are `app_drag_text` and `dropped`.

### Changed

- A program without the permission for files cannot start a drag with a file of the user any more. Before, it could name one that it was not allowed to read, and the Finder would have moved it. It learns the name of a file that is dragged over it only when the file is dropped.
- A click into selected text in the Text Editor and in Studio sets the cursor when the button is let go, because it could also be the beginning of a drag.

### Fixed

- A window that a file had been dragged over and away from was not told that the file had left.

Programs made for older versions run unchanged.

## 0.23 (2026-12-28)

Choosing several files, kinds of files, and colors: for programs of the system, for scripts, and for Vulpes, the browser made from the source of Firefox. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **Several files at once** in the dialog for files: `Ctrl` adds one or takes it away, `Shift` takes all in between, `Ctrl+A` every file of the folder. For programs `FILE_MANY`, for scripts `/apps/choose many`.
- **Kinds of files** in the same dialog, with a menu to switch between them. A name under which something is saved gets the ending of the new kind. For programs `ui_file_kinds`.
- **A dialog for colors**, with a field, a strip, colors to pick, and a place to type `#rrggbb`. For programs `ui_colordialog` and `ui_colors`, for scripts `/apps/choose color`.
- **In Vulpes** pages can ask for several files, for kinds of files, and for a color; "Save Page As" offers the page, only its text, or everything that belongs to it.

### Fixed

- A choice from a menu that a dialog had opened was thrown away. No program had such a menu so far.
- In Vulpes a key that was let go while a dialog was open did nothing the next time: after "Save Page As" with `Ctrl+S`, the second `Ctrl+S` had no effect.

Programs made for older versions run unchanged, and `/apps/choose` answers them as before.

## 0.22 (2026-12-27)

Letters from most of the world: in the system Greek and Cyrillic, in Vulpes, the browser made from the source of Firefox, 26 writing systems and emoji. Vulpes is still **not a finished browser**, has to be built from Mozilla's source and is not part of the system.

### Added

- **Greek, Cyrillic, Romanian and Vietnamese letters** in all seven faces of the system: in names of files, in the Text Editor, in the Terminal, everywhere.
- **Typefaces for 26 writing systems in Vulpes**, from Arabic to Tibetan, with letters that join and change as they should; one with serifs and real italics; Chinese characters as the language of the page writes them; and emoji in color. The package grows from 223 to 275 MB.
- **`python tools/typefaces.py fetch`** downloads these typefaces, 56 files of Noto, and compares their checksums. They are not in the repository.
- **`python tools/test.py letters`** and **`firefox_letters`** check all this.

### Changed

- Pages that ask for no typeface, or for one with serifs, appear in Noto Serif in Vulpes, as such pages do in other browsers.

### Fixed

- `ls` made uneven columns when a name had an umlaut or another letter of several bytes.
- The notice in the package of Vulpes named a typeface that is not in it, and not those that are.

There is no way yet to type anything but Latin letters, except by inserting it. Programs made for older versions run unchanged.

## 0.21 (2026-12-27)

Firefox becomes an application like any other, with a name, a picture and limited rights, and its pages are locked in. It is still **not a finished browser here**: letters of many writing systems are missing, and nobody but us has examined the sandbox. It has to be built from Mozilla's source and is not part of the system.

### Added

- **Vulpes**, a package made from the source of Firefox. It has a name of its own because Mozilla does not allow a changed Firefox to be called Firefox. It keeps its data in the folder of the application, and a second start opens its page in the browser that is running. A double click on a **PDF file** opens it there, the first program here that shows them; `.html` files still open in the Web Viewer. `python tools/mozilla_large.py pack` makes it.
- **A sandbox** around the processes for pages: they reach no file, no network and no other program, only what the first process hands them. [docs/PORTING.md](docs/PORTING.md#the-sandbox) says what each process may do and where the limits are.
- **`XEV_DENY_OUTSIDE`** and `posix_spawnattr_setdeny_np` in `<spawn.h>`: every program can take rights away from the parts it starts.
- **`ps -d`** shows what each process is denied.
- **`python tools/test.py confined`** and **`firefox_package`** check all this.

### Changed

- An application without the permission `files` can see that the folder above its own exists, as programs do that make their folders step by step. What else is in it stays hidden.
- A program that is denied something may now end the programs it has started itself, and still no others.

### Fixed

- Without the permission `files`, an application could not make folders inside its own step by step; the storage of pages in Vulpes needs that.
- With five permissions, the texts in the window that installs a package lay over each other.
- Windows of Firefox with the usual title bar were 40 points too low, so the last line in some of them was cut off.

Programs made for older versions run unchanged.

## 0.20 (2026-12-27)

Firefox plays H.264, the format of most films on the web. It is still **not a finished browser here**: a sandbox is missing, and letters of many writing systems. It is not part of the system and in no package. Apart from its version number the system itself is the same as in 0.19.

### Added

- **H.264 for Firefox** with the FFmpeg that Cinema uses: whole films and the pieces that streaming sites send, also when the size changes in the middle. `python tools/mozilla_large.py build` links it in; `python build.py` has to run before. HEVC and protected films (DRM) are not possible.
- **`python tools/test.py firefox_films`** plays such films, jumps to places in them, plays three at once and damaged ones, and compares colors.

### Fixed

- **Short gaps in the sound of Firefox** when the computer under the virtual machine was busy. Firefox asks for a reserve of 100 ms and got 43; now it gets all of it. After stopping, a sound can be heard for up to 164 ms instead of 107.

Programs made for older versions run unchanged.

## 0.19 (2026-12-27)

Firefox can be heard. It is still **not a finished browser here**: H.264 and a sandbox are missing. It is not part of the system and in no package. Apart from its version number the system itself is the same as in 0.18.

### Added

- **Sound for Firefox** through `/dev/audio`, in the patch for Mozilla's source: sounds and films in pages, sounds that scripts make, several at once, in any rate and with any number of channels, with volume, stopping and going on. [docs/PORTING.md](docs/PORTING.md#the-large-library) has the details.
- **`python tools/test.py firefox_sound`** records the sound card of QEMU while a page plays, and checks pitch, volume, length, left and right in the recording. It also starts Firefox in a computer without a sound card.

### Fixed

- **A page that asked Firefox for cameras and microphones** never got an answer. It gets an empty list now.

Programs made for older versions run unchanged.

## 0.18 (2026-12-27)

Firefox opens its windows on Xevyron OS and shows the web. **It is not a finished browser here**: it has no sound, no H.264 and no sandbox, and letters of many writing systems are missing. It is not part of the system and in no package; it is built from Mozilla's source on another computer. [docs/PORTING.md](docs/PORTING.md#the-large-library) says what works and what is missing.

### Added

- **`python tools/mozilla_large.py`** builds Firefox 153.9 ESR: it reads how the large library is made, runs the scripts that make parts of it, compiles all 2,956 files in C and C++ and all 566 packages in Rust, links them to one program of 184 MB, and with `pack` puts its pages, scripts and settings beside it. It needs `cbindgen`.
- **`widget/xevyron`** in the patch for Mozilla's source connects Firefox to the system: windows, menus, hints, mouse and keyboard with all layouts, the clipboard, dragging inside of Firefox, and the dialog for files. `gfxXevyronPlatform` gives it typefaces.
- **`<xevyron/window.h>`**: windows for programs that draw every pixel themselves, such as games and ports. It goes together with POSIX and C++, see [docs/API.md](docs/API.md#windows-for-programs-that-draw-themselves).
- **`/apps/choose [open|save|folder] [PATH] [TITLE]`** asks for a file and writes the answer to its standard output, for scripts and for programs without the toolkit.
- **`python tools/truefont.py FOLDER`** writes the typefaces of the system as TrueType files, for programs from elsewhere: Xevyron Sans and Xevyron Mono.
- **For programs:** `<pwd.h>`, `<grp.h>`, `<net/if.h>`, `<sys/errno.h>` and `<dlfcn.h>` (whose functions fail, there are no shared libraries); `pipe2`, `gettid`, `strptime`, `timeradd` and its like, `struct sockaddr_in6`, `program_invocation_name`; `fcntl(fd, F_DUPFD_RDONLY, 0)`, a new descriptor for the same contents that can only read; `getprusage`, the time and memory of another process; `<ifaddrs.h>` with `getifaddrs`, the addresses of the network cards; `CLOCK_BOOTTIME`; and `ui_filedialog` can ask for a folder.

### Changed

- **The disk image for QEMU has 1 GB** instead of 256 MB. `python build.py` copies an image that is smaller into a new one, with all accounts, files, rights and times, compares everything, and keeps the old one as `xevyron-before-1024MB.img`. An image with damage is left as it is, and a larger one keeps its size. Before, another size in `tools/mkimage.py` would have replaced the image and deleted what was in it.
- **`python tools/mozilla.py --unpack`** now unpacks what the library needs too: about 200,000 files with 2.3 GB.

### Fixed

- **The picture of a minimised window in the Dock** stayed empty until the Dock was drawn again for another reason, for example when the pointer moved over it.
- **`setvbuf` had no effect on `printf`:** what a program wrote to a file or a pipe waited until 4,096 bytes had come together, also when it had asked for line by line.
- **`tools/xevrust.py` and `tools/mozilla.py`:** after a change of the standard library, or of a package that comes with Mozilla's source, cargo used what it had made before. It makes the packages again now, also with a newer cargo, which keeps its notes elsewhere.

Programs made for older versions run unchanged.

## 0.17 (2026-12-26)

NSS, the library with which Firefox encrypts connections, checks certificates and keeps passwords, works on Xevyron OS. **Firefox itself still does not run**; [docs/PORTING.md](docs/PORTING.md) says what is still between here and Firefox. NSS is not part of the system: it is built from Mozilla's source.

### Added

- **`python tools/mozilla.py --nss`** builds NSS of Firefox 153.9 ESR as 30 libraries and 73 programs, and **`python tools/mozilla_tests.py nss`** runs its tests inside Xevyron OS.
- **Locks on parts of a file:** `fcntl` with `F_SETLK`, `F_SETLKW` and `F_GETLK`, also between programs. Databases such as SQLite need them.
- **Regular expressions** for programs in C: `<regex.h>` with `regcomp` and `regexec`
- `<syslog.h>`, whose lines appear in `dmesg`, `fchdir`, `<alloca.h>` and `<memory.h>`

### Changed

- **Programs that ask for memory get it faster.** Pages that have just become free are used again first. In a virtual machine this was 32 times as fast in a test that takes and gives back 1 MB again and again, and pauses of up to 0.15 s with eight programs at once are gone.
- **Asking for the time does not wait for other programs any more.** With eight programs at once it is seven times as fast.

### Fixed

- `PR_LoadLibrary` of NSPR gave back something for a library that does not exist, instead of an error.

Programs made for older versions run unchanged.

## 0.16 (2026-12-26)

NSPR, the layer between Firefox and the system it runs on, works on Xevyron OS: files, threads, locks, connections, starting programs. **Firefox itself still does not run**; [docs/PORTING.md](docs/PORTING.md) says what is still between here and Firefox. NSPR is not part of the system either: it is built from Mozilla's source.

### Added

- **`python tools/mozilla.py --nspr`** builds NSPR 4 of Firefox 153.9 ESR as libraries, and **`python tools/mozilla_tests.py nspr`** runs its own tests inside Xevyron OS.
- **Locks on files:** `flock`, also between programs
- **Semaphores between programs:** `sem_open` with a name, `sem_init` for shared memory and for files that several programs have in memory. Waiting for such an address (`futex`) works across programs.
- **Descriptors can be marked for the next program** with `fcntl(fd, F_SETFD, 0)`. Without the mark nothing changes: a program is handed only what it is given.
- `O_SYNC`, `ioctl(FIONREAD)`, `SO_LINGER`, `F_DUPFD_CLOEXEC`, `uname`, `gethostbyaddr`, `getnameinfo`, `getprotobyname`, `getprotobynumber` and `AI_CANONNAME`

### Changed

- A program can have 1,024 files open instead of 256; `FD_SETSIZE` is 1,024 as well.
- The name of the computer itself leads to 127.0.0.1, and so does a connection to 0.0.0.0. Before, the first was asked of the name server, and the second was refused.
- `fcntl(fd, F_GETFD)` says how it is: every new descriptor has `FD_CLOEXEC`.

### Fixed

- Cinema often left out the third picture of a film, because the sound card takes its first pieces all at once and the clock of the film jumped ahead.

Programs made for older versions run unchanged.

## 0.15 (2026-12-26)

SpiderMonkey, the engine for scripts in Firefox, runs on Xevyron OS as a program for the Terminal, with its compilers for JavaScript and WebAssembly. **Firefox itself does not run yet**, and neither do VLC and GIMP; [docs/PORTING.md](docs/PORTING.md) says what is still between here and Firefox. The engine is not part of the system and not in a package: it is built from Mozilla's source with a tool of its own.

### Added

- **`tools/mozilla.py`** builds the program `js` from the source archive of Firefox 153.9 ESR, and **`tools/mozilla_tests.py`** runs Mozilla's own tests of it inside Xevyron OS.
- **Programs can handle their own faults:** `sigaction` for `SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE` and `SIGTRAP`, `sigaltstack`, `pthread_sigmask`, and the registers in `<ucontext.h>`. Signals from other programs are still missing.
- For programs in C: `<malloc.h>` with `malloc_usable_size` and `memalign`, `<sys/resource.h>`, `tzset` with `tzname`, `timezone` and `daylight`, and `tm_zone`

### Changed

- **Large programs start at once.** From 4 MB on they are not read as a whole any more; only the pages they use are, and all that run the same one share them. A program of 34 MB started in 440 ms before and in 3 ms now. Its file cannot be written while it runs (`ETXTBSY`), but deleted or replaced.
- **Threads and programs that hand each other small pieces of work are up to 15 times faster**, because a processor core looks for more work for a moment before it sleeps. A letter through a pipe and back takes 4 µs instead of 55, in a virtual machine.
- A program can have thousands of pieces of memory without getting slow, and 2,048 threads instead of 256.
- `calloc` takes memory only for what is used, also for large blocks.
- What a program ends with after a fault follows the usual numbers: 132 for an unknown instruction, 136 for a division by zero, 139 for memory that is not its own.
- `strftime` with `%Z` knows the names of summer time for the zones that are called by name, such as `CET`.

### Fixed

- `xcc` ended with a segmentation fault for an expression of many thousand parts. It says now that this is too much.

Programs made for older versions run unchanged.

## 0.14 (2026-12-24)

Rust. Programs in Rust can be made for Xevyron OS, with the whole standard library and with cargo. This was the last of the six steps that prepare VLC, GIMP and Firefox. **None of the three runs yet**; [docs/PORTING.md](docs/PORTING.md) says what is still between here and Firefox.

### Added

- **`tools/xevrust.py`**, rustc and cargo for Xevyron OS on another computer: `python tools/xevrust.py -o hello hello.rs` or `python tools/xevrust.py cargo build --release`. Packages may contain C and C++.
- The standard library of Rust 1.103 (a nightly version) for Xevyron OS: files, processes, threads, connections, local sockets, time, and panics that unwind and show the way there. The changes it needed are one patch in `third_party/config/rust`.
- For programs in C: semaphores (`<semaphore.h>`), `posix_spawn_file_actions_addchdir`, `getsockname`, `getpeername`, `MSG_PEEK`, `SO_ERROR`, `SO_TYPE`, `SO_SNDTIMEO`, `arc4random_buf`, `arc4random_uniform`

### Changed

- `connect` on a socket with `O_NONBLOCK` returns at once with `EINPROGRESS`; `poll` tells when it is done.
- `pread` and `pwrite` are calls of the system now and leave the position of the file alone, also when several threads use one descriptor.
- `bind` refuses an address that the computer does not have.
- `poll` reports `POLLNVAL` for a descriptor that is not open and passes over negative ones.
- The tests also run with QEMU 11.2 for Windows, which comes without the file for the settings of the firmware.

### Fixed

- **Security: any program could end any other**, also those of the system and of other users, even an application without a single permission. It made a terminal of its own, named the other program as the one in front of it, and closed the terminal. All versions before this one are affected. Now a program can only name what it could end anyway.
- **On computers with an AMD processor programs did not start** under hardware virtualization: the first one ended with a fault of the kernel. All versions before this one are affected, and most likely real computers with these processors as well.
- Waiting for a time centuries away (`pthread_cond_timedwait` and others) ended at once instead of waiting.
- `select` reports a descriptor that is not open as an error instead of as ready.

Programs made for older versions run unchanged.

## 0.13 (2026-12-24)

Encrypted connections. `https` works, and with it most addresses of the web can be reached. **VLC, GIMP and Firefox do not run yet**; [docs/PORTING.md](docs/PORTING.md) says what is missing.

### Added

- **`https` in the Web Viewer, `wget` and `http_get`**, with TLS 1.3 and 1.2 by Mbed TLS 4.1.2. The certificate of the server is always checked: who signed it, for which address, for which time, and whether its signature is still considered safe. This check cannot be switched off.
- **Web Viewer:** a lock in the address bar for encrypted pages, "not encrypted" behind the address of the others. An address without `https://` is tried encrypted first; a server without encryption is still opened, one with a wrong certificate is not. Pictures on an encrypted page are fetched encrypted too, and left out where a server does not offer that.
- If a certificate is refused, the message names who signed it. That helps where a virus scanner or the network of a company reads encrypted connections.
- **`/sys/certificates.pem`**, the 118 authorities that Mozilla trusts. An administrator can add others in `/etc/certificates.pem`.
- For programs: `<tls.h>` with `tls_open`, `tls_read`, `tls_write` and `tls_close`, and the headers of Mbed TLS, with both compilers
- `inet_pton` and `inet_ntop` for IPv6 addresses in text. The network itself still speaks IPv4 only.

### Changed

- The Web Viewer searches with FrogFind over `https`. "Simplify with FrogFind" in the menu View opens the simplified version of any page.
- `inet_pton` takes exactly the notation of POSIX: four decimal numbers without leading zeros.

### Not included

- Withdrawn certificates are not recognized: there is no OCSP and no list of them.
- The Web Viewer still has no scripts and no style sheets, so many pages open but look plain or stay empty.

### Fixed

- **In a virtual machine under Windows (QEMU with WHPX) a restart sometimes ended with a black screen.** After it, all processors ran through the firmware at once instead of only the first. This was so in all versions that use several processors. It was seen in virtual machines only.

Programs made for older versions run unchanged.

## 0.12 (2026-12-24)

Films and music. FFmpeg runs on Xevyron OS, and with it comes a player. This is the fourth of the six steps on the way to VLC, GIMP and Firefox. **None of the three runs yet**; [docs/PORTING.md](docs/PORTING.md) says what is missing.

### Added

- **Cinema**, a player for films and music, as a package that comes with the system. A double-click on a film offers to install it.
  - Films: H.264, MPEG-1, 2 and 4, VP8, VP9, Theora, WMV, ProRes and older formats, in MP4, MKV, WebM, AVI, MOV, MPEG, OGG, WMV and FLV files
  - Music: MP3, AAC, FLAC, Opus, Vorbis, ALAC, WMA, AC-3, DTS, WAV and others, with title and cover
  - Full screen, several languages, subtitles inside the file, films that were recorded on their side, the next file of the folder
  - Not included: HEVC (H.265) and AV1
- Applications can fill the whole screen (`app_fullscreen`) and keep it from being locked while somebody watches (`app_watched`).
- `/dev/audio` tells how much sound has not been played yet: `SNDCTL_DSP_GETODELAY` in `<sys/soundcard.h>`, `FD_QUEUED` for `SYS_fdctl`.
- **The variable `TZ`** sets the time zone of a single program, in the notation of POSIX: `CET-1CEST,M3.5.0,M10.5.0/3`
- The Bessel functions of `<math.h>` (`j0`, `j1`, `jn`, `y0`, `y1`, `yn`), and the constants in `<termios.h>` that were missing

### Changed

- The list `types` of an application can be up to 383 characters long.

### Fixed

- `mktime` always took the second of the two equal hours in autumn, even if the program had said that it means the one in summer time.

Programs made for older versions run unchanged.

## 0.11 (2026-12-24)

C++. This is the third of the six steps on the way to VLC, GIMP and Firefox. **None of the three runs yet**; [docs/PORTING.md](docs/PORTING.md) says what is missing.

### Added

- **C++ for programs that are compiled on another computer:** `tools/xevcc.py` takes C++ up to C++23, with exceptions, threads, streams, `<filesystem>`, `<format>`, `<regex>` and the rest of the standard library. It is libc++ of LLVM 23, with libc++abi and libunwind.
- **Wide characters** in the C library: `<wchar.h>`, `<wctype.h>`, `<uchar.h>`, with the properties of all Unicode characters, and wide texts (`L"…"`, `u"…"`, `U"…"`, `u8"…"`) in `xcc`
- `<fenv.h>`, `<langinfo.h>`, `<sys/statvfs.h>`, `fmemopen`, `open_memstream`, `openat` and its relatives, `futimens`, `fchmod`, `fchown`, the functions of `<math.h>` for `long double`, and all types and limits of `<stdint.h>`
- **`touch -d "2024-02-29 13:05"`** gives a file another time. Times can be set on NovaFS, in `/tmp` and on USB sticks.
- `/dev/urandom`
- For programs: `SYS_utime`, and `SYS_fdctl` with `FD_PATH`, `FD_UTIME`, `FD_CHMOD` and `FD_CHOWN`

### Changed

- A program can be started with up to 4,096 arguments and 128 KB of text.
- The clock gives programs the time of day in nanoseconds instead of whole seconds.
- Several threads can use the same `FILE`.

### Fixed

- **The shell dropped every word of a command after the 64th without a message.** `rm *` in a folder with 100 files left some of them, `cp * folder` copied only a part. This was so in all versions before.
- Deleting files in a folder of `/tmp` while it is being listed skipped some of them, so `rm -r` could fail there.
- The shell read a damaged program file as if it were a list of commands. Now it says that the file cannot be run.
- `strtof` rounded twice, and `strtod` was wrong in the last place for some very long numbers. A text with spaces but no number was reported as read up to its first character.
- `pthread_cond_signal` could wake a thread that began to wait only afterwards, instead of one that was waiting already.

Programs made for older versions run unchanged.

## 0.10 (2026-12-24)

What large programs from other systems expect of a kernel. This is the second of the six steps on the way to VLC, GIMP and Firefox. **None of the three runs yet**; [docs/PORTING.md](docs/PORTING.md) says what is missing.

### Added

- **Files in memory:** `mmap`, `munmap`, `mprotect`, `msync`, `madvise`, `memfd_create` and `shm_open`, on NovaFS, in `/tmp` and on USB sticks. Several programs can share a file this way, and what they change is written back by itself.
- **Local sockets:** `AF_UNIX` with `SOCK_STREAM` and `SOCK_SEQPACKET`, and pairs with `SOCK_DGRAM`. Open files, memory and other sockets can be handed to another program with `sendmsg` (`SCM_RIGHTS`), and `SO_PEERCRED` tells who the other one is.
- **Thread-local variables** (`_Thread_local`) in programs compiled with `tools/xevcc.py`
- **A permission `code`** for applications that translate something into machine code and run it. Without it, only the program itself is ever run. Memory is still never writable and executable at the same time, for nobody.
- `posix_spawn` hands over more than three descriptors, `aligned_alloc` and `posix_memalign` know every power of two, `readv` and `writev`, and `sysconf` tells the real number of cores and the size of the memory
- For programs: `SYS_map`, `SYS_vm`, `SYS_memfile`, `SYS_threadptr`, `SYS_local`

### Changed

- A program can have 256 files open instead of 64, and up to 256 threads.

### Fixed

- **USB sticks that are pulled out while something is being written.** At a few moments, on sticks with FAT16, FAT32 and exFAT, a file could be left with space that was marked as free. The next file could get the same space, and both were damaged. A file that was being renamed or moved could disappear. Versions 0.9 to 0.9.3 have this fault. Ejecting a stick first was always safe.

Programs made for older versions run unchanged.

## 0.9.3 (2026-12-24)

### Added

- **A test of the drives:** the key `D` at the start of the live system looks for the drives of the computer and shows every step on the screen before it is taken. It writes nothing to them. If a computer freezes when "Install to Disk" opens, the last line says where.

## 0.9.2 (2026-12-24)

### Fixed

- **The notice "Xevyron OS is running from memory" could not be clicked away.** A click on it opened "Install to Disk", even a click on its cross, and that started the drivers for the drives of the computer. On one computer the whole system froze at this moment. A click only closes the notice now; the installer opens with its icon on the desktop or in System Settings › Storage. The freeze itself did not occur in any virtual machine, so opening the installer may still cause it on that computer.

## 0.9.1 (2026-12-24)

### Changed

- Programs as `.xvapp` files have [a release of their own](https://github.com/Jakl201/xevyronOS/releases/tag/programs) now. The releases of the system contain only the ISO.
- Applications in the Finder is sorted by name, whether a program came with the system or was installed.

### Fixed

- **Applications in the Finder** showed only the programs of the system and those installed for all users. What you have installed for yourself is there too now, and appears at once in an open window. The search in this folder finds it as well.
- An installed application could be renamed in the Finder and was then no longer found by the system. It keeps its name now.
- A file dropped on an installed application in the Finder was moved into the folder of the application.

## 0.9 (2026-12-23)

Uses the whole processor, reads and writes USB sticks, and knows a first Wi-Fi adapter.

### Added

- **Wi-Fi** with the Intel AX200: networks with WPA2 or without a password, in the menu bar, in Control Center, in System Settings › Network and with the command `wifi`. Networks are remembered, and it connects again by itself. **The driver was tested only with a model of the chip so far.** At most 54 Mbit/s, no WPA3.
- **All processor cores:** programs and their threads run at the same time on up to 64 cores. System Monitor shows each of them.
- **USB sticks, drives and memory cards** at USB 2 and USB 3, with FAT12, FAT16, FAT32 and exFAT, for reading and writing. They appear in the Finder and on the desktop when they are plugged in, and are ejected there. Sticks with another format are shown with its name.
- Commands `mount` and `eject`; `df` and `disks` show sticks too
- `python run.py --cpus 4`, and the word `cpus=4` in `boot.cfg`
- For programs: `SYS_cpuload`, `SYS_volume`, `volumes_get`, `volume_eject` and `PORT_SYSTEM`; `SYS_wifi`, `wifi_state`, `wifi_list`, `wifi_ask`

### Changed

- The key `S` at the start also leaves the other cores switched off.
- The menu bar shows the symbol for a cable on computers with Wi-Fi only while a cable is plugged in.
- Several network adapters may be in the computer: the one with a link is used, and a cable before Wi-Fi.

## 0.8 (2026-12-23)

The first two programs of other projects can be installed, a game and a programming language.

### Added

- **Freedoom**, the shooter of 1993 with free levels: window of any size, sound effects, music, saved games, settings, maps of your own (`.wad`)
- **Lua 5.5.1** with the command `lua`
- **Ready to Install** in System Settings › Applications: packages that come with the system. They are also files of their own beside each release.
- `command=` in `app.conf`: applications can add commands to the Terminal, with completion
- For games: `on_key`, `WIN_KEYS` and an invisible pointer (`CUR_NONE`) in `gui.h`
- C library: `flockfile`, `getc_unlocked` and their relatives
- `terminal -e COMMAND`

### Changed

- Packages end with `.xvapp` now. Files that end with `.xapp` still open.
- Before the installation the window shows the application's own picture.

### Fixed

- `<math.h>` declared `sinsin` instead of `sinf`, and the library had the same mistake: none of the functions for `float` could be used.
- `requires=0.7` was refused by version 0.7, because the number of the version had stayed at 0.6. The build compares both numbers now.

## 0.7 (2026-12-23)

The first libraries of other projects run on Xevyron OS, and with them PNG and JPEG pictures.

### Added

- **PNG and JPEG** in the Finder, Quick Look, Paint, the wallpaper, the picture widget and the Web Viewer. Photos appear the way the camera was held, transparent parts stay transparent.
- **zlib 1.4, libpng 1.6.59, libjpeg-turbo 3.2.2 and FreeType 2.15.0** for programs, unchanged, with headers in the SDK. `xcc` links them by itself when a program calls them. Nothing in the system uses FreeType yet.
- `<picture.h>`: reads and writes pictures with one call
- Shell: `2>&1`, `2>>` and `>&2`
- The tests these projects bring along run in the system, 308 checks

### Changed

- Screenshots are PNG files. The desktop goes on while they are written.
- Paint suggests PNG for new pictures, and asks for a name before it replaces a picture with transparent parts, because it draws on white.
- Web Viewer: pictures that are wider than the page are made smaller.
- Pictures of applications (`icon` in `app.conf`) can be PNG.
- `crc32` of `<xev.h>` is called `crc32_sum` now, because zlib has a function of that name.
- `xcc` accepts `-l`, `-L`, `-O`, `-W`, `-g`, `-std=` and `-pthread` and ignores them, so Makefiles work.

## 0.6 (2026-12-23)

NovaOS is called Xevyron OS now. The star stays its logo. The system has users with rights, applications of others with permissions, widgets of any program, and everything needed to write programs on it.

### Added

- **Users.** Accounts with a password, files and settings of their own; administrators and standard users; login screen, locked screen, first start. A window of the system asks for the password of an administrator before anything that concerns the whole computer. Commands: `user`, `passwd`, `sudo`, `id`, `chmod`, `chown`, `sysconf`, `ulimit`.
- **Rights in the kernel.** Files have an owner and rights; limits for memory and processes; good random numbers.
- **Applications of others.** An application is a folder with `app.conf`, or a `.xapp` package. It gets only the permissions it has asked for, and they can be taken away in System Settings › Applications. Command: `xpkg`.
- **Widgets.** Nine come with the system. They can be added, moved anywhere and removed, places are kept, and applications can bring their own.
- **Studio**, an application for writing programs: templates and examples, editor with several files, list of mistakes, output and input, breakpoints, single steps, variables, search, packages
- **Tools for developers:** the C compiler `xcc`, which can compile every program of the system and itself, the debugger `xdb`, the project tool `xdev`
- **Standard C and POSIX** for programs from other systems: files, processes, threads, sockets, the terminal; `printf` and `strtod` are exact, the usual mathematical functions differ from the exact result by three units of the last digit at most
- `tools/xevcc.py`, clang for programs of Xevyron OS on another computer
- Services that are started, watched and logged: `service`, `logd`, `crond` with `/etc/crontab`, `timesyncd`
- A window and a report in `/var/crash` when a program has crashed
- Documentation for developers in `docs/` and in the help of the system

### Changed

- The name everywhere: folders, build variable `XEV_BUILD`, `XevyronOS.bat`, `XevyronOS.iso`. At the first build the old disk image is copied to its new place; the original stays where it was.
- `/home` is the folder of the user who is logged in. What was there belongs to the account `user` now.
- Settings of the person and of the computer are stored apart from each other.

### Not included

- VLC, GIMP and Firefox. They cannot run yet; `docs/PORTING.md` shows what is missing and in which order it can be done.

## 0.5 (2026-12-23)

The system on the USB stick never changes, everything done in a session is kept in memory, and "Install to Disk" puts NovaOS on a drive for good.

### Added

- "Install to Disk" on the desktop of the live system and in System Settings › Storage. It shows what is on every drive, warns that everything on the chosen one will be deleted, and starts only after the word `ERASE` has been typed. Files, settings and programs of the session can come along.
- Driver for NVMe drives
- Drives behind Intel's VMD controller, as many computers with Intel processors have it
- `disks`, a command that lists the drives, their partitions and the systems on them
- The installed system appears in the boot menu of the computer
- A notice when the USB stick or disc is damaged
- Strict models of drives and their controllers, and of the kernel around the installer, in which every fault can be played

### Changed

- The disk of the live system is a copy in memory. The original stays as it was read from the stick, and the kernel itself cannot change it.
- A drive can only be written to by a program that has named it with its model, serial number and size
- The driver for SATA was written anew: it wakes drives, waits for slow ones, tries again after errors and notices when a drive is exchanged
- The live system leaves the drives of the computer alone until a program asks for them
- When the system cannot start, it says in plain words why

### Fixed

- Programs with several threads could crash, depending on what the compiler had made of them
- Notifications did not go away while the pointer was at the right edge of the screen
- Ctrl+W did nothing in the Finder
- System Settings offered a screen size of 1366 × 768, which NovaOS cannot set. It is 1360 × 768 now.
- Text that was not valid UTF-8 could get through to programs

## 0.4 (2026-12-23)

NovaOS has a driver for the network adapter in Intel's chipsets and copes with cables and routers as they are at home.

### Added

- Driver for the Intel I219 in all versions up to the chipsets of 2022, tested with a model of the chip only
- The network adapter is watched and started again if it no longer sends or receives; without interrupts it is asked regularly
- System Settings and `ifconfig` show the speed of the connection
- The key `S` at the start, or the word `safe` in `boot.cfg`, leaves out the drivers for network and sound, in case one of them stops the computer
- The Web Viewer offers a simplified version of pages that need encryption, through the service FrogFind
- Strict model of Intel's network adapters with 88 scenes, tests with cables, older adapters and difficult routers

### Changed

- When a cable is plugged in, the router is asked for an address again, because it may be another one. Connections survive a cable that was only loose.
- An address is given up when the router refuses it or its time is over
- Programs learn at once that there is no network instead of waiting for an answer
- Routers may divide large packets on the way, as some DSL lines need it

### Fixed

- A real adapter could have stopped sending when very many frames were waiting
- Answers of routers that already use the new address were ignored if there was an old one
- Web servers that redirect to a relative address were not understood

## 0.3 (2026-12-22)

NovaOS starts on real computers: from a CD or a USB stick, without touching their disks.

### Added

- `python build.py --iso` writes `NovaOS.iso`, a live system that runs from memory; `python run.py --iso` tries it in a window
- USB: driver for xHCI controllers, hubs, keyboards and mice with all their buttons and wheels; plugging in and out at any time
- Logo with progress bar from the first second, kernel messages with the key `V`, and by themselves if the desktop does not appear
- The power button of the computer asks before switching off; a second press means yes
- Pointer speed in System Settings
- Hardware clock in local time, as Windows keeps it
- `notify`, a command that shows a notification
- Notifications that say when the system runs from memory, and when neither keyboard nor mouse was found
- Tests that start the image as a CD and as a stick on differently built machines, and a strict model of a USB controller

### Changed

- The screen takes the size that the monitor reports
- The time is measured with whatever clock the computer has: HPET, ACPI timer, PIT or the processor's own statement
- The sound driver looks at every controller until one has an output; with a graphics card in the computer it used to stop at the wrong one
- Only real memory is mapped by the kernel, not the areas of firmware and devices
- Long notifications are shortened to two lines; the list behind the clock shows all of the text

### Fixed

- A computer without a battery was shown with one if its firmware describes a battery that is never there, as many boards do
- Double clicks were lost on a slow or busy computer
- A press on the title bar stopped a window halfway to its new size
- Keys and clicks could get lost while programs kept the desktop very busy

## 0.2 (2026-12-22)

A new desktop. Every application was rewritten or redesigned for it.

### Added

- Menu bar that belongs to the active application, with working menus for every program
- Dock with magnification, running indicators, minimised windows, reordering and Trash
- Glass surfaces with blur, bent edges and light rims; light and dark appearance, seven accent colours, four wallpapers
- Control Center, calendar with notifications, network, sound and power panels, widgets, overview of all applications with search
- Finder with icon and list view, sidebar, search, Trash, Quick Look, drag and drop, undo
- Terminal with tabs, search and selection; `fastfetch`, `help` with explanations, `whoami`, `open`, `volume`, `play`, `windows -l` and `-f`
- Outline typefaces, icons and symbols that are sharp at every size
- Sound driver for Intel HD Audio, Player, system sounds, volume keys
- Night Light, brightness, Do Not Disturb, choice of resolution, time zone and keyboard in System Settings
- Tests that operate the whole desktop with mouse and keyboard

### Changed

- Updating the disk image removes system files that no longer exist and never touches files you changed
- Messages in windows are full sentences instead of system errors
- `sysfetch` is now `fastfetch`; the Launcher became part of the applications overview

### Fixed

- A press could land a few pixels away from where it was made while the computer was busy
- Quick drags of a window were lost on slow computers
- The mouse wheel scrolled in the wrong direction
- Many smaller faults, listed in the [development log](DEVELOPMENT_LOG.md), entry 11

## 0.1 (2026-12-22)

First complete version.

### Added

- UEFI loader, 64-bit kernel with memory protection, preemptive multitasking, threads, processes and 63 system calls
- Drivers: AHCI (SATA), e1000e network, PCI, PS/2 keyboard and mouse, virtio tablet, framebuffer with mode setting, serial port, ACPI shutdown and reboot
- NovaFS with a metadata journal, memory file system, device files
- Network stack with TCP, UDP, ICMP, DHCP and DNS
- Desktop with window manager, taskbar, start menu, notifications, two themes and ten applications
- Shell and about 50 commands
- Parallel test suite in virtual machines, with power loss, robustness and fuzz tests
- `run.py` and `NovaOS.bat` for daily use, kernel debugging with LLDB

### Fixed before release

- Kernel crash through `close` with a 64-bit descriptor number
- System freeze when a program with a very large reservation ended
- Kernel panic when memory ran out during a system call
- Files could be closed by another thread while a system call was using them
- Delays of up to 128 ms for interactive programs under processor load
- Reboot under the Windows hypervisor
- Lost keyboard input while the shell started
