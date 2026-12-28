# INTERCOM FOR WINDOWS

Supports Windows 10 version 2004 or later and Windows 11.

The .NET 10 SDK is required. From this folder, run:

```powershell
dotnet publish -c Release -r win-x64 --self-contained -p:PublishSingleFile=true
```

The executable is created at:

`bin\Release\net10.0-windows10.0.19041.0\win-x64\publish\Intercom.exe`

Copy it to a permanent folder before enabling `Start with Windows`.
On other PCs, copy the entire `publish` folder; a separate .NET installation is not required.

## Usage

Right-click the tray icon near the system clock:

- Green means connected.
- Gray means not connected.
- `Test notification` verifies Windows notifications without contacting the ESP8266.
- `Play intercom ringtone` replaces the standard notification sound with the embedded
  intercom recording. This setting is off by default and also applies to test notifications.
  The recording plays independently of Windows notification silence or Do Not Disturb.

## Troubleshooting

If the icon remains gray:

1. Update the ESP8266 firmware. In the serial monitor, verify that it reports the PC listener address.
2. In `ESP8266 address...`, replace `intercom.local` with the device IP and assign that address as a fixed DHCP reservation.
3. Confirm that the PC and ESP8266 can reach each other. When separated by another network, allow TCP traffic from the PC to the ESP8266 on port 7777.

If no toast appears, check Windows Focus Assist or Do Not Disturb settings.
