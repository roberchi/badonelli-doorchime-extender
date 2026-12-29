# Intercom chime extender: functional and technical specification

28 dic 2026 · @Roberto

## Overview

The device listens for the apartment intercom’s ringtone and repeats it on a louder wireless chime, an iPhone and Windows PCs. It is for a resident who cannot hear the intercom from every room.

A microphone sits next to the intercom, so the intercom is never opened, wired or modified. That matters because it is under warranty and managed by a third party.

The controller is a D1 mini (ESP8266). When it recognises the ringtone, it closes a relay wired across the button of the existing chime remote, then sends the network alerts. The chime works without Wi-Fi.

![Diagram: The chime path stays local; only the alerts need Wi-Fi (System overview · local chime path and network alerts)](images/chart-9ab99d8e296dd1a4.png)

*The text below describes the image above and may be incomplete or inexact.*

+ Intercom · Not modified
+ Microphone · INMP441
+ D1 mini (highlighted) · Detects the ring
+ Relay · Presses button
+ Chime · Via remote
+ Windows PCs · TCP 7777, up to four
+ Webhook · HTTP GET, optional
+ Pushover · HTTPS over Internet
+ Resident iPhone
+ Intercom → Microphone
+ Microphone → D1 mini
+ D1 mini → Relay
+ Relay → Chime
+ Pushover → Resident iPhone
+ D1 mini → Pushover: Wi-Fi
+ D1 mini → Windows PCs, Webhook

The firmware runs on a real D1 mini. Ringtone detection was tested on recordings of the real intercom with added noise, distortion and background sounds, on a PC and on the board. The web portal, over-the-air update and the alert to a Windows PC were also checked on the board. Pushover, the webhook and the relay with the real chime remote have not been tested yet; see Verification.

## Functional specification

### Requirements

| ID | The device must | How it is met |
| --- | --- | --- |
| F1 | Leave the intercom unopened and unmodified | Microphone only, no electrical connection |
| F2 | Ring the existing wireless chime | Relay contact across the remote’s button, closed for 400 ms |
| F3 | Ignore other sounds | Recognises two alternating tones, not loudness |
| F4 | Notify the resident’s iPhone | Pushover, emergency priority, repeated every 30 s for up to 120 s |
| F5 | Notify Windows PCs on the home network | Tray program showing a toast that stays until dismissed |
| F6 | Ring the chime without Wi-Fi or Internet | Detection and relay run on the device |
| F7 | Recover from a power cut with no user action | Settings are stored in flash; Wi-Fi retries once a minute, without limit |
| F8 | Be configured without editing code | Web portal, including first Wi-Fi setup |
| F9 | Reopen the setup network only on purpose | RESET pressed twice, 1 to 2 seconds apart |

### What happens when the intercom rings

1. The device recognises the ringtone after five tone changes, about 0.5 seconds after it starts.
2. The relay closes and the chime sounds.
3. Connected PCs receive the alert.
4. The webhook is called, if one is set.
5. The Pushover notification is sent, with up to three attempts.

Further rings are ignored for 10 seconds, so one visit gives one alert.

### Behaviour in abnormal conditions

| Condition | Behaviour |
| --- | --- |
| Power returns before the router is ready | The chime works at once; network alerts resume when Wi-Fi returns |
| Unstable power with repeated restarts | The setup network stays closed; only the RESET button counts |
| Wi-Fi missing during a ring | The chime sounds; the iPhone alert is dropped after three attempts, about 6 seconds |
| PC disconnected during a ring | It receives the alert if it reconnects within 60 seconds |
| Setup network left open | It closes after 10 minutes with nobody connected |
| No Wi-Fi network saved | The setup network stays open until one is configured |

## Hardware

The device runs from one 5 V USB supply rated at least 1 A. All grounds are common; the relay contact is isolated from the controller.

![Complete schematic: D1 mini pinout, microphone, relay driver, step-up and chime remote](images/image-4118b3ea01127a73.png)

### Wiring

