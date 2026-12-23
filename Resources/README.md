# Resources

Tracked resource files:

- `bcd-sys/` — BCD-SYS upstream source (GPLv3), vendored from
  `https://github.com/jpz4085/BCD-SYS`.
- `ms-sys/` — ms-sys 2.8.0 source archive (GPLv2), built into the rootfs.
- `userspace-packages.txt` — current package manifest of the live rootfs.

`build.sh` downloads the Ubuntu base tarball, Ubuntu packages, and the
Subiquity snap seed on demand. Optional local caches and large build inputs
are intentionally kept outside Git in `../Kalumith-build/`:

- `../Kalumith-build/Resources/` — cached Ubuntu base tarball, `.deb`
  packages, package indexes, `snap-seed/`, old Windows boot research files,
  and the legacy BCD-SYS v2.4 source archive.
- `../Kalumith-build/legacy/` — old `agentos-bcd` builder and VM test files.
- `../Kalumith-build/build/` — generated rootfs, live-stage, initrd, and ISO.

The live system console uses kmscon, installed from the Ubuntu `kmscon`
package rather than vendored here. Its font, LXGW Bright Code, is vendored
in `../third-party/LxgwBright-Code/` under SIL OFL 1.1. See
`../third-party/README.md` for provenance and license details.
