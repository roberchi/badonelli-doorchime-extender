# INTERCOM FOR D1 MINI (ESP8266)

## Wiring

| Connection | Pin |
| --- | --- |
| INMP441 VDD | 3V3, never 5V |
| INMP441 GND and L/R | G |
| INMP441 WS | D5 |
| INMP441 SD | D6 |
| INMP441 SCK | D7 |
| Relay IN | D1 |
| Relay COM and NO | The two contacts of the remote control button |

Use short microphone wires (about 10 cm). A 100 kOhm resistor from D6 to ground is recommended. The microphone pins are fixed by the chip.

## Arduino IDE upload

1. Open Preferences and add this additional boards URL:
   `https://arduino.esp8266.com/stable/package_esp8266com_index.json`
2. Install the `esp8266` board package, version 3.1.2.
3. Select `LOLIN(WEMOS) D1 R2 & mini`, open `src/intercom_d1mini.ino`, and upload.
4. No extra libraries are required.

## Initial configuration

1. Join `Intercom-XXXX` from a phone. The network is open, with no password.
2. Open `http://192.168.4.1` if the captive portal does not open automatically.
3. Tap the home Wi-Fi in the list, enter its password and press Connect. The device restarts.
   Advanced settings are at `http://192.168.4.1/settings`.
4. After the restart, open `http://intercom.local`.
   - Username: `admin`
   - Password: `intercom1234` until you change it under Network > Portal password
5. Enter the Pushover keys and select `Test ring`.

## PlatformIO

`pio run -t upload` builds and flashes (`platformio.ini` at the repository root). The `d1_mini_debug` environment also prints microphone levels and HTTP requests on the serial port at 115200.

## Update over Wi-Fi (OTA)

- From a browser: open `http://intercom.local/update`, log in (`admin` and the portal password), choose the `.bin` file and press Upload. The `.bin` is attached to each `firmware-v…` release on GitHub, or built by `pio run`. Settings are kept.
- From PlatformIO: `pio run -e d1_mini_ota -t upload --upload-port <device IP> --upload-flags=--auth=<portal password>`.

The first installation, or a recovery after a bad update, still needs the USB cable.

## Reopen the setup network

Press RESET twice, about 1 to 2 seconds apart. The setup network closes after 10 minutes with no connected device or after another RESET.

If the portal password is forgotten, upload the firmware again with `Tools > Erase Flash > All Flash Contents`, then repeat initial configuration.

## Power or Internet loss

The settings remain saved. The device retries Wi-Fi once per minute without stopping. The local wireless chime continues to work; only iPhone, PC, and webhook notifications are unavailable.

## Tuning

From the portal while the intercom is ringing:

- Microphone level should rise clearly. If it stays at zero, check the wiring.
- Sound purity should exceed `Minimum purity` (default 0.45).
- If it does not trigger, move the microphone closer and try 0.35.
- If it triggers with empty noise, raise `Required tone changes` (for example, 8).
- Only alternating two-tone ring patterns are supported.

## Notes

- The webhook uses an unencrypted HTTP GET.
- The portal uses HTTP; keep it on the trusted home network and do not forward router ports.
- TCP port 7777 supports up to four Windows PCs.
- The microphone pauses briefly while Pushover is being contacted.

## Prebuilt firmware

```powershell
pip install esptool
esptool --port COM3 write_flash 0x0 intercom_d1mini.bin
```