| D1 mini pin | GPIO | Connects to | Note |
| --- | --- | --- | --- |
| D5 | 14 | Microphone WS | Fixed by the chip |
| D6 | 12 | Microphone SD | Fixed by the chip; 100 kΩ to ground |
| D7 | 13 | Microphone SCK | Fixed by the chip |
| D1 | 5 | Transistor base through 1 kΩ | 10 kΩ from base to ground keeps the relay off during start-up |
| 3V3 | – | Microphone VDD | Never 5 V |
| 5V | – | Relay coil, step-up input | 100 µF capacitor to ground |
| G | – | Common ground | Also microphone GND and L/R |

Leave D3, D4 and D8 unconnected: the chip reads them at start-up. The LED on D4 is lit while the setup network is on or the relay is closed.

### Relay driver

An NPN transistor switches the low side of the relay coil. A 1N4007 diode across the coil, banded end to the positive supply, absorbs the voltage spike when the coil turns off.

The drawing assumes a 5 V coil. For a 12 V coil, connect the top of the coil and the diode band to the step-up’s 12 V output instead of 5V.

### Chime remote

The remote is a BY001SF board normally fed by a 12 V 23A battery. The relay’s COM and NO contacts go to the two sides of its button.

⚠️ Remove the battery before connecting any supply. An alkaline battery in parallel with the step-up can leak or burst.

An MT3608 step-up supplies 12 V from the 5 V rail. Set its output with a multimeter before connecting the remote. If the remote reaches the chime at 5 V, the step-up is not needed for it.

### Parts

| Part | Specification | Qty |
| --- | --- | --- |
| Controller | D1 mini, ESP8266 | 1 |
| Microphone | INMP441, I2S digital | 1 |
| Relay | 5 V coil, one normally open contact | 1 |
| Transistor | BC337 or 2N2222, NPN | 1 |
| Diode | 1N4007 | 1 |
| Resistors | 1 kΩ, 10 kΩ, 100 kΩ | 1 each |
| Capacitor | 100 µF, 16 V or higher | 1 |
| Step-up converter | MT3608, set to 12 V | 1, if needed |
| Power supply | USB, 5 V, at least 1 A | 1 |
| Chime and remote | Existing set, remote board BY001SF | 1 |

## Sound detection

The ringtone alternates between two tones every 100 ms for about 2 seconds. The device looks for that pattern, so a loud voice or a slammed door does not match.

| Tone | Main frequency | Second frequency |
| --- | --- | --- |
| A | 600 Hz | 3000 Hz |
| B | 1200 Hz | 2400 Hz |

These values were measured from a recording of the installed intercom.

### Processing

1. Audio is sampled at 16 kHz, using the upper 16 bits of each 24-bit sample.
2. It is split into blocks of 320 samples, or 20 ms.
3. A high-pass filter at about 300 Hz removes hum and offset, then a Hann window is applied.
4. Four Goertzel filters measure the energy at the four frequencies.
5. Purity is the share of the block’s energy found at those frequencies. A block below 0.45, or quieter than the minimum level, is discarded.
6. A valid block is labelled A or B, whichever pair is stronger.
7. A tone counts if it lasted 60 to 160 ms. Five valid changes in a row trigger the ring.

Up to two unrecognised blocks in a row are tolerated; a third resets the count. A tone held longer than the maximum also resets it.

The microphone channel is chosen automatically as the louder of the two, or can be fixed in the portal.

## Firmware

The firmware is an Arduino sketch for ESP8266 core 3.1.2 and needs no extra libraries. The controller runs at 160 MHz.

| File | Responsibility |
| --- | --- |
| `intercom_d1mini.ino` | Start-up, main loop, relay, Wi-Fi recovery, double RESET |
| `config.h` | Pins, settings, storage, portal field definitions |
| `detector.h` | Ringtone detector, independent of Arduino |
| `microphone.h` | Microphone input, live levels, strongest-frequency analysis |
| `notifications.h` | PC alerts, webhook, Pushover |
| `portal.h` | Web portal: login, JSON API, setup network, firmware update |
| `app_page.h` | The portal page (HTML and script), served from flash |
| `version.h` | Firmware version |
| `certificates.h` | Root certificates used to verify Pushover |

