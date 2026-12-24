# The connection code feeds a key exchange

A 6-digit code has only a million values. If it were hashed or used directly as a key, anyone recording the network could try them all offline. The connection code is therefore the input to a password-authenticated key exchange (CPace, built on libsodium), where each guess needs a live attempt and wrong attempts are limited. Codes for streams and file batches are checked inside the encrypted connection.

## Consequences

libsodium has no ready-made CPace, so we write it from its primitives and test it against published vectors.
