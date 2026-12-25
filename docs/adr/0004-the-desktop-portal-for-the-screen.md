# The desktop portal for the screen

On Linux, the user chooses the monitor in the dialog of the desktop, through its portal. Wayland does not let apps capture the screen by themselves, and the portal works on every desktop that has one. We talk to it with `sd-bus` from `libsystemd`, and its pictures come through `libpipewire`. Both come from the system instead of being built by us, because they must fit the services that run there.

## Considered Options

- **`libdbus` or GLib instead of `sd-bus`**: would also run on systems without systemd, but the first needs more code and the second is much larger.