### Order of actions

The relay is released by its own timer, so a slow network cannot hold it closed. PC alerts never wait for a slow client. The webhook and Pushover calls block the main loop, so they run last.

⚠️ While a webhook or Pushover call is in progress, the device does not listen. This lasts a few seconds and usually falls inside the 10-second pause after a ring.

### Resources

| Resource | Used by the build |
| --- | --- |
| Static RAM | 36,260 bytes |
| Flash | 518,599 bytes |

The secure connection to Pushover needs a free memory block of at least 19,000 bytes. Below that, the send is skipped and the portal reports it (“insufficient memory”).

### Settings storage

Settings are saved in flash with a checksum. If the checksum or version does not match, the device starts with the defaults. Sound, notification and relay timing changes apply at once; network, PC and relay polarity changes restart the device.

## Configuration parameters

Every setting is edited in the web portal. The tables give the portal label, its meaning and the default.

### Network

| Portal label | Meaning | Default |
| --- | --- | --- |
| Wi-Fi network | Home network name, 2.4 GHz only | Empty |
| Wi-Fi password | Home network password | Empty |
| Device name | Name used for the `.local` address | intercom |
| Fixed IP | Fixed IP; empty means automatic | Empty |
| Gateway | Required with a fixed IP | Empty |
| Subnet mask | Subnet mask | 255.255.255.0 |
| DNS | Empty means same as the gateway | Empty |
| Portal password | Password of the portal on the home network, 8 to 32 characters | Factory value; change it at first setup |

### iPhone notification

| Portal label | Meaning | Range | Default |
| --- | --- | --- | --- |
| Enable Pushover | Turns the notification on | On, off | On |
| Application token | Pushover application token | Text | Empty |
| User key | Resident’s Pushover user key | Text | Empty |
| Title | Notification title | Text | Intercom |
| Message | Notification text | Text | Someone is at the intercom |
| Priority | Normal, high or emergency | 3 options | Emergency |
| Repeat every (s) | Repeat interval, emergency only | 30–3600 | 30 |
| Stop after (s) | When repeats stop, emergency only | 30–10800 | 120 |
| Sound | Pushover sound name | Text | persistent |
| Verify server certificate | Checks that the server is Pushover | On, off | On |

### PCs and other systems

| Portal label | Meaning | Range | Default |
| --- | --- | --- | --- |
| Notify Windows PCs | Turns the PC alert on | On, off | On |
| TCP port | Port the PCs connect to | 1024–65535 | 7777 |
| Webhook | `http://` address called on each ring | Text | Empty |

If you change the port, also change it in the Windows program’s settings file. The program’s menu only changes the address.

### Sound detection

| Portal label | Meaning | Range | Default |
| --- | --- | --- | --- |
| Tone A (Hz) | Tone A, main frequency | 350–7000 | 600 |
| Tone A, second frequency (Hz) | Tone A, second frequency; 0 = unused | 0, 350–7000 | 3000 |
| Tone B (Hz) | Tone B, main frequency | 350–7000 | 1200 |
| Tone B, second frequency (Hz) | Tone B, second frequency; 0 = unused | 0, 350–7000 | 2400 |
| Minimum tone duration (ms) | Shortest valid tone | 20–2000 | 60 |
| Maximum tone duration (ms) | Longest valid tone | 40–3000 | 160 |
| Required tone changes | Tone changes needed to trigger | 2–30 | 5 |
| Minimum purity | Minimum purity; lower is more sensitive | 0.1–0.95 | 0.45 |
| Minimum level | Quieter sound is ignored | 0–0.5 | 0.0005 |
| Microphone channel | Automatic, first or second | 3 options | Automatic |

### Relay

| Portal label | Meaning | Range | Default |
| --- | --- | --- | --- |
| Relay activates with a high signal | Relay closes when D1 is high | On, off | On |
| Button press duration (ms) | How long the button is pressed | 50–5000 | 400 |
| Pause after a ring (ms) | Rings ignored after a ring | 1000–120000 | 10000 |

