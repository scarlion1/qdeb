# Releasing QDeb

Version source of truth: the top entry of `debian/changelog` — CMake, `qdeb --version`, the window title and `build-deb.sh` (`dist/qdeb_<version>_<arch>.deb`) all read it from there.

1. Add a new top entry to `debian/changelog` (e.g. `dch -v 1.2.0` or by hand, keeping the format).
2. Build the package: `./build-deb.sh` → `dist/qdeb_<version>_<arch>.deb`.
3. Commit, tag (`git tag v<version>`), push, and attach the `.deb` to the GitHub release.
