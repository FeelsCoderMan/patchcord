# Patchcord

Patchcord is an application that lets you connect devices on the same router through a
simple UI, to send files and share your screen without using the internet.

Patchcord goes to the internet for only one thing: each time it starts, it asks GitHub whether
there is a newer version. It sends nothing about you, your devices or your files. You can switch
this off in Settings.

**AI disclosure:** AI is used in the development of this project.

## Install

Download the newest [release](https://github.com/FeelsCoderMan/patchcord/releases) on both devices,
extract it and start `patchcord`.

- **Windows 10 or 11:** the app isn't signed, so Windows may warn you. Click **More info**, then **Run anyway**
- **Linux:** made for Fedora 44 or newer. Other systems may work, but nobody has tested them yet

### Building from source

`make run` builds and starts Patchcord. On Linux, `make install` adds it to your desktop menu.

#### Dependencies

| For | Fedora (`sudo dnf install`) | Windows, in [MSYS2](https://www.msys2.org/) CLANG64 (`pacman -S`) |
| --- | --- | --- |
| Compiler and tools | `clang lld make nasm perl` | `make perl diffutils mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-nasm` |
| Screen and updates | `systemd-devel pipewire-devel libcurl-devel` | Part of Windows |
| Window | `wayland-devel libxkbcommon-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel` | Part of Windows |
| `make lint` and `make format` | `clang-tools-extra` | `mingw-w64-clang-x86_64-clang-tools-extra` |

## How to use Patchcord

Connecting, sending files and sharing your screen each need a code. It appears on your device, and
you type it on the other one.

### Connect

Open Patchcord on both devices, select the other device and click **Connect**.

![The Devices page with two devices in the list](docs/images/devices.png)

### Send files

Open **Files**, choose files or drop them on the window, and click **Send**. They land in the other
device's Downloads folder, unless you picked another one in its **Settings**.

![The Files page while three files are sent](docs/images/files.png)

### Share your screen

Open **Screen** and click **Share screen**. You can change the quality while you share.

![The Screen page while the other device watches](docs/images/screen.png)

## Firewall

If your devices can't find each other, try these:

- Type the other device's IP address under **Devices**
- Turn off your VPN, and don't use guest Wi-Fi
- Allow UDP and TCP port 47800 in your firewall. On Windows, set your network to private too

## Commands

The commands are the same on both systems.

| Command                     | What it does                                               |
| --------------------------- | ---------------------------------------------------------- |
| `make build`                | Builds for the system you are on                           |
| `make run`                  | Builds if needed, then starts the app                      |
| `make test`                 | Builds and runs the tests                                  |
| `make install`              | Adds the app to the menu of your desktop (Linux only)      |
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