## Interfaces

### Windows PCs

The device is a TCP server on port 7777 and accepts up to four PCs. It sends plain text lines and reads nothing back.

| Line | When | Content |
| --- | --- | --- |
| `PING` | On connection, then every 5 s | Shows the link is alive |
| `RING <id> <age>` | On a ring | Unique ring ID and its age in seconds |

A PC that connects within 60 seconds of a ring receives that ring. The ID prevents duplicates after a reconnection.

### Windows program

`Intercom.exe` is a .NET 10 tray program for Windows 10 version 2004 or later, and Windows 11. Its icon is green when connected and grey when not.

- It connects to `intercom.local` by default; the address can be changed from its menu.
- After 15 seconds without a line it treats the link as dead, and retries every 3 seconds.
- Its menu can test the notification and start the program with Windows.
- Its menu can enable the embedded intercom ringtone instead of the standard notification sound. The option is off by default; the ringtone plays independently of Windows notification silence or Do Not Disturb.
- Settings are stored in `%AppData%\Intercom\settings.json`.

### Pushover

The device posts to `https://api.pushover.net/1/messages.json`. It tries up to three times, waiting 3 seconds between attempts. A rejected request (HTTP 4xx) is not retried, because the token or user key is wrong.

Certificate checking needs the current time, which the device gets from Internet time servers after Wi-Fi connects.

### Webhook

The device makes one HTTP GET to the configured address, with a 3-second timeout and no retry. HTTPS is not supported. If Wi-Fi is down during a ring, the call is made when Wi-Fi returns, so it can arrive late.

### Web portal

The portal is a single page. On the home network it shows a login form and, after the login, reads and writes everything through a JSON API. The API works with a token: `POST /api/login` with the portal password returns a random token, kept in the device RAM, which the page sends in the header `Authorization: Bearer <token>` on every call. A token expires after 30 minutes without use, at logout and at restart (up to four browsers can be logged in). Five wrong passwords in a row block the login for 30 seconds. Calls that change something also need the header `X-Intercom: 1`. On the setup network no login is needed, except to update the firmware.

Saving uses the API and the page does not reload, so refreshing the browser never sends the settings a second time.

| Path | Method | Login | Purpose |
| --- | --- | --- | --- |
| `/` | GET | No | On the setup network: Wi-Fi setup page. On the home network: the portal page |
| `/settings` | GET | No | The portal page (also from the setup network) |
| `/wifi` | POST | Setup network | Save the home Wi-Fi from the setup page and restart |
| `/api/login` | POST | No | Field `password`; returns `{"token": ...}` |
| `/api/logout` | POST | Yes | Forget the token |
| `/api/form` | GET | Yes | All settings with their values (secrets: only whether set), as JSON |
| `/api/save` | POST | Yes | Save settings (form-encoded fields); returns `{"ok":…, "message"/"error":…}` |
| `/api/status` | GET | Yes | Live status as JSON, including the result of the last Pushover and webhook calls |
| `/api/networks` | GET | Yes | Nearby Wi-Fi networks as JSON |
| `/api/test` | POST | Yes | Test ring through every channel |
| `/api/restart` | POST | Yes | Restart |
| `/api/reset` | POST | Yes | Erase settings and restart |
| `/api/update` | POST | Always | Firmware update: multipart upload of a `.bin` file |

The setup network is named `Intercom-` plus four characters, and its portal is at `http://192.168.4.1`. On the home network the portal is at `http://intercom.local`.

## Security and privacy

The device is meant for a trusted home network. Do not open any router port towards it.

