# Ask GitHub for a redirect to find updates

Patchcord asks `github.com` where its page of the newest release is. GitHub answers with an address that ends with the version, such as `/releases/tag/v1.0.1`. That needs no download and no JSON, and only the three numbers of the version are used. The notice always opens a fixed address, so an answer cannot send the user somewhere else.

Windows uses its own WinHTTP and Linux uses `libcurl` from the system, because both get security fixes for HTTPS without a new version of Patchcord.

## Considered Options

- **The API of GitHub**: gives the same version, but as JSON that we would have to read, and it limits how often one network may ask.
- **Building our own TLS library**: the same code on both systems, but each of its security fixes would need a new version of Patchcord.
