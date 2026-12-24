# VP8 for video

Streams are encoded with VP8 through libvpx. It is one permissively licensed library that we can build for both systems from the same source.

## Considered Options

- **H.264 through FFmpeg**: can use the graphics card and so less CPU, but it is a much larger dependency to cross-compile, and hardware support differs per device.
