# Intercom chime extender

Repeats the ringtone of an apartment intercom on a louder wireless chime, on an iPhone and on Windows PCs, without opening, wiring or modifying the intercom.

A small microphone placed next to the intercom listens for its ringtone. A D1 mini (ESP8266) recognises the pattern, closes a relay across the button of an existing wireless chime remote, and then sends network alerts.

![System overview](docs/images/chart-9ab99d8e296dd1a4.png)

## Features

- **No changes to the intercom.** Microphone only, no electrical connection.
- **Ignores other sounds.** It does not look at loudness: it recognises two alternating tones (600/3000 Hz and 1200/2400 Hz, switching every 100 ms). Voices, slammed doors and steady beeps do not match. The frequencies are settings, so other two-tone ringtones can be supported.
- **Works without Wi-Fi or Internet.** Detection and the chime relay run on the device; only the alerts need the network.
- **Alerts:** Windows toast notification (tray program), iPhone push notification through [Pushover](https://pushover.net) (emergency priority, repeated until acknowledged), optional HTTP webhook.
- **Configured from a web page**, including the first Wi-Fi setup from a phone. No code editing.
- **Self-recovering.** Settings are kept in flash; after a power cut it reconnects to Wi-Fi by itself.
- **Firmware update over Wi-Fi** (OTA) from the same web page.

## How it works

The microphone (INMP441, I2S) is sampled at 16 kHz and split into 20 ms blocks. Four Goertzel filters measure the energy at the four ringtone frequencies, and each block is labelled tone A, tone B or unknown. Five valid changes between A and B in a row count as a ring, about half a second after it starts. Then, in this order: the relay closes for 400 ms, connected PCs are notified, the webhook is called, and Pushover is contacted. Further rings are ignored for 10 seconds, so one visit gives one alert.

Details, wiring, parameters and test results are in [`docs/specs.md`](docs/specs.md).

## Repository layout

| Path | Contents |
| --- | --- |
| `src/ESP8266/` | Firmware (Arduino sketch for the D1 mini, no extra libraries). See its [README](src/ESP8266/README.md). |
| `src/win/` | Windows tray program (.NET, Windows 10 2004 or later). See its [README](src/win/README.md). |
| `docs/` | Specification, schematic (PDF) and diagrams. |
| `data/` | A recording of the intercom ringtone, used to develop and test the detector. |
| `platformio.ini` | PlatformIO project for building and flashing the firmware. |
| `.github/workflows/` | Build and release pipeline. |
| `CHANGELOG.md` | Changes per version. |

## Hardware

| Part | Notes |
| --- | --- |
| D1 mini (ESP8266) | Controller |
| INMP441 | I2S microphone, powered at 3.3 V |
| 5 V relay, NPN transistor (BC337 / 2N2222), 1N4007 diode, resistors, 100 µF capacitor | Relay driver |
| MT3608 step-up | Only if the chime remote needs 12 V |
| Existing chime and remote | Tested design: remote board BY001SF |

Wiring: microphone WS to D5, SD to D6, SCK to D7; relay driver on D1. The full list of parts and the schematic are in [`docs/specs.md`](docs/specs.md) and [`docs/schematic_intercom_d1mini_en.pdf`](docs/schematic_intercom_d1mini_en.pdf).

> Warning: remove the battery of the chime remote before connecting its supply to the step-up. Two power sources in parallel can make a battery leak or burst.

## Quick start

### 1. Flash the firmware

Download `intercom_d1mini-x.y.z.bin` from the [latest release](../../releases/latest) and write it to the D1 mini:

```
pip install esptool
esptool --port COM3 write_flash 0x0 intercom_d1mini-x.y.z.bin
```

Or build and upload it yourself with [PlatformIO](https://platformio.org): `pio run -t upload`.

### 2. Connect it to Wi-Fi

1. Power the D1 mini. Join the open Wi-Fi network `Intercom-XXXX` from a phone; a setup page opens by itself (otherwise go to `http://192.168.4.1`).
2. Pick your 2.4 GHz home network, enter its password and press Connect.
3. Rejoin your home network and open `http://intercom.local` and log in with the password `intercom1234`. **Change the portal password** under Network.
4. Check that the microphone level rises when you speak, then press **Test ring**.

To reopen the setup network later, press RESET twice, 1 to 2 seconds apart.

### 3. Optional alerts

- **iPhone:** create an account and an application at pushover.net, and enter the *application token* and *user key* in the portal.
- **Windows:** download `Intercom-windows-x.y.z.zip` from the release, unzip it, start `Intercom.exe` and choose "Start with Windows". The program connects to `intercom.local` on TCP port 7777.

#### About the Windows download: it is not code-signed

`Intercom.exe` is not signed with a code-signing certificate (they are paid and tied to an identity), so Windows treats it as an unknown program:

- **SmartScreen** may show "Windows protected your PC" the first time. Choose **More info**, then **Run anyway**. You can avoid the warning by right-clicking the downloaded `.zip` → Properties → tick **Unblock** → OK, *before* extracting it.
- Some antivirus programs flag unsigned, self-contained single-file programs. If yours does, build the program yourself instead (see Development): the source is in `src/win` and is a few hundred lines.
- Every release is built by the public workflow in `.github/workflows/release.yml` from the code in this repository, so the file can be traced to its source. Do not run copies of the program from other places.

### 4. Updating

Download the new `.bin` from the release and install it from the portal (`http://intercom.local`, section Firmware update). Settings are kept.

## Testing

Ringtone detection is tested on 31 recordings in `data/samples/`, all derived from the real intercom ringtone in `data/` (the script `tools/make_samples.py` builds them again, identically):

- `ring_*` must be recognised: the original, 40 dB quieter, with white or pink noise as loud as the ring, hard clipping and soft distortion, a small speaker, hum and DC offset, over speech, music, TV and an appliance beep, in a room with echo, and in the middle of 10 s of TV.
- `noring_*` must not trigger: silence, loud noise, speech, music, TV, steady tones at the ringtone frequencies, the same tones alternating too slowly or too quickly, a ringtone cut after 0.3 s, a door slam, a frequency sweep and two other doorbell sounds.

Two tests use them:

| Command | What it does |
| --- | --- |
| `test/run_tests.sh` | Runs the firmware's own detector (`detector.h`) on every recording. Needs only `g++`. Also runs in the GitHub workflow. |
| `python3 test/device_test.py --host <device IP>` | Plays every recording through the computer's speakers and checks, on port 7777, what the real device does. Place the microphone close to the speakers. |

`python3 tools/snr_sweep.py` measures how loud a background can be before the ring is missed. Results are in `docs/specs.md`.

## Development

- Firmware: `pio run` builds, `pio run -t upload` flashes over USB. The `d1_mini_debug` environment also prints microphone levels on the serial port (115200 baud).
- Windows program: `dotnet publish src/win -c Release -r win-x64 --self-contained -p:PublishSingleFile=true` (.NET 10 SDK).
- The detector (`src/ESP8266/detector.h`) does not depend on Arduino and was developed against the recording in `data/`.
- Every commit bumps the version of the component it changes and updates `CHANGELOG.md`; pushing to `main` builds both programs and publishes GitHub releases. See [`CLAUDE.md`](CLAUDE.md) for the rules.

## Security

The device is meant for a trusted home network. Do not forward any router port to it.

- Audio is analysed in memory and never stored or sent.
- The portal and the TCP alert port (7777) are not encrypted. Any device on the home network can connect to port 7777 and see when the intercom rings.
- The portal login is a password exchanged for a token, over plain HTTP: it keeps out casual users, not someone who can capture traffic on your network.
- The setup network is open, but only exists after a double RESET or while no Wi-Fi is saved.
- The factory portal password is public (it is in this repository): change it at first setup. Anyone who knows it can change settings and install firmware.
- Saved passwords and Pushover keys are stored unencrypted in the device flash.

More in the Security section of [`docs/specs.md`](docs/specs.md).

## Status and limits

Tested on a real D1 mini with a recording of the intercom: ringtone detection, the web portal, notifications to a Windows PC, and over-the-air update. Not yet verified: Pushover delivery, false alarms with TV or conversation, and the relay with the real chime remote. Only ringtones made of two alternating tones are recognised.

## License and author

Released under the [MIT License](LICENSE).

Author: Roberto Chinelli. For questions or problems, open an [issue](../../issues).