- **Audio:** it is analysed in memory and never stored or sent.
- **Portal access:** from the home network the portal shows a login form; the password is exchanged for a token (see Web portal). The setup network is open (no password) and the portal needs no login there, so it is reachable only while the setup network is on: after a double RESET, or until a Wi-Fi network is saved.
- **Factory password:** it is the same on every device running this firmware. The portal shows a warning until it is changed.
- **Saved secrets:** the portal never sends saved passwords or Pushover keys back to the browser. They are stored unencrypted in flash, so anyone holding the device could read them.
- **Commands:** saving, testing, restarting and resetting need the login token and a custom header, so other websites cannot trigger them from a browser. The password and the token travel over plain HTTP: anyone who can capture traffic on the home network can read them. The token and the lockout after five wrong passwords only keep out casual users.
- **Firmware update:** the update needs a valid login token, also from the setup network. PlatformIO network upload (port 8266) is protected by the same password. Anyone who knows the password can install any firmware, so change the factory password.
- **Pushover:** the connection is encrypted and the server’s certificate is checked. If Pushover changes certificate authority, sending fails until the firmware is updated or the check is turned off.

Two channels are not encrypted: the portal uses HTTP, and any device on the home network can connect to port 7777 and see when the intercom rings.

## Installation and commissioning

Build and test one stage at a time, so a fault is easy to locate.

### Load the firmware

Use either method:

- **Arduino IDE:** install the `esp8266` boards package 3.1.2, select “LOLIN(WEMOS) D1 R2 & mini”, open `src/intercom_d1mini.ino` and upload.
- **Prebuilt file:** download `intercom_d1mini-x.y.z.bin` from the latest `firmware-v…` release on GitHub, then run the command below, replacing `COM3` with the actual port. Once the device is running, later versions can be installed without a cable from the portal, section Firmware update.

```
pip install esptool
esptool --port COM3 write_flash 0x0 intercom_d1mini-x.y.z.bin
```

### Commission the device

1. Connect only the microphone to the D1 mini and power it by USB.
2. Join the open `Intercom-` network from a phone. The setup page opens by itself and lists nearby networks.
3. Tap the home network, enter its password and press Connect. The device restarts. Later, open `http://intercom.local`, log in with the factory password `intercom1234` and set a new portal password under Network.
4. Open `http://intercom.local` and check that the microphone level rises when you speak.
5. Add the transistor, diode and relay. Press “Test ring” and listen for the click.
6. Set the step-up to 12 V with a multimeter, before connecting the remote.
7. Remove the remote’s battery, connect its supply and button wires, and test again.
8. Enter the Pushover keys and test the notification on the resident’s iPhone.
9. Place the microphone near the intercom speaker, keep its wires to about 10 cm, and ring the real intercom.

On the iPhone, allow Pushover’s critical alerts so they sound in silent mode.

### Install the Windows program

1. On a PC with the .NET 10 SDK, run this in the `intercom_windows` folder:

```
dotnet publish -c Release -r win-x64 --self-contained -p:PublishSingleFile=true
```

2. Copy the `publish` folder to its final location and start `Intercom.exe`.
3. Choose “Test notification”, then turn on “Start with Windows”.

If the device is on an isolated guest or IoT network, the router must allow the PC to reach it on port 7777.

### Check at the resident’s home

- [ ] Unplug and replug the device: it reconnects by itself
- [ ] Turn off the router and ring the intercom: the chime sounds
- [ ] Turn the router back on and ring again: the iPhone alert arrives
- [ ] Leave it running for two days with the TV on: no false rings

## Verification

Detection was tested on recordings, on a PC and on a real D1 mini. The web portal, the over-the-air update and the alert to a Windows PC were also checked on the board. Pushover, the webhook and the relay with the real chime are not tested yet.

### Test recordings

The folder `data/samples` holds 31 recordings built from the real intercom ringtone by `tools/make_samples.py`: 16 that contain it (`ring_*`, must be recognised) and 15 that do not (`noring_*`, must not). See the README for the list.

| Test | Result |
| --- | --- |
| Detector on the 31 recordings, on a PC (`test/run_tests.sh`) | 31 of 31 as expected. The ring is recognised 0.54 s after it starts |
| Same recordings played through a speaker to the real D1 mini (`test/device_test.py`) | 28 of 30 as expected (one recording is too quiet for a microphone and is skipped). Two ring recordings are missed, see Known limits. No false ring on the 15 other recordings. Recognised 0.6 to 0.7 s after the ring starts |
| 20 minutes of noise, speech, music and TV at different volumes, no ringtone (PC) | No false rings |
| Lowering “Minimum purity” to 0.35, on the board | No false rings on the 15 `noring_*` recordings; it did not help with the steady beep |

