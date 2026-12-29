# Changelog

Firmware and Windows program are versioned separately. Rules are in `CLAUDE.md`.

## Unreleased

### Added
- Recognition tests: 31 recordings in `data/samples/` (built by `tools/make_samples.py` from the real ringtone, with noise, distortion, echo and background sounds), `test/run_tests.sh` (firmware detector on a PC, also run by the workflow), `test/device_test.py` (plays them to the real board) and `tools/snr_sweep.py` (noise tolerance).
- `docs/specs.md` updated with the real test results and known limits; README sections on testing and on the unsigned Windows package.
- MIT `LICENSE`, and the author contact in the README.
- Root `README.md` describing the project.
- Each GitHub release now carries both the firmware `.bin` and the Windows zip.
- `password.txt` is ignored by git, for local notes about the portal password.
- GitHub Actions pipeline (`.github/workflows/release.yml`): builds the firmware and the Windows program on every push and pull request, and on `main` publishes a GitHub release for each component whose version has no release yet.

## [firmware 0.4.0] - 2026-12-29

### Added
- The portal shows the result of the last Pushover and webhook calls (for example "sent", "rejected (HTTP 400)", "Wi-Fi disconnected"), as the troubleshooting guide already said.

## [firmware 0.3.0] - 2026-12-29

### Added
- Login page for the portal instead of the browser's own password prompt (which did not work on some browsers). The password is exchanged for a token that the page sends with every request. Tokens expire after 30 minutes without use; five wrong passwords block the login for 30 seconds.
- JSON API under `/api/` (login, logout, form, save, status, networks, test, restart, reset, update).

### Changed
- Saving the settings no longer reloads the page: it is a REST call and the result appears as a message, so refreshing the browser cannot send the settings again.
- The portal page is now a single static page that builds the settings form from the API. The old paths `/save`, `/status`, `/test`, `/restart`, `/reset`, `/networks` and `/update` are gone, as is the user name `admin`.
- Firmware update moved into the portal page (section Firmware update), with a progress bar.

## [firmware 0.2.1] - 2026-12-29

### Changed
- Comments in English on all source files. No change in behaviour: the compiled code is the same size as 0.2.0.

## [windows 0.2.1] - 2026-12-29

### Changed
- Comments in English on all source files.
- The menu item and dialog "ESP32 address" are now called "Device address" (the device is an ESP8266).

## [firmware 0.2.0] - 2026-12-28

### Added
- Over-the-air update. Portal page `/update` (login required) installs a `.bin` file, for example the one attached to a GitHub release; settings are kept. PlatformIO can also upload over the network with the `d1_mini_ota` environment, using the portal password.
- The portal shows the installed firmware version.

## [windows 0.2.0] - 2026-12-28

### Added
- Menu option "Play intercom ringtone": plays the embedded intercom recording instead of the standard notification sound, even when Windows notifications are silenced. Off by default.
- Application icon and a bell logo in the notification.

## [firmware 0.1.0] - 2026-12-28

First version tested on a real D1 mini with the INMP441 microphone and the recorded intercom ringtone.

### Added
- PlatformIO project (`platformio.ini`) with a `d1_mini_debug` environment that prints microphone levels and HTTP requests on the serial port.
- Setup page on the setup network: list of nearby Wi-Fi networks, password field and Connect button. Advanced settings moved to `/settings`.
- Firmware version printed at boot.

### Changed
- The setup network `Intercom-XXXX` is now open, without a password. The portal password protects only the home network.
- The factory-password warning is shown only on the home network.
- Test ring from the portal is no longer suppressed by the 10-second pause after a ring.
- Portal buttons restyled; the Test ring button is highlighted.

### Fixed
- Build failure on ESP8266: the `PI` constant clashed with the Arduino macro.
- Portal page was cut off after the status card (empty chunk ended the response), so the settings form and live values never appeared.
- Test ring, Restart and Reset buttons did nothing in current browsers: the `command` function name clashed with the button's own `command` property.

## [windows 0.1.0] - 2026-12-28

### Added
- Version number set in the project file. No code change; the toast on a ring and on "Test notification" was confirmed on a real PC.
