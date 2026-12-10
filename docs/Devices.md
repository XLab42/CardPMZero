# Devices

What each reader this app supports can and can't do, and how it connects. Proxmark
devices are the primary path; the PN532 is an optional second reader.

| Device | Link | Status |
|---|---|---|
| Proxmark3 (Easy, RDV4, compatibles) | USB | **Supported** — tested on a PM3 Easy, firmware flashing included |
| Proxmark 5 | USB | **Supported** as *Proxmark 3/5 (USB)* — same Iceman interface |
| Proxmark 5 + BWM | BLE | **Supported** — found by name, no pairing, no root |
| PN532 board | USB-serial | **Simple read / write / copy** of NTAG / Ultralight (default / no-key tags) via libnfc; MIFARE Classic **read only** |
| Proxmark3 RDV4 Blue Shark | BT | Planned — the bundled client has Bluetooth (`-p bt:<addr>`) |
| Proxmark 5 + BWM | Wi-Fi | **Supported** — joins the CardputerZero's own hotspot (set up once from the BLE row); fastest wireless link |
| CardputerZero / Cap CC1101 NFC | SPI/I²C | Planned (secondary backend) |

---

## Proxmark3 (USB)

The main device. Enumerates as `9ac4:4b8f` (Iceman firmware or bootloader) and shows as
**Proxmark 3/5 (USB)**. Everything the Iceman client does works: LF and HF, `autopwn`,
sniffing, simulation, cloning, dumps. Commands run as
`proxmark3 -p <port> -f -c "<command>"` (one connection per command for now).

Firmware flashing is built in — see the README's *Flashing the Proxmark3 firmware*. The
package bundles the **PM3GENERIC** (Proxmark3 Easy) image, matched to the bundled client.

> An old-official-firmware Proxmark enumerates as `2d2d:504d` and shows **OLD FW**. Flash
> Iceman for full support.

## Proxmark 5 (USB)

Over USB the PM5 uses the same Iceman interface and the same USB id as a PM3, so it just
works under *Proxmark 3/5 (USB)*. Its firmware is **not bundled** (different platform and
FPGA), so the firmware screen reads `PM5` and declines to offer the PM3 image rather than
flashing the wrong thing. For everything PM5-specific — the BWM, battery, FPGA, recovery —
see the **[PM5 notes](PM5.md)**.

## Proxmark 5 over BLE

Needs the **BWM** (battery / wireless module). The device list scans with `bluetoothctl`
(BlueZ, no root) when it opens and on **7**, shows **SCANNING** then **FOUND** with the end
of the address, and the client then runs with `-p ble:<address>`.

- It looks for an advertised name containing "Proxmark" (the BWM default is `Proxmark5`).
- Each command reconnects, so BLE is ~3–4 s slower per command than USB.
- On battery the PM5 sleeps; press its button to wake it, then **7**.
- **BT OFF** on the row means no adapter or Bluetooth is off (`bluetoothctl power on`).
- The Linux `ble:` transport needs capabilities on the client binary (not root); the
  client prints the exact `setcap` line if it's missing. See [PM5 notes](PM5.md).

Flashing over BLE is not offered (USB only).

## Proxmark 5 over Wi-Fi (CardputerZero hotspot)

The fastest and steadiest wireless link: the CardputerZero runs its own Wi-Fi hotspot and
the PM5's BWM joins it, so it works anywhere, with no router. Measured on the device:
`hw status` ~136 KB/s and `hf search` ~4 s, with no drops (BLE: ~33 KB/s, frequent drops).

**Set up once:** pick **Proxmark 5 (BLE)**, then the first preset, **Set up & connect
Wi-Fi** (in colour). It:
1. starts a hotspot on the CardputerZero (`CardPMZero-<id>`, WPA2, 2.4 GHz; the
   CardputerZero is 10.42.0.1 and hands out addresses). The name and a random password are
   made once and kept in `~/.config/cardpmzero/pm5_wifi.conf` (readable only by you);
