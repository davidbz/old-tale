# Third-party notices

Old Tale includes the third-party code and assets listed here. Each entry names the project, the exact version, the license, and where its license text lives.

The PR that adds third-party code or an asset also adds its entry here. Vendored code also gets its version and checksum in `third_party/VERSIONS.md`, which arrives with SDL3 later in M0 (`docs/BRIEF.md` §9.5).

## SDL3

- **Version:** 3.4.22 (`third_party/VERSIONS.md`)
- **Used for:** window, input, audio, and rendering. It is linked statically into `old-tale-sandbox`.
- **License:** zlib. Copyright (C) 1997-2026 Sam Lantinga. The full text is `LICENSE.txt` in the SDL3 source archive, and at https://github.com/libsdl-org/SDL/blob/release-3.4.22/LICENSE.txt.
