# Ideas

Improvements for later. **These are not tasks.** Do not start one until the user picks it. It then becomes a GitHub issue and leaves this list.

- **Open the app only once.** If Patchcord is already running, opening it again tells the user so instead of starting a second copy. Today a second copy opens and only shows "Cannot use the network. Is Patchcord already open?"
- **Share the screen with every graphics driver.** If the driver does not let the app read the pixels in the memory of the graphics card, sharing stops right after the code is accepted and the app wrongly says "The desktop stopped sharing." It could then ask for the pixels in normal memory instead. Found by reading the code; no driver that does this is known yet.
- **Stream with 60 fps.** Each picture must then be ready in 16.7 ms. Measured on a laptop with an i5-1135G7, without reading the screen and sending: 720p takes about 11 ms from any monitor, and 1080p takes about 11 ms from a 1080p monitor, but 24 ms from a bigger one. Of those 24 ms, 14.5 are for making the picture smaller. So 720p could come first, and 1080p needs faster scaling in `pixel_convert.c`. Sharing must fall back to 30 fps if the device is too slow, because it uses about twice as much of the processor. 1080p needs about 12 Mbit/s instead of 8, and a slow network skips pictures, because only three may be on their way at once.
