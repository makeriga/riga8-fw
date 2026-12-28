# Firmware versions

## The number

The release number lives in one place: the `VERSION` file at the repo root, as `MAJOR.MINOR.PATCH`, for example `1.0.0`.

- **PATCH** (`1.0.0` → `1.0.1`): fixes only. No new screens or settings. The settings file, `.SAV` and save states stay as they were.
- **MINOR** (`1.0.x` → `1.1.0`): new features or UI changes. Settings, saves and states from any earlier `1.x` still load.
- **MAJOR** (`1.x` → `2.0.0`): something older can no longer be read. That covers the settings file, save states, the SD card layout, or the console-info block games read at `$5FF8`. A new board generation that needs its own build is also a major change.
- **Test builds** handed out before a release get a suffix: `1.1.0-rc.1`, `1.1.0-rc.2`, and then `1.1.0` once it's approved.

## The build

Every build also carries the short git hash of the commit it was built from, for example `ebd99c2`.

- `-dirty` is added when tracked files, `pico_shared` included, differ from that commit. A shipped file must never say `-dirty`.
- `nogit` means git wasn't available. A shipped file must never say that either.

Builds are reproducible: `bld.sh` sets `SOURCE_DATE_EPOCH` to the commit's time, so the build date in the firmware is the commit's. Any clean build of a commit, local or on GitHub, gives a byte-identical `.uf2` with the same sha256. Anyone can check a file against the release by building the tag.

`cmake/riga8_version.cmake` writes `build/generated/riga8/riga8_version.h` on every build, not only when CMake configures. That way the hash can't go stale.

## Where it shows

| Where | What |
|---|---|
| IESTATĪJUMI card, at the foot | `V1.0.0 EBD99C2` |
| UART log at boot (TX GPIO 28, 115200) | `RIGA-8 firmware 1.0.0 (ebd99c2)` |
| `picotool info -a <file.uf2>` or a console in BOOTSEL | `version: 1.0.0`, `build attributes: build ebd99c2` |
| The UF2 name from `./bld.sh -c 16` | `releases/RIGA8-v1.0.0-ebd99c2.uf2` (and the usual `piconesPlus_Riga8_arm.uf2`) |

## Making a release

1. Set `VERSION`, add the release to `CHANGELOG-RIGA8.md`, and commit. Commit pico_shared first if it changed.
2. Build from a clean tree with `PICO_SDK_PATH=… ./bld.sh -c 16`. Check that the name has no `-dirty`.
3. The owner tests that file on an R1.
4. After the owner's OK, push riga8-fw `main` and `riga8`, and `pico_shared-riga8`.
5. On GitHub: **Releases → Draft a new release → tag `vX.Y.Z` on `main` → Publish.** Paste the version's section of `CHANGELOG-RIGA8.md` as the text.
   - The **RĪGA-8 firmware release** workflow (`.github/workflows/release.yml`) runs only then. It builds the firmware from the tag on GitHub's own Ubuntu 24.04 with the same compiler and SDK, then attaches `RIGA8-vX.Y.Z-<hash>.uf2` and its `.sha256` to the release.
   - It stops with an error if the tag doesn't match `VERSION`, or if the build isn't clean.
   - Nothing else (pushes, pull requests, tags made without a release) starts a build.
   - The workflow that runs is the one in the tagged commit, so the tag must be on a commit that has it (1.0.0 or later).
6. Give the games repo the new commit for `qa/harness/infones/build.sh`, and note in the changelog which SD card build the release was tested with.

The SD card (games, books, metadata) is versioned separately, in the games repo. The two are matched in the changelog, not by number.
