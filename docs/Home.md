# Card_PM_Zero — documentation

A keyboard-driven RFID/NFC tool for the **M5Stack CardputerZero**. It's a small
320×170 LVGL front end that drives the official
[Proxmark3 Iceman client](https://github.com/RfidResearchGroup/proxmark3) (bundled),
with simple NFC read/write/copy over a PN532 on the side. **All the RFID work is the
Iceman project's** — this app just makes it keyboard-friendly on the CardputerZero.

> For use only with tags and systems you own or are authorized to test.

## Start here

- **[README](../README.md)** — what it is, the hardware table, **install**, the screens
  and **flashing** the Proxmark firmware. Read this first.

## Guides

- **[Guides & walkthroughs](Guides.md)** — recover keys and clone a MIFARE Classic with
  `autopwn`, clone LF cards to a T5577, read/write NTAG & Ultralight. Real commands, with
  which card types each needs.
- **[Devices](Devices.md)** — each reader (Proxmark3, Proxmark 5 USB/BLE/Wi-Fi, PN532) and
  what it can and can't do.
- **[Troubleshooting](Troubleshooting.md)** — device not found, firmware mismatch, BLE,
  PN532, where dumps and settings live.

For the Proxmark 5 itself (its BWM, battery, flashing and recovery), see Iceman's official
[PM5 guides](https://github.com/RfidResearchGroup/proxmark3/tree/master/doc/md/PM5_Start_Here).
