# Security policy

## Supported versions

Security fixes go into the newest Panero release (currently the 0.4 public
beta). Older releases do not get fixes; please update.

## Reporting a vulnerability

Please report security problems privately, not in a public issue: use
GitHub's **Report a vulnerability** button on the
[Security tab](https://github.com/NorbCraft/panero/security) of this
repository. Describe what is affected, how to reproduce it and the Panero
version (Help › About Panero).

Problems in Krusader's own code that also affect Krusader can be reported to
KDE as well (<https://kde.org/info/security/>); please mention that Panero is
a fork.

## What Panero does to protect you

- Cloud drive sign-ins are kept in rclone's configuration, encrypted with a key
  stored in the desktop keyring (Secret Service); Panero never writes tokens or
  passwords to its own files, command lines or the environment.
- The bundled rclone is pinned to a checked version and checksum.
- Release packages are built from the tagged source in clean containers;
  `SHA256SUMS` lists the checksums of every release file.
