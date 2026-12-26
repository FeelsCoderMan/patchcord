# Patchcord

Patchcord is an application that lets you connect devices on the same router through a
simple UI, to send files and share your screen without using the internet.

Patchcord goes to the internet for only one thing: each time it starts, it asks GitHub whether
there is a newer version. It sends nothing about you, your devices or your files. You can switch
this off in Settings.

**AI disclosure:** AI is used in the development of this project.

## Install

Download Patchcord from the [releases](https://github.com/FeelsCoderMan/patchcord/releases).
Both devices should have the same version.

**Fedora 44 or newer:** extract the `linux.tar.gz` file and start `patchcord`. Other systems with
glibc 2.43, systemd, PipeWire and libcurl may work too, but are not tested.

To get Patchcord into the menu of your desktop, with its icon, run this in the extracted folder:

```sh
install -D patchcord ~/.local/bin/patchcord
install -Dm644 patchcord.desktop ~/.local/share/applications/patchcord.desktop
install -Dm644 patchcord.png ~/.local/share/icons/hicolor/256x256/apps/patchcord.png
```

**Windows:** extract the `windows.zip` file and open `patchcord.exe`. The app is not signed, so
Windows may warn about it. Click More info, then Run anyway.

## Firewall

Both devices must allow UDP and TCP port 47800 on the local network.

- **Windows** asks when you open Patchcord for the first time. Allow private networks, and make
  sure that Windows treats your network as private: Settings, Network & internet, your network
- **Fedora Workstation** already allows the port. If your firewall blocks it, run
  `sudo firewall-cmd --permanent --add-port=47800/udp --add-port=47800/tcp`, then
  `sudo firewall-cmd --reload`
- **A VPN** can block the local network. Kaspersky VPN on Windows did: other devices did not list
  that device, and it could not connect to them. Turn the VPN off, or connect from the other device
  by typing the IP address of this one
- **Guest Wi-Fi** that isolates devices cannot work

## Build it yourself

**Fedora 44:**

```sh
sudo dnf install clang lld make nasm perl systemd-devel pipewire-devel libcurl-devel \
    wayland-devel libxkbcommon-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel
```

`make lint` and `make format` also need `clang-tools-extra`.

**Windows:** [MSYS2](https://www.msys2.org/). In its CLANG64 terminal, run
`pacman -S make perl diffutils mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-nasm`

Then run `make run`.

## Use it

Open Patchcord on both devices, and each one lists the other. Devices that do not have it
open are never shown. Select one with the mouse or the arrow keys, then click Connect or
press Enter. Your device shows a code. Type it on the other device to connect them. If a
device is missing, type its IP address and press Enter to connect. If that fails too, see
[Firewall](#firewall).

To send files, open Files, click Choose files or drop them on the window, and click Send.
Type the new code on the other device. The files arrive in its Downloads folder and never
replace others. To use another folder, open Settings on that device and click Choose folder.
On Linux, the desktop shows the dialogs. If none opens, the desktop has no
program for them; on niri, install Nautilus or choose the GTK dialog in `niri-portals.conf`.

To share your screen, open Screen on the left, click Share screen and type the code on the
other device, also under Screen. On Linux, you first choose a monitor in the dialog of your desktop. On Windows, Patchcord asks if there are
several monitors. Windows may draw a yellow border around the shared one, and needs Windows 10
version 1903 or newer. Next to the button, choose 480p,
720p or 1080p, all with 30 pictures per second. You can change it while you share, until
Patchcord closes. Settings changes it for good. In the viewer, move the mouse to get the buttons. Back to
Patchcord, or Escape, leaves it while the stream goes on. Full screen
covers the whole monitor, and Escape ends it.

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
| `make package`              | Collects the app and the licenses to share it              |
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

The font Commissioner in `assets/` has its own license, the
[SIL Open Font License](assets/Commissioner-OFL.txt).
