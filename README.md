# Card_PM_Zero

> **Full disclosure:** I use AI to help review code, design screen layouts and write
> documentation. It helps me turn my notes into something presentable, and makes it
> possible for this project to be public.

A keyboard-driven RFID/NFC app for the **M5Stack CardputerZero** that runs the official
[Proxmark3 Iceman client](https://github.com/RfidResearchGroup/proxmark3) underneath, with
the client and a matching firmware bundled. All the RFID magic is theirs: see
[Credits](#credits).

> Early release. For use at your own risk only; with tags and systems you own or are authorized to test.

## What it does

- **Proxmark3** (Easy and compatibles) over USB: one-key presets, a full CLI, your own saved
  commands, and **firmware flashing from the app**.
- **Proxmark 5** over **USB, BLE and Wi-Fi** (Wi-Fi through the CardputerZero's own hotspot,
  set up with one key).
- **PN532** boards over USB: simple read / write / copy of default NTAG and Ultralight tags,
  MIFARE Classic read.

| Device | Link | Status |
|---|---|---|
| Proxmark3 (Easy, RDV4 and compatibles) | USB | **Supported** (tested on a PM3 Easy, firmware flashing included) |
| Proxmark 5 | USB | **Works** as *Proxmark 3/5 (USB)*; firmware not bundled |
| Proxmark 5 with the BWM (battery / wireless module) | BLE | **Works, but tends to drop the connection** (the BWM is still in beta). Found by name, no pairing, no root. **Wi-Fi is recommended** |
| Proxmark 5 with the BWM | Wi-Fi | **Works, recommended**: joins the CardputerZero's hotspot, ~4x faster than BLE, steady link |
| PN532 boards (USB-C) | USB-serial | NTAG / Ultralight read, write, copy; MIFARE Classic read only |
| Proxmark3 RDV4 Blue Shark, CardputerZero NFC hardware | BT / SPI / I²C | Maybe one day |

## Install

1. Download `cardpmzero_<version>_rev1_arm64.deb` from the
   [latest release](../../releases/latest).
2. Copy it to the CardputerZero (USB stick, or `scp`) and install. The first install needs
   internet so `apt` can fetch any missing libraries:
   ```bash
   sudo apt install ./cardpmzero_<version>_rev1_arm64.deb
   sudo usermod -aG dialout $USER   # once: access to the Proxmark's serial port
   sudo reboot                      # once, after the usermod
   ```
3. Open **Card_PM_Zero** from the launcher and plug in the Proxmark.

For the PN532, also install the libnfc tools once: `sudo apt install libnfc-bin libnfc-examples`.

## Use

Labels above the number keys 4-8 change per screen. The arrow keys move up and down (in the CLI, left and right to scroll),
Enter selects, short **ESC** goes back, **hold ESC** exits, **fn+H** shows help.

| Screen | What it does |
|---|---|
| **Select hardware** (start) | Every reader with live status (FOUND / NOT FOUND / OLD FW / USB SEEN). Last row: **Settings** |
| **Presets** | One-key commands (`hw version`, `auto`, `lf search`, `hf search`, autopwn, ...). Shows a short summary; **7** switches to the full client log |
| **CLI** | Type any client command; Up/Down history, Left/Right scroll, ESC stops a running command |
| **My commands** | Your saved commands, one key to run; **Manage** to add, delete, reorder |
| **Settings** | Dark mode, which client is used, **Proxmark3 firmware**, credits, version |

Long commands (`hf mf autopwn`, sniffing, simulation) run as long as they need; **ESC stops
them** cleanly. Everything the client saves lands in `~/cardpmzero/dumps/`.

Walkthroughs for real tasks (recover keys and clone a MIFARE Classic, clone LF cards to a
T5577, NTAG copy) are in the **[Guides](docs/Guides.md)**.

### Proxmark 5 wireless

- **BLE**: pick **Proxmark 5 (BLE)**; the list scans on open and on **7**. Press the PM5's
  button to wake it on battery. BLE tends to drop the connection on bigger replies (the BWM
  is still in beta), so use it mainly to set up Wi-Fi.
- **Wi-Fi (recommended)**: on the BLE row, run the first preset **Set up & connect Wi-Fi** (in colour)
  once. It starts a hotspot on the CardputerZero and has the PM5 join it. Then pick
  **Proxmark 5 (Wi-Fi)**. While the hotspot is on, the CardputerZero leaves your home Wi-Fi.

More in [Devices](docs/Devices.md)

## Flashing the Proxmark3 firmware

**Settings > Proxmark3 firmware** flashes the firmware bundled in the package, built from
the same Iceman commit as the bundled client, so the two always match.

1. The app reads the Proxmark (`hw version`) and shows its model and firmware next to the
   app's. It only offers an image built for that model (today `PM3GENERIC`, the PM3 Easy).
2. **ENTER**, then **ENTER again** to confirm. The Proxmark reboots into its bootloader, the
   OS is written and it reboots. No button pressing needed.
3. Afterwards it reads `hw version` again and compares.

Only the OS is written, **never the bootloader**, so the Proxmark can always be recovered.
Keep it plugged in and the CardputerZero powered; ESC is ignored while flashing.

**If the Proxmark no longer answers:** unplug it, hold its button and plug it back in, keep
holding, then press ENTER twice on the firmware screen. Release when it says Done.

When the client and firmware are out of step, the app says *Client and firmware differ:
Settings > Proxmark3 firmware*. Flashing is USB only; the PM5's firmware is not bundled.

## Documentation

- **[Guides & walkthroughs](docs/Guides.md)** · **[Devices](docs/Devices.md)** ·
  **[Troubleshooting](docs/Troubleshooting.md)**

## Building

Based on [CardputerZero/Template](https://github.com/CardputerZero/Template) (LVGL + CMake).
CI builds the arm64 `.deb` on every push (`.github/workflows/build.yml`): the Proxmark3
client and firmware are built from source (`scripts/`) at the Iceman commit set by
`PM3_VERSION`, the host unit tests in `tests/` run, then the app is cross-compiled and
packaged. The Template's README covers the desktop simulator and manual builds.

## Credits

Card_PM_Zero is only a front end. Everything it can do with tags comes from the
**Proxmark3 Iceman** project by [Iceman (@iceman1001)](https://github.com/iceman1001), the
[RfidResearchGroup](https://github.com/RfidResearchGroup) and the many people who
contribute to it: <https://github.com/RfidResearchGroup/proxmark3>. Huge thanks to that
amazing team. If this app is useful to you, go star their repo, read their
[wiki](https://github.com/RfidResearchGroup/proxmark3/wiki) and support their work.

The Proxmark3 client and firmware in the package are built **unmodified** from their source;
each build records the exact commit it came from.

Also built on the CardputerZero app template and [LVGL](https://lvgl.io).
By XEMON at XLab42.

## License

MIT, see [`LICENSE`](LICENSE). You may use, change and share this code, including in your
own projects, as long as you keep the copyright notice (credit to XLab42 and the
CardputerZero Template authors).

The Proxmark3 client and firmware bundled in the package are separate programs by the
[RfidResearchGroup](https://github.com/RfidResearchGroup/proxmark3) under **GPL-3.0**. Their
source is that project at the commit in `PM3_VERSION` (`.github/workflows/build.yml`), built
with the scripts in [`scripts/`](scripts). The license and credits ship in
`/usr/share/doc/cardpmzero/proxmark3/`.
