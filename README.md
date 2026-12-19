# libdmg

This library allows ordinary users to extract OS X disk images.

## Supported file types

* DMG (UDIF) files containing an Apple Disk Image.
* Apple Disk Images containing an HFS+/HFSX file system.
* HFS+/HFSX file systems (incl. file systems embedded within HFS).

This means, libdmg can extract DMG files or unpacked DMG files or a single partition carved out of the latter.

Read only access only.

## Build Requirements

| Dependency | Required version       | Notes                              |
|------------|------------------------|------------------------------------|
| GCC/Clang  | >10 (GCC), >17 (Clang) | Compiler with C++20 support        |
| CMake      | 3.23                   | Build system                       |
| pkg-config |                        | Library-agnostic package detection |
| Bzip2      |                        | Decompression                      |
| libxml2    |                        | XML (property list) parsing        |

`libdmg` requires a C++20-capable compiler, CMake >3.23 and `make` alongside the remaining dependencies mentioned above. Below are common ways to install library dependencies.

On Fedora (and derivatives):

```bash
sudo dnf install bzip2-devel libxml2-devel pkgconf
```

On Debian (and derivatives):

```bash
sudo apt-get install libbz2-dev libxml2-dev pkg-config
```

On Alpine Linux:

```bash
sudo apk add bzip2-dev libxml2-dev pkgconf
```

### Accessing resource forks

Resource forks are available via xattrs (extended attributes) or preferably under the name ````/original/filename#..namedfork#rsrc````.
