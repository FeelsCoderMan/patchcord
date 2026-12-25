# Patchcord

Patchcord is an application that lets you connect devices on the same router through a
simple UI, to send files and share your screen without using the internet.

**AI disclosure:** AI is used in the development of this project.

## Requirements

**Fedora 44:** clang 22, lld 22, GNU Make 4.4, NASM, Perl and `systemd-devel`. `make lint` and `make format` also
need `clang-tools-extra`.

**Windows:** [MSYS2](https://www.msys2.org/). In its CLANG64 terminal, run
`pacman -S make perl diffutils mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-nasm`

## Quick Start

```sh
make build
make run
```

Open Patchcord on both devices, and each one lists the other. Devices that do not have it
open are never shown. Select one with the mouse or the arrow keys, then click Connect or
press Enter. Your device shows a code. Type it on the other device to connect them. If a
device is missing, type its IP address and press Enter to connect. The firewall of both devices
must allow UDP and TCP port 47800, and guest Wi-Fi that isolates devices cannot work.

Some VPNs block everything that a device sends first on the local network. Its Patchcord then
cannot connect, and others do not list it. Type its IP address on the other device instead, or
allow the local network in the settings of the VPN. Once connected, both can send files.

To send files, drop them on the window of a connected device and click Send. Type the new
code on the other device. The files arrive in its Downloads folder and never replace others.

To share the screen of a Linux device, click Share screen, choose a monitor in the dialog of your
desktop, and type the code on the other device. For now, it shows a moving test picture. In the viewer, move the mouse to get the buttons. Back, or Escape,
returns to the files while the stream goes on.

A code works for 60 seconds and allows 3 tries. To change that, set
`PATCHCORD_CODE_TTL_SECONDS` (10 to 600) or `PATCHCORD_CODE_MAX_ATTEMPTS` (1 to 10) on the
device that shows the code.

## Commands

The commands are the same on both systems.

| Command                     | What it does                                               |
| --------------------------- | ---------------------------------------------------------- |
| `make build`                | Builds for the system you are on                           |
| `make run`                  | Builds if needed, then starts the app                      |
| `make test`                 | Builds and runs the tests                                  |
| `make lint`                 | Checks the code for bugs, risky code and formatting        |
| `make format`               | Formats the code                                           |
| `make sanitize`             | Runs the tests and finds memory errors (Linux only)        |
| `make clean`                | Deletes what was built, but keeps the libraries            |
| `make clean-all`            | Deletes the libraries too                                  |
| `make build TARGET=windows` | Builds the Windows app on Linux (needs MinGW-w64 and LLVM) |
| `make test TARGET=windows`  | Runs the Windows tests on Linux (also needs Wine)          |

On Linux, the app supports Wayland and X11. To leave one out, run `make clean-all`, then
`make build X11=FALSE` or `make build WAYLAND=FALSE`.

## License

[PolyForm Noncommercial 1.0.0](LICENSE): you may use, change and share Patchcord for any
noncommercial purpose. Commercial use is not allowed.

The font Noto Sans in `assets/` has its own license, the [SIL Open Font License](assets/NotoSans-OFL.txt).
