# Cloud storage on Zorin OS 18.1 / Ubuntu 24.04 (research 2026-11-20)

Summary of a research pass for the owner's question about cloud drives.

- Zorin's Files uses GNOME Online Accounts (GOA 3.50.x, Zorin-patched) + gvfs
  1.54.x (noble-updates) with `gvfsd-google` and `gvfsd-onedrive`; Zorin 18
  announced OneDrive in Settings > Online Accounts ("Microsoft 365 + OneDrive").
  https://blog.zorin.com/2025/10/14/zorin-os-18-has-arrived/ ,
  https://bugs.launchpad.net/ubuntu/+source/gvfs/+bug/2061857
- Other apps can reach them: `gio mount -l` lists GOA volumes
  (GProxyVolumeMonitorGoa; `onedrive://<id>/`, `google-drive://user@host/`),
  `gio mount <uri>` mounts, FUSE path `/run/user/<uid>/gvfs/<scheme>:host=...`.
  OneDrive shows real names; Google Drive shows file IDs over FUSE (Drive
  allows duplicate names) — https://gitlab.gnome.org/GNOME/gvfs/issues/402 .
  No cache: large folders are slow. The legacy Google backend is being replaced
  upstream (GNOME 50).
- KDE: kio-gdrive (23.08, KAccounts/signon) is broken on noble
  (https://bugs.launchpad.net/ubuntu/+source/signon-ui/+bug/2052782) and Google
  blocked its Drive scope; kio-onedrive is KF6 only. WebDAV/SMB/SFTP/FTP work
  via KIO (kio-extras) with URL + password.
- rclone (MIT): noble has 1.60.1 (2022); `rclone mount` (FUSE, VFS cache) covers
  ~70 providers; GUI-driven setup via `rclone config create --non-interactive`
  or `rclone rcd` (localhost API — must be locked down). Shared Google OAuth
  client is rate-limited. https://rclone.org/rc/ , https://rclone.org/drive/
- onedriver 0.14.1 (universe, GPL-3): OneDrive-only FUSE.

Proposal to the owner (preview 4 page): C1 sidebar "Cloud" section from GOA
(gio), C2 "Connect to Server" (WebDAV/SMB/SFTP/FTP), C3 later: rclone wizard.

## Preview 4 review and follow-up (2026-11-21)

The shipped wizard delegated OAuth to rclone with the provider's default
scopes and used the user's shared rclone config. It accepted passwords for
MEGA/WebDAV, and affected versions allowed pCloud authorization to be
hijacked (CVE-2026-116194). See the [rclone advisory](https://github.com/rclone/rclone/security/advisories/GHSA-hvpr-p4pv-4f46).

On Zorin 18.1, GNOME Online Accounts keeps credentials in the desktop keyring
and GVfs provides the mounted drives. The account grants can still be broad.
Ubuntu 26.04 removed its legacy Google Drive backend because libgdata was
unmaintained. The supported drives on any given system depend on what its
desktop mounts. See [GNOME credential storage](https://gnome.pages.gitlab.gnome.org/gnome-online-accounts/configuration.html)
and the [Ubuntu release notes](https://documentation.ubuntu.com/release-notes/26.04/changes-since-previous-interim/#google-drive-integration-in-files-has-been-removed).

D-015 selects this desktop integration for Panero and gives Panero read-only
file access. The owner can continue to use the provider’s normal browser UI or
official client to manage files and permissions.
