# Troubleshooting

Common problems and what to do, by symptom.

## The Proxmark shows NOT FOUND

- Plug it into the CardputerZero's USB-C port by cable and wait ~1.5 s (the list
  rescans automatically). Press **7** to rescan now.
- Check the operator is in the `dialout` group (serial-port access):
  ```
  groups                       # should list "dialout"
  sudo usermod -aG dialout <user>
  sudo reboot                  # once, for the group to take effect
  ```
- A different reader (e.g. a PN532) selected does not block the Proxmark — they are
  separate rows. The Proxmark row must say **FOUND**.

## OLD FW on the Proxmark row

The device enumerates as a Proxmark but with the *old official* firmware, not Iceman.
Most commands in this app assume Iceman. Flash Iceman from **Settings > Proxmark3
firmware**, or update it yourself, then reconnect.

## "Capabilities structure version … (v13 != v11)" / firmware-mismatch warning

The bundled client and the firmware on your Proxmark came from different Iceman
versions. The app shows *Client and firmware differ: Settings > Proxmark3 firmware*.
Fix it by flashing the bundled firmware (which always matches the bundled client) from
**Settings > Proxmark3 firmware**. Background: the client refuses to talk to a device
whose capabilities version differs, and warns when the ARM source hash differs.

## Firmware screen won't flash

- **"No Proxmark on USB"** — flashing only ever targets a real Proxmark on USB. A PN532
  or other reader that happens to be selected is ignored; plug a Proxmark in by cable.
- **"Flashing needs USB"** — a device over BLE is selected. Flashing is USB-only; plug
  the Proxmark in by cable and pick it under *Proxmark 3/5 (USB)*.
- **"No firmware for this model"** — the app only bundles the PM3 Easy / generic image
  (`PM3GENERIC`). An RDV4 or PM5 lands here, and so does a board whose `hw version` ends
  with **"FPGA firmware... chip mismatch"**: it calls itself *PM3 GENERIC* but its FPGA is
  not the XC2S30 that image is built for (an iCopy-X or PM3 Ultimate). Flashing it would
  load the wrong FPGA bitstream, so flash those from a computer with their own platform.
- The flash can't be interrupted (ESC and hold-ESC are ignored) until it finishes — this
  is deliberate. Keep the Proxmark plugged in and the CardputerZero powered.

## The Proxmark stopped answering after a flash (bricked OS)

Only the OS is ever written, never the bootloader, so a generic PM3 (Easy) can recover:
unplug it, **hold its button**, plug it back in (keep holding), then press **ENTER twice**
on the firmware screen. Release when it says Done. Devices whose USB serial carries an
external-flash id (`iceman__<id>`: RDV4, PM5, iCopy-X, Ultimate) must be recovered from a
computer — for the PM5, see Iceman's
[PM5 guides](https://github.com/RfidResearchGroup/proxmark3/tree/master/doc/md/PM5_Start_Here)
for DFU recovery. A device that doesn't answer
can't be identified, so recovery is only for a board you *know* is a PM3 Easy / generic —
never an iCopy-X or PM3 Ultimate, whose FPGA needs a different image.

## Proxmark 5 over BLE

- The row shows **SCANNING**, then **FOUND** with the end of the address. Press **7** to
  scan again. On battery the PM5 sleeps — press its button to wake it, then **7**.
- **BT OFF** on the row: no Bluetooth adapter, or it's off. Turn it on:
  `bluetoothctl power on`.
- BLE commands take ~3–4 s longer than USB because each command reconnects. A persistent
  session is planned.
- The app looks for an advertised name containing "Proxmark" (the BWM default is
  `Proxmark5`). If you renamed it with `hw bwm name`, keep "Proxmark" in the name.
- Linux `ble:` transport needs capabilities on the client binary (not root). If a BLE
  command fails to open the link, the client prints the exact `setcap` line to run.

## PN532 troubleshooting

- The row shows **USB SEEN** when any USB-serial bridge (CH340, CP210x, …) is plugged in.
  That's the PN532 board; selecting it opens the read/write/copy screen.
- **"nfc-* not found"** — install the libnfc tools once:
  ```
  sudo apt install libnfc-bin libnfc-examples
  ```
- **"The tag is a different size from the dump"** — Write and Copy need the same tag type
  and size (NTAG215 → NTAG215). Use a matching blank.
- **"The tag on the reader is X, but the dump is Y"** — the tag kind doesn't match the
  saved dump's kind. Put the right kind of tag on the reader.
- A MIFARE Classic locked with custom keys is reported as such: key recovery belongs on
  the Proxmark, not the PN532.
- **"Writing MIFARE Classic needs the Proxmark"** — Classic is read-only on the PN532: the
  libnfc 1.8.0 `nfc-mfclassic` writes only one block per sector (see
  [Devices](Devices.md#pn532-simple-read--write--copy)). Write the dump with the Proxmark.
  The PN532's Classic dumps also hold Key B as `000000000000`.

## Dumps, keys and settings — where they live

| Path | What |
|---|---|
| `~/cardpmzero/dumps/` | Everything the client saves: dumps, keys, traces |
| `~/.config/cardpmzero/my_commands.txt` | My commands, one per line |
| `~/.config/cardpmzero/cardpmzero.conf` | Per-user settings (dark mode) |
| `/usr/share/cardpmzero/pm3/` | Bundled client, resources and firmware |

## Reinstall / update the app

```
sudo apt install ./cardpmzero_<version>_rev1_arm64.deb
```

`apt` (not `dpkg -i`) so it pulls any missing libraries. The first install needs
internet. Settings and saved commands in `~/.config/cardpmzero/` are kept across
reinstalls.
