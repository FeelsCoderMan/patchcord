# Ideas

Improvements for later. **These are not tasks.** Do not start one until the user picks it. It then becomes a GitHub issue and leaves this list.

- **Open the app only once.** If Patchcord is already running, opening it again tells the user so instead of starting a second copy. Today a second copy opens and only shows "Cannot use the network. Is Patchcord already open?"
- **Share the screen with every graphics driver.** If the driver does not let the app read the pixels in the memory of the graphics card, sharing stops right after the code is accepted and the app wrongly says "The desktop stopped sharing." It could then ask for the pixels in normal memory instead. Found by reading the code; no driver that does this is known yet.
