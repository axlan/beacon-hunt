# Beacon hunt

A scavenger hunt toy. It searches for one Bluetooth beacon at a time and shows
how close it is on a bar of 42 LEDs: the longer the bar, the hotter. The button
selects the next beacon, whose icon is on the display.

One faint LED running along the bar means the beacon is not heard at all.

It is built on [esp-pet-framework](https://github.com/axlan/eps-pet-framework),
which provides setup, settings, updates and recovery. It is a git submodule, so
after cloning this repository, run `git submodule update --init`.

## Hardware

| Part | ESP32 pin |
|---|---|
| LED data, to DIN of the first of 4 TM1926D | GPIO 13 |
| SSD1306 display, 128x64, address 0x3C | SDA 21, SCL 22 |
| Button, to ground | GPIO 27 |

Change them in the menu *Beacon hunt* of `menuconfig`.

- **Level shifter:** the TM1926D needs at least 3.5 V for a high input when it
  runs at 5 V, and an ESP32 gives 3.3 V. Use a 5 V 74HCT or 74AHCT gate for the data line.
- **LED order:** the bar follows OUTR1, OUTG1, OUTB1, OUTR2 ... OUTB4 of the
  first chip, then the next one. The last 6 outputs of the last chip have no LED. `espet cmd led index=0` lights one LED.
- **Power:** all 42 LEDs at 17 mA draw about 0.7 A in pulses, whatever the
  `brightness`, which only sets how long the pulses are.
- **Until the toy has started**, the chips light every third output (blue) by themselves.

## Your beacons

The list in `main/beacons.c` has three keys: big, medium and small. The last two have
**example names to replace**. Each beacon has a label,
an icon and one of these:

| | |
|---|---|
| `.name` | The name it advertises, in full |
| `.ibeacon` | `"uuid"`, `"uuid/major"` or `"uuid/major/minor"` |
| `.mac` | Its address. Phones and most trackers change theirs, so this does not work for them |

`espet cmd nearby` lists what is around with all three. Icons are drawn as
text in `main/icons.h`. The top quarter of the display is yellow, the rest is blue.

## Build and set up

Give the setup network a password first, or anyone near the toy can change its
settings and firmware. It opens whenever the toy has no WiFi for 3 minutes, so
always during a hunt away from home. Use 8 to 63 characters:

```sh
echo 'CONFIG_PET_SETUP_AP_PASSWORD="your password"' > sdkconfig.local
```

This file is not in git. After changing it, delete `sdkconfig` and build again.

```sh
. ./export.sh      # for idf.py and espet. Needs Docker and uv
idf.py build flash
espet setup --port $PORT
```

The port is `/dev/ttyACM0`, and the toy that `espet` talks to is `beacon-hunt-85f194`.
For others, change `export.sh`, or set `PORT` and `DEVICE_ID` before sourcing it.
`espet find` lists the IDs, and `-d` picks another toy for one command.

Later updates go over WiFi:
`espet ota build/beacon-hunt.bin`

To get a newer framework, run `git submodule update --remote`, delete `sdkconfig`
so that changed defaults apply, then build, test and commit the submodule.

## Tuning

Settings, for example `espet config set rssi_near=-50`:

| Setting | Default | Meaning |
|---|---|---|
| `rssi_far` | -95 | Signal in dBm at which the bar is empty |
| `rssi_near` | -45 | Signal at which it is full |
| `smooth_ms` | 1000 | Longer is steadier but slower |
| `lost_ms` | 5000 | Silence after which a beacon counts as out of range |
| `brightness` | 40 | 1 to 255 |

Hold the toy next to a beacon and read `espet cmd hunt` to find a good
`rssi_near`. Beacons that send several times a second work best: with one that
sends every few seconds, the bar lags.

To see the signal over time, run this. Left and right select another
beacon. Up and down change `smooth_ms` on the toy, and with it how often it publishes:

```sh
uv run --project python hunt-tui              # or with another ID
```

It needs the MQTT broker that the toy uses, as saved with `espet init`.

## MQTT and Home Assistant

Every `smooth_ms`, but at most every 200 ms, and when another beacon is selected,
the toy publishes what `espet cmd hunt` shows to `pet/<id>/hunt`:

```json
{"target":0,"label":"big key","heard":true,"rssi":-47,"percent":96,"beacons":3,"smooth_ms":1000}
```

Without a signal, `rssi` and `percent` are missing. Home Assistant finds the toy by
itself, with these entities:

| Entity | |
|---|---|
| Beacon | Which one to search for. Can be changed |
| Beacon signal | In dBm. Unknown while it is not heard |
| Closeness | 0 to 100 %, as on the bar |
| Beacon heard | On or off |

Home Assistant stores every change. To save space, exclude the signal and
closeness from its recorder, or raise `smooth_ms`.

## Tests

The matching, smoothing and drawing run on the PC, and check your beacon list:

```sh
cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests
build-tests/test_game icons   # shows the icons
```

Those of the terminal app: `uv run --project python pytest python/tests`
