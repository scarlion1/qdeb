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
- Install and remove actions backed by `dpkg/apt` commands
- Status bar feedback, progress indicator, and error dialogs

## Architecture

- `PackageHandler` (abstract interface)
  - Defines contract for package parsing, dependency checks, file listing, and install/remove commands
- `DebPackageHandler` (concrete implementation)
  - Implements `.deb` behavior via `dpkg-deb`, `dpkg-query`, and `dpkg`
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
3. Click **Install** or **Remove**.
4. Authenticate when prompted (via `pkexec`) for privileged operations.

## Notes

- Install command: `dpkg -i` with fallback to `apt-get install -f -y` for dependency repair.
- Remove command: `apt-get remove -y <package>`.
- Dependency checks are best-effort and based on currently installed packages.

## Future Extensions

- Add `RpmPackageHandler`
- Richer dependency solving preview
- Optional operation logs panel
- KDE Framework integration beyond Qt Widgets