2. tells the PM5 to join it (`hw bwm wifi --ssid … --pwd …`, sent over BLE);
3. waits for the join (~15 s) and saves the PM5's address.

**Then:** pick **Proxmark 5 (Wi-Fi)**. Presets, My commands and the CLI run the client with
`-p tcp:<address>:18888`. The PM5 keeps the network and rejoins by itself whenever it is on
and the hotspot is up. Its presets start with **Hotspot on**, **Hotspot off** and **Wi-Fi
status**.

The row shows **NOT SET UP** (run the setup), **HOTSPOT OFF** (select the row, then Hotspot
on), **FOUND** (the PM5 is on the hotspot) or **NOT FOUND** (hotspot on, PM5 not seen: is it
on?).

- While the hotspot is on, the CardputerZero's Wi-Fi is the hotspot: it leaves your home
  network until **Hotspot off** (Ethernet is not affected).
- No sudo: NetworkManager lets the logged-in user run a hotspot. The helper is
  `/usr/share/cardpmzero/scripts/pm5-wifi.sh` (`setup`, `up`, `down`, `status`), also usable
  by hand.
- The PM5's Wi-Fi link has no password of its own: anyone on the hotspot could connect to
  it, which is why the hotspot is private (WPA2, random password).
- BLE and the hotspot share the CardputerZero's radio; once on Wi-Fi, BLE isn't needed.
- To take the PM5 off Wi-Fi: `hw bwm wifi --stop` (it goes back to BLE only).
- Flashing stays USB only. Live LF sampling needs USB too.

## PN532 (simple read / write / copy)

A small USB-C PN532 board is a cheap **13.56 MHz (HF) only** second reader, handy for basic
NTAG/Ultralight work (and reading default-key MIFARE Classic) without tying up the Proxmark.

**What it does** (the app's PN532 screen):
- **Read** a tag and save a dump to `~/cardpmzero/dumps`.
- **Write** the last dump to a tag.
- **Copy**: read one tag, swap tags, write it to another.

**Scope — deliberately small:**
- Tags with **default or no keys**. **NTAG / Ultralight**: Read, Write and Copy.
  **MIFARE Classic: Read only.**
- Why Classic is read-only: the `nfc-mfclassic` in libnfc **1.8.0** (what Debian trixie
  ships, and the latest libnfc release) has a bug in its write loop: it writes only the
  first data block of each sector, never the trailers or the other blocks, yet reports the
  card as written. Its read also stores **Key B as `000000000000`** in every trailer.
  Write Classic cards with the Proxmark (`hf mf restore`, or `hf mf cload` for a gen1a magic
  card) — see the [Guides](Guides.md#1-mifare-classic-recover-keys-dump-and-clone).
- A MIFARE Classic locked with **custom keys** is reported as such — key recovery belongs
  on the Proxmark.
- Writes **never lock** a tag: on NTAG/Ultralight the lock bytes, capability container and
  UID are always skipped, and config pages are written *open* (no password, no config
  lock) even if the source was protected. This stops a protected source (e.g. an amiibo)
  from leaving a blank target password-locked.
- Write and Copy need the **same tag type and size** (NTAG215 → NTAG215).

**What it can't do:** no LF (125 kHz) at all — no EM410x, HID Prox, Indala, T5577; no
low-level attacks, sniffing or key recovery; and (by choice) no card emulation. Those are
Proxmark jobs.

**Driver:** the standard Linux **libnfc** tools, run as a subprocess — no new driver, no
root (the operator just needs `dialout`). Install once:

```
sudo apt install libnfc-bin libnfc-examples
```

They're a package *Recommends*, not a hard dependency; the PN532 screen tells you the exact
command if they're missing. libnfc is pointed at the board per-command with
`LIBNFC_DEFAULT_DEVICE=pn532_uart:<port>`, so there's no `/etc/nfc/libnfc.conf` to edit.

> The board shows as **USB SEEN** (not FOUND) because any USB-serial bridge (CH340, CP210x,
> FTDI, …) looks the same until the app talks to it. Selecting the row opens the PN532
> screen, which confirms the chip on the first Read.
