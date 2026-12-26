# Patchcord

Patchcord is an application that lets you connect devices on the same router through a
simple UI, to send files and share your screen without using the internet.

Patchcord goes to the internet for only one thing: each time it starts, it asks GitHub whether
there is a newer version. It sends nothing about you, your devices or your files. You can switch
this off in Settings.

**AI disclosure:** AI is used in the development of this project.

## Install

Download the newest version from the [releases](https://github.com/FeelsCoderMan/patchcord/releases),
extract it on both devices, and start `patchcord`.

- **Windows 10 or 11:** the app is not signed. If Windows warns you, click More info, then Run anyway
- **Fedora 44 or newer:** other Linux systems may work too, but are not tested

### Build it yourself

`make run` builds and starts Patchcord. On Linux, `make install` also adds it to the menu of your desktop.

#### Dependencies

| For | Fedora (`sudo dnf install`) | Windows, in [MSYS2](https://www.msys2.org/) CLANG64 (`pacman -S`) |
| --- | --- | --- |
| Compiler and tools | `clang lld make nasm perl` | `make perl diffutils mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-nasm` |
| Screen and updates | `systemd-devel pipewire-devel libcurl-devel` | Part of Windows |
| Window | `wayland-devel libxkbcommon-devel libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel` | Part of Windows |
| `make lint` and `make format` | `clang-tools-extra` | `mingw-w64-clang-x86_64-clang-tools-extra` |

## Use it

Each step asks for a code. One device shows it, and you type it on the other one.

### Connect

Open Patchcord on both devices, select the other one and click **Connect**.

![The Devices page with two devices in the list](docs/images/devices.png)

### Send files

Open **Files**, choose files or drop them on the window, and click **Send**. They arrive in the Downloads
folder of the other device. **Settings** can change that.

![The Files page while three files are sent](docs/images/files.png)

### Share your screen

Open **Screen** and click **Share screen**. You can change the quality at any time.

![The Screen page while the other device watches](docs/images/screen.png)

## Firewall

If the devices do not find each other:

- Allow UDP and TCP port 47800. On Windows, also set your network to private
- Turn off your VPN, and do not use guest Wi-Fi
- Type the IP address of the other device under **Devices**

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