Noise tolerance, measured on a PC with `tools/snr_sweep.py`: the real ringtone mixed with a background, 10 random mixes each. The ratio compares the ringtone with the background: 0 dB means as loud, −6 dB means the background is twice as loud. Numbers are rings recognised out of 10.

| Background | +5 dB | 0 dB | −3 dB | −6 dB | −9 dB | −12 dB |
| --- | --- | --- | --- | --- | --- | --- |
| White noise | 10 | 10 | 6 | 0 | 0 | 0 |
| Pink noise | 10 | 10 | 10 | 10 | 2 | 0 |
| Speech | 10 | 10 | 5 | 3 | 0 | 0 |
| Music | 10 | 10 | 4 | 1 | 0 | 0 |
| TV | 10 | 10 | 9 | 2 | 0 | 0 |

In short: a ring is reliably recognised while the background is not louder than the ringtone. Place the microphone close to the intercom speaker. The recordings are synthetic imitations of speech, music and TV, not real ones.

### Tested on the real board

| Test | Result |
| --- | --- |
| Microphone | Level rises with sound; noise floor about 0.0005; the right channel is picked automatically |
| Web portal | Login with token, wrong password, lockout after five attempts, settings form, saving with and without valid values, Test ring, logout, session kept after reload (checked in Chrome and with scripts) |
| Firmware update over Wi-Fi | Installed a build from a GitHub release; settings and Wi-Fi were kept; refused without login |
| Alert to a Windows PC | The `RING` line arrives on port 7777, from a recording and from Test ring; the toast appears on the PC |
| Wi-Fi setup from a phone | Worked with the first version of the setup page. The version after the login change (page uses `/api/networks`) is not tested on the board yet |

### Tested only on an emulator or a simulated server

| Test | Result |
| --- | --- |
| Power loss, late router, single and double RESET | Passed in the emulator |
| Webhook and simulated Pushover server | Passed; a false certificate was rejected |

### Still to test

- [ ] Pushover delivery and critical alerts on the resident’s iPhone, and free memory during a real send (postponed)
- [ ] Webhook with a real receiver (postponed)
- [ ] Relay with the real chime remote: coil voltage, and the remote’s range at 5 V and 12 V (the relay is not connected yet)
- [ ] The microphone next to the real intercom, and two days with the TV and conversation in the flat
- [ ] Setup page on the setup network after the login change (double RESET)
- [ ] Windows ringtone option and icon on a real PC

### Known limits

- Only ringtones made of two alternating tones are recognised. A landing doorbell with a different sound is not.
- A background louder than the ringtone hides it (see the noise table). Echo is tolerated, but two recordings are missed on the board: the ringtone in a room with a strong echo (the tone changes get smeared), and the ringtone with a steady 1 kHz + 2 kHz beep five decibels below it. They pass on the PC and sit at the edge of what the board hears through a speaker.
- Changing the router or Wi-Fi password needs a visit, unless the new router keeps the same name and password.
- iPhone alerts missed while Wi-Fi is down are not sent later.
- The portal login and token travel over plain HTTP, see Security and privacy.

## Troubleshooting

| Symptom | What to do |
| --- | --- |
| Microphone level stays at 0 | Check the microphone wires and its 3.3 V supply |
| The intercom rings but nothing happens | Move the microphone closer, then lower “Minimum purity” to 0.35 |
| False rings | Raise “Required tone changes” to 8 |
| Relay always closed | Turn off “Relay activates with a high signal” |
| Relay clicks but the chime is silent | Check the button wires and the remote’s supply and range |
| No iPhone alert | Read the row “iPhone notification” on the portal page: it shows the last result |
| Windows icon stays grey | Enter the device’s IP address in the program instead of `intercom.local` |
| Portal password forgotten | Upload again from Arduino IDE with Erase Flash set to “All Flash Contents”, then set up from the start |
