# Installer sources

This directory contains the Windows installer definition and message files.

- `windows/beamedge_client.iss` - Inno Setup script for the per-user installer,
  shortcuts and `.ebf` / `.escn` file associations.
- `windows/ChineseSimplified.isl` - Simplified Chinese installer messages.

Build the installer with `scripts/build_installer.sh`; see
[docs/build.md](../docs/build.md#4-create-the-windows-installer) for details.
