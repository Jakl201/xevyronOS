# Roadmap

## Done

| Milestone | Checked by test group |
|---|---|
| Boot through UEFI, own kernel | all |
| Memory management and protection | `kernel_*`, `small_memory`, `fuzz_*` |
| Interrupts, timers, multitasking, user programs | `kernel_*` |
| Shell and commands | `shell`, `terminal` |
| File system, persistence, power loss | `persistence`, `crash_*` |
| Shutdown and reboot | `persistence` |
| Keyboard and mouse | `windows`, `ps2_mouse` |
| USB: xHCI, hubs, keyboards, mice | `usb_model`, `live_usb`, `live_usb_old` |
| USB sticks, drives and cards: FAT12, FAT16, FAT32, exFAT | `usb_model`, `usb_files`, `usb_random`, `usb_names`, `usb_full`, `usb_pull`, `usb_damaged`, `usb_ports`, `usb_desktop`, `usb_live` |
| Several processor cores | `cores`, `kernel_*`, and every other group, with two cores |
| Live system for CD and USB stick | `live_image`, `live_cd` |
| A session lives in a RAM disk, the original never changes | `live_reset`, `live_damaged` |
| Drives: SATA, NVMe, behind Intel's VMD controller | `drives`, `hidden_bus`, `no_drives`, `disk_model` |
| Users, rights, administrators | `users_*` |
| Applications with permissions, packages | `apps_*` |
| Widgets of any application | `apps_widgets` |
| Compiler, debugger, projects, Studio, examples | `compiler*`, `debugger`, `projects`, `studio`, `examples` |
| Standard C and POSIX, exact numbers | `standard_c`, `sockets`, `sharing`, `patterns`, `numbers` |
| zlib, libpng, libjpeg-turbo, FreeType | `lib_*` |
| PNG and JPEG everywhere | `pictures`, `pictures_desktop` |
| Installation on a drive | `install`, `install_nvme`, `install_faults`, `install_source`, `install_files`, `installer_window`, `program_model` |
| Computers that differ from the usual virtual machine | `computers`, `clocks`, `own_clock`, `other_screens`, `power_button`, `messages`, `restarts` |
| Network, address from the router, cable in and out | `net_*` |
| Network adapters: Intel I219 and relatives | `nic_model`, `net_*` |
| Wi-Fi: Intel AX200 (with a model), networks, keys, settings | `wifi_model`, `wifi_*` |
| Sound | `sound`, `sound_interface` |
| Window management, menu bar, Dock, panels | `windows`, `menu_bar`, `menus`, `dock`, `panels`, `battery`, `desktop_tcg` |
| Applications | `finder_*`, `terminal`, `editor`, `settings`, `monitor`, `web_viewer`, `paint`, `paint_shapes`, `calculator`, `snake`, `sound` |
| Behaviour under wild input and after crashes | `monkey_*`, `robustness` |
| The packages Freedoom and Lua | `ports_*` |
| FFmpeg and the player Cinema | `cinema_*` |
| Encrypted connections and certificates | `tls_*` |
| Rust: compiler, standard library, packages | `rust_*` |
| Programs that handle their own faults | `faults` |
| Large programs, shown from their file | `large_program` |
| SpiderMonkey, where it has been built | `scripts`, `scripts_jit`, `scripts_language` |
| NSPR and NSS, where they have been built | `nspr`, `nss` |
| Firefox without a window, operated in the desktop, what is heard of it, films with H.264, and its package with limited rights, where it has been built | `firefox`, `firefox_windows`, `firefox_sound`, `firefox_films`, `firefox_package` |
| Windows for programs that draw themselves, and the program that asks for a file | `drawn_windows`, `choosing_files` |
| Dragging files and text between programs | `dragging_files`, `dragging_text`; in Vulpes `firefox_dragging` |
| Printers in the network, and pages as PDF files in Vulpes | `printing`, `firefox_printer`; `firefox_printing` |
| The microphone, and calls in Vulpes | `microphone`, `hda_model`; `firefox_calls`, `firefox_call_two`, `firefox_asks` |
| Cameras at USB, and in Vulpes | `camera_photo`, `camera_desktop`, `usb_model`; `firefox_camera`, `firefox_call_two` |
| Groups of computers in the network (multicast) | `net_groups` |
| Pages that draw in three dimensions (WebGL) in Vulpes | `firefox_webgl`; the official tests with `tools/webgl_conformance.py` |
| A full drive is noticed, and a full `/tmp` leaves room for programs | `full_drive` |
| Faults that were fixed stay fixed | `old_faults` |

## Next

In this order, because each step makes the later ones safer or possible:

1. **Real hardware:** reports from physical computers come first. Then more network adapters (Intel I225, Realtek), and an installation that leaves other systems on the drive alone.
2. **For large ports:** the smaller things that Firefox (here Vulpes, a package with a sandbox since 0.21 and typefaces for 26 writing systems since 0.22) still lacks, or VLC without Qt, or the libraries below GTK. The small libraries in C, what the kernel lacked, C++ with its library, FFmpeg, TLS, Rust, SpiderMonkey, NSPR and NSS are done. The way from there to VLC, GIMP and Firefox is in [docs/PORTING.md](docs/PORTING.md).
3. **Signed packages**, now that the code for signatures is there. And style sheets in the Web Viewer, without which much of the web looks plain.
4. **Several cores inside the kernel:** programs run on all cores, but the kernel on one at a time. Locks of its own for memory, files and the network would let programs that call the kernel often run faster.
5. **Notebooks:** an interpreter for ACPI's byte code to read the battery.
6. **Wi-Fi:** first of all reports from computers with an AX200. Then its relatives, WPA3, and the bundles of 802.11n and later for more speed.
7. **Desktop:** text through FreeType, writing systems beyond Latin, Greek and Cyrillic, several workspaces, a screen reader on top of `windows -l`.
8. **Security:** encrypted drives, programs at random addresses.
