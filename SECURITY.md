# Security Policy

## Supported versions

Only the latest release receives fixes. ExplorerQt 0.1.0 is the first public release.

## Reporting a vulnerability

**Please do not open a public issue for a security problem.**

Use GitHub's private reporting: open the repository's **Security** tab and choose **Report a vulnerability** (<https://github.com/Grekto-dev/ExplorerQt/security/advisories/new>). Include the ExplorerQt version (`explorerqt --version`), how it was installed, the steps to reproduce, and the impact you see.

You can expect an acknowledgement within a few days. ExplorerQt is maintained by one person in spare time, so fixes can take longer; you will be told what is planned. Please allow reasonable time before disclosing publicly, and tell us whether you want to be credited.

## Scope

In scope: the ExplorerQt application, the scripts that build and install it, the `.deb` package, and the optional icon download (it uses HTTPS, a pinned commit and a sha256 table).

Out of scope, please report upstream: vulnerabilities in Qt, libfm-qt, GLib or other libraries, unless ExplorerQt's patches (`patches/libfm-qt/`) cause them. The `.deb` bundles Qt 6.8.3 and ICU 73; reports about these libraries are welcome as a pointer to update the bundle.

## What ExplorerQt does and does not do

- It does not run with elevated privileges, install services or autostart entries, or register itself as the default handler for folders.
- Its only network access is the optional Windows icon download, started by you after a notice. Nothing is sent about you (no telemetry).
- It operates on files with your own user permissions, through GLib/GIO.
