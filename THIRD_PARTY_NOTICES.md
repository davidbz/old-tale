# Third-party notices

Old Tale includes the third-party code and assets listed here. Each entry names the project, the exact version, the license, and where its license text lives.

The PR that adds third-party code or an asset also adds its entry here. Vendored code also gets its version and checksum in `third_party/VERSIONS.md` (`docs/BRIEF.md` §9.5).

## SDL3

- **Version:** 3.4.22 (`third_party/VERSIONS.md`)
- **Used for:** window, input, audio, and rendering. It is linked statically into `old-tale-sandbox`.
- **License:** zlib. Copyright (C) 1997-2026 Sam Lantinga. The full text, and every notice below, is in `third_party/licenses/SDL3-3.4.22.txt`.
- **Bundled code that SDL3 compiles in.** These parts carry their own licenses, and each asks for its notice in binary distributions:
  - `src/video/yuv2rgb` is under BSD-3-Clause.
  - `src/hidapi` is under BSD-3-Clause, chosen from its three license options. The libusb/hidapi Team copyright header is included too.
  - `src/events/imKStoUCS.c` and `src/video/x11/edid-parse.c` are under MIT.
  - `src/video/x11/xsettings-client.c` is under an HPND-style license.
  - The code that SDL3 generates from Wayland protocol files is under MIT, with one copyright notice per protocol.
  - `src/libm` carries the Sun Microsystems notice. It may be linked on some platforms, and the notice is kept on all of them.

## The notices file that ships with the sandbox

The build writes `THIRD_PARTY_NOTICES.txt` next to `old-tale-sandbox`. It holds this file, followed by every license text in `third_party/licenses/` (`cmake/third_party_notices.cmake`). Every CI artifact includes it.

The license texts are committed copies, taken once from each library's release archive. The build never reads third-party source (`AGENTS.md`: third-party code is a black box). The PR that bumps a library's version also updates its license file.
