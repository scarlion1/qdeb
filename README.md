# QDeb

QDeb is a focused Qt6 desktop installer for local Debian packages (`.deb`) inspired by the simplicity of tools like **gdebi**.

It provides a clean UI for package inspection and installation/removal while keeping backend logic modular so additional formats (like RPM) can be added later.

## Features

- Parse `.deb` metadata using `dpkg-deb`:
  - package name
  - version
  - architecture
  - maintainer
  - installed size
  - section/priority
  - homepage
  - description
  - dependency fields (`Depends`, `Pre-Depends`, etc.)
- Dependency status view with satisfied/unsatisfied indicators
- Included files listing from package contents
- Install, upgrade, reinstall, downgrade and remove actions backed by `apt-get` (via `pkexec`)
- Clear failure dialogs (e.g. file conflicts name the conflicting package and file), with the result verified against the real dpkg state
- Resizable terminal panel showing every command QDeb runs and its output
- Status bar feedback, progress indicator, and error dialogs

## Architecture

- `PackageHandler` (abstract interface)
  - Defines contract for package parsing, dependency checks, file listing, and install/remove commands
- `DebPackageHandler` (concrete implementation)
  - Implements `.deb` behavior via `dpkg-deb`, `dpkg-query`, `dpkg --compare-versions`, and `apt-get`
- `MainWindow`
  - Qt6 Widgets UI with clear separation from backend logic

This design allows adding a future `RpmPackageHandler` with minimal UI refactoring.

## Build Requirements

- Debian/Ubuntu-based Linux
- CMake >= 3.16
- C++17 compiler
- Qt6 development packages (`Qt6::Core`, `Qt6::Widgets`)
- System tools: `dpkg-deb`, `dpkg-query`, `dpkg`, `apt-get`, `pkexec`

## Supported Platforms / Compatibility

QDeb is packaged as a **Debian `.deb`** and targets Debian-based distributions where Qt6 is available in the default or enabled repositories.

Expected support baseline:

- **Debian 12+**
- **Ubuntu 22.04+**
- **Linux Mint 21+** (Ubuntu 22.04 base)
- Other Ubuntu/Debian derivatives (Pop!_OS, KDE neon, etc.) with equivalent package availability

Main compatibility constraint:

- **Qt6 availability** (`qt6-base-dev` for build environments, Qt6 runtime libraries for users)

Notes:

- The package is built with standard Debian tooling (`debhelper`, `dpkg-buildpackage`) and avoids Ubuntu-only package names.
- Binary compatibility across distributions still depends on ABI/runtime library versions in the target distro.

Example dependency installation (Debian/Ubuntu):

```bash
sudo apt-get update
sudo apt-get install -y cmake build-essential qt6-base-dev
```

## Install

Download `qdeb_<version>_amd64.deb` from the [Releases](https://github.com/scarlion1/qdeb/releases) page, then:

```bash
sudo apt install ./qdeb_<version>_amd64.deb
```

## Build

```bash
cd /path/to/qdeb
cmake -S . -B build
cmake --build build -j
```

Binary output:

```text
build/qdeb
```

## Run

```bash
./build/qdeb
```

## Usage

1. Click **Browse...** and select a local `.deb` file.
2. Review package details in:
   - **Package Information**
   - **Dependencies**
   - **Included Files**
3. Click **Install** (shown as **Upgrade**, **Reinstall** or **Downgrade** when another version is already installed) or **Remove**.
4. Authenticate when prompted (via `pkexec`) for privileged operations.

## Notes

- Install command: `pkexec env DEBIAN_FRONTEND=noninteractive apt-get install -y --allow-downgrades -o Dpkg::Options::=--force-confdef -o Dpkg::Options::=--force-confold /absolute/path/to/file.deb` (plus `--reinstall` for Reinstall).
- Remove command: `pkexec apt-get remove -y <package>`.
- Dependency checks use the installed-package database, including packages that satisfy a dependency through `Provides` (e.g. the t64 transition).

## License

QDeb is free software, licensed under the **GNU General Public License v3.0 or later** — see [LICENSE](LICENSE).

The QDeb icon (`icons/`) is licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

### Debian logo and trademark

The swirl on the icon's left face is the [Debian Open Use Logo](https://www.debian.org/logos/) © Software in the Public Interest, Inc., used under its CC BY-SA 3.0 option. It has been recoloured, given an outline, and projected onto the cube face; the shape itself is unchanged.

Debian is a registered trademark owned by Software in the Public Interest, Inc. QDeb is an independent project and is not affiliated with or endorsed by the Debian project.

## Future Extensions

- Add `RpmPackageHandler`
- Richer dependency solving preview
- Optional operation logs panel
- KDE Framework integration beyond Qt Widgets
