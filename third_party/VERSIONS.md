# Third-party versions

Every piece of third-party code, pinned to one exact version with its checksum (`docs/BRIEF.md` §9.5). Change a version only in its own PR. That PR updates this table, the pin, and the library's license text in `third_party/licenses/`, in the same commit.

| Name | Version | Source | SHA-256 | Pinned in |
|---|---|---|---|---|
| SDL3 | 3.4.22 | https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz | `60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427` | `cmake/sdl3/pin.cmake` |
