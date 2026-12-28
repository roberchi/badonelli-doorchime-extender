# Intercom chime extender

D1 mini (ESP8266) firmware in `src/ESP8266`, Windows tray program in `src/win`, specification in `docs/specs.md`. Build and flash the firmware with PlatformIO (`platformio.ini` at the root; see `src/ESP8266/README.md`).

## Versioning

Firmware and Windows software each have their own version `x.y.z` (major.minor.patch), stored in:

- Firmware: `FIRMWARE_VERSION` in `src/ESP8266/version.h` (printed on the serial port at boot)
- Windows program: `<Version>` in `src/win/IntercomWindows.csproj`

Rules:

- **Every commit increments the version** of each component it changes. Do not skip numbers and do not reuse one.
- Default increment is **patch** (`z+1`). Use **minor** (`y+1`, `z=0`) for a new feature or a change of behaviour visible to the user, and **major** (`x+1`, `y=0`, `z=0`) for incompatible changes, such as the TCP protocol on port 7777 or the stored settings format.
- Bump only the component that changed. A commit that touches only docs or tooling bumps nothing, but still gets a changelog line under "Unreleased".
- Keep the two sides compatible: if the protocol changes, bump both and say so in the changelog.

## Changelog

**Before every commit, update `CHANGELOG.md`**, then commit the version change and the changelog together with the code.

- Newest version first, format `## [firmware 0.1.1] - YYYY-MM-DD` or `## [windows 0.1.1] - YYYY-MM-DD`.
- Group entries under Added, Changed, Fixed, Removed. One short line each, saying what changed for the user and why.
- If a commit changes both components, write one section for each.
- The commit message starts with the new version, for example `firmware 0.1.1: fix Test ring button`.

## Releases

Pushing to `main` runs `.github/workflows/release.yml`. It builds the firmware (`intercom_d1mini-x.y.z.bin`) and the Windows program (`Intercom-windows-x.y.z.zip`), then creates a GitHub release `firmware-vx.y.z` or `windows-vx.y.z` for each version that has none yet, using the matching `CHANGELOG.md` section as release notes. So the changelog heading must be exactly `## [firmware x.y.z]` or `## [windows x.y.z]`, and a version must never be reused: an already released version is silently skipped.

## Documentation

When behaviour changes, update `docs/specs.md` and the READMEs in the same commit.
