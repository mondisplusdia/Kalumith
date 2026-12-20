# Resources

Tracked resource files:

- `bcd-sys/` — BCD-SYS upstream source (GPLv3), vendored from
  `https://github.com/jpz4085/BCD-SYS`.
- `ms-sys/` — ms-sys 2.8.0 source archive (GPLv2), built into the rootfs.
- `userspace-packages.txt` — current package manifest of the live rootfs.

Large build inputs are intentionally kept outside Git in
`../Kalumith-build/`:

- `../Kalumith-build/Resources/` — downloaded `.deb` packages, Ubuntu base
  tarball, package indexes, `snap-seed/`, old Windows boot research files,
  and the legacy BCD-SYS v2.4 source archive.
- `../Kalumith-build/legacy/` — old `agentos-bcd` builder and VM test files.
- `../Kalumith-build/build/` — generated rootfs, live-stage, initrd, and ISO.
