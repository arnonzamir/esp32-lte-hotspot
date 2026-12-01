# LTE Wi-Fi hotspot (Matrion ESP32 + A7670C + W5500)

A cellular Wi-Fi hotspot for someone who should never have to think about it. It connects by itself,
repairs itself, says what is going on in plain words (light, sound, a big-text web page), and can be
maintained remotely (SMS commands, automatic over-the-air updates with rollback).

## Hardware (from the Matrion schematic, 12.13.2022)

| Function | GPIO |
|---|---|
| Modem TX / RX (ESP side) | 26 / 27 |
| Modem PWRKEY (high = pressed) / NRESET (high = reset) / DTR | 2 / 5 / 25 |
| W5500 SCK / MISO / MOSI / CS / INT / RST | 14 / 12 / 13 / 15 / 4 / 17 |
| WS2812 RGB LED | 32 |
| Red LEDs (active low) | 19, 21 |
| Buzzer (passive) / vibration / relay | 23 / 22 / 16 |
| Power hold (battery operation) | 18 |

USB serial: CH9102F (`/dev/cu.usbserial-*`). Module has 8 MB flash, no PSRAM.

## What the user experiences

| Moment | Light | Sound |
|---|---|---|
| Power on | white breathing | one short beep |
| Connecting | amber breathing | - |
| Internet ready | green, dims to a faint glow after 2 min | rising 3-note chime |
| Internet lost | amber breathing | falling 2-note, once |
| Needs a person (SIM missing/refused) | red slow pulse | falling 2-note, once |
| Updating firmware | blue breathing | - |

Quiet hours (default 22:00-08:00, network time): no sounds, dimmer light.

The page at `http://192.168.4.1` (also `http://hotspot.lan`) shows one big sentence, signal, number of
devices, and two big buttons: **Fix my internet** (reconnects cellular) and **Restart the box**
(press twice). Hebrew by default, English toggle. While there is no internet, every phone that joins gets the
page automatically (captive portal).

Print the sticker from the technician page (`/admin/sticker`): a QR to join the Wi-Fi and a QR to open the page.

## Self-repair

Internet is checked for real (HTTP 204 from Google, fallback TCP to 1.1.1.1) every minute
(every 20 s while down). If it stays down:
2 min -> reconnect data session, 5 min -> modem power cycle, 15 min -> reboot (max 3 in a row, then modem
power cycle every 30 min). Loop watchdog reboots on a firmware hang.

## Wired port

Technician setting:
* **Share out** (default): DHCP server on 192.168.5.0/24, NAT to the uplink.
* **Internet in**: DHCP client; preferred uplink when it has internet, cellular is the backup.

## Technician page

`http://192.168.4.1/admin` - user `admin`, password = PIN (printed on the serial console at boot; default is
derived from the MAC). Status, settings, log, sound test, SMS test, modem power cycle, firmware upload, sticker.

## SMS remote control

Set *Owner phone* on the technician page. From that number only:
`STATUS`, `FIX` (reconnect), `MODEM` (power-cycle modem), `REBOOT`, `UPDATE` (check firmware now).
The box also texts the owner after 30 min offline, and again when it recovers.

## Firmware updates

Version is set in `platformio.ini` (`-DFW_VERSION`).

* **Over the air, automatic:** set *Firmware update manifest URL* to a JSON file:
  ```json
  {"version": "1.0.1", "url": "https://.../firmware.bin"}
  ```
  Checked nightly at 03:00 (and on SMS `UPDATE` / "Check for update now"). Installs if the version is newer.
  GitHub release assets work (`https://github.com/USER/REPO/releases/latest/download/manifest.json`).
  `tools/release.sh` builds and prepares both files.
* **Manual:** upload `.pio/build/hotspot/firmware.bin` on the technician page.
* **USB:** `pio run -t upload`.

Rollback: a newly installed firmware must reach the internet within 10 minutes, otherwise the bootloader
returns to the previous firmware automatically.

## Build

```
~/.platformio/penv/bin/pio run            # build
~/.platformio/penv/bin/pio run -t upload  # flash over USB
~/.platformio/penv/bin/pio device monitor
```

`probe/` holds the AT-command passthrough used during bring-up (`ledtest/` a light test).
