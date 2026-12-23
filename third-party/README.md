# Third-party assets

This directory contains third-party assets that are vendored into the
Kalumith repository and shipped in the live image.

## LXGW Bright Code

- Upstream: <https://github.com/lxgw/LxgwBright-Code>
- Version: `26.10.22` (release tag, also recorded in
  `LxgwBright-Code/VERSION`)
- License: SIL Open Font License 1.1 (`OFL-1.1`)
- Copyright and license text: `LxgwBright-Code/OFL.txt`
- Upstream README: `LxgwBright-Code/README.md`
- Integrity checks: `LxgwBright-Code/SHA256SUMS`
- Font files: `LxgwBright-Code/LxgwBrightCode/*.ttf`

The files are the unmodified TrueType fonts from the upstream release tag.
LXGW Bright Code is derived from Monaspace Argon, LXGW WenKai, Klee, and
related LXGW WenKai projects; `OFL.txt` contains the complete copyright
notices and the full license text. The reserved font names and the
additional web-font permission in that file apply to modified versions of
the fonts.

`build.sh` verifies `SHA256SUMS`, installs the font family into
`/usr/share/fonts/truetype/lxgw-bright-code/`, installs the license and
provenance documents under `/usr/share/doc/lxgw-bright-code/`, and rebuilds
the fontconfig cache.

## kmscon

kmscon is not vendored in this repository. It is installed from the Ubuntu
26.04 `kmscon` package as part of
`Resources/userspace-packages.txt`. The package's complete Debian copyright
file is included in the rootfs at `/usr/share/doc/kmscon/copyright`; kmscon
is primarily licensed under the Expat (MIT) license, with some components
under other licenses documented in that file.
