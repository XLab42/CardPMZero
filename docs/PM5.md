# Proxmark 5 — notes / need to know

Everything worth knowing to support the **Proxmark 5 (PM5)** and its **BWM** (battery /
wireless module) in this app, now and later. The PM5 is **not a faster PM3** — it's a
ground-up wireless rebuild that happens to speak the same client protocol over USB.

> In this app today: the PM5 works over **USB** (as *Proxmark 3/5 (USB)*) and over **BLE**
> (with the BWM). Its firmware is **not bundled** (different platform + FPGA), so the
> firmware screen declines to flash it. Everything below is reference for use and for future
> work.

## At a glance

| | PM5 |
|---|---|
| MCU | Artery **AT32F437** Cortex-M4F, 288 MHz, 1 MB flash |
| FPGA | Gowin **GW1N-UV4** (4608 LUTs), boots from its own flash |
| Memory | BigBuf ~381.8 KB (≈8× RDV4), 2 MB SPI flash |
| LF | 125 / 134 / 250 / 375 / 500 kHz, tuned over I²C |
| HF | 13.56 MHz |
| USB id | **9ac4:4b8f** — same as a PM3 (told apart only by firmware). DFU = **2e3c:df11** |
| First release with PM5 | v4.23346 "Frosty Lemon" (most PM5 work is on master) |

Two consequences of the FPGA having its own flash: there's **one all-in-one bitstream**
(no HF/LF swap) and **no 2–4 s FPGA load at boot**.

**Two USB-C ports, and the difference matters for flashing:**
- **Orange tongue, button side** — the main USB (MCU USB2). Flash here.
- **Black tongue, side** — the **CEP** (extended port): Flipper module, PM5-to-PM5 link,
  USB host.

UHF (860–960 MHz) is marketed but is a planned add-on with no code yet.

## The BWM (battery / wireless module)

A plug-in board: **ESP32-C2** (Wi-Fi 4 + BLE 5; no classic Bluetooth), a **BQ27427** fuel
gauge, an **AW32001E** charger, and a Li-ion cell. Sold separately (~EUR 99).

- The firmware recognises **only the ESP32-C2**.
- A firmware built **without `PLATFORM_EXTRAS=BWM` is a plain PM5** with none of the
  battery / BLE / Wi-Fi commands, so a PM5 build for this app must pass that flag.
- The module has **dual OTA slots**, so over-the-air firmware updates are low-risk.
- `hw status` shows `V5 on ESP32-C2, link 1.5 Mbps, BLE off`. A bare **`1`** means the
  module still runs **factory (pre-V2) firmware** — update it with `hw bwm upgrade` over USB
  at ≥50% charge. (The bundled client at the app's pin already carries BWM **V5**.)

## BLE and Wi-Fi

**BLE is open by default** — custom GATT service `0xAE86`, data characteristic `0xAE88`
(not the Nordic UART service), advertised as "Proxmark5". No pairing out of the box, so
**anyone in range can connect and run any command**. (Turning on passkey pairing — default
`123456` — most likely breaks the Linux `ble:` transport, so leave it off for this app.)

- Linux connects with `-p ble:<mac|name>`; the client must be built against BlueZ
  (`libbluetooth-dev`, which this app's build does). A **by-name** scan also needs
  `CAP_NET_RAW`/`CAP_NET_ADMIN` — grant once with `setcap`, **re-applied after every rebuild**
  that replaces the binary. The client prints the exact command if it's missing.

**Wi-Fi is station-only, 2.4 GHz**, with a TCP server on port **18888**:
```
hw bwm wifi --ssid <ssid> --pwd <pass>        # configure
proxmark3 -p tcp:<ip>:18888                    # connect
```
Default country code "01" allows channels 1–11 only (a European AP on ch 12/13 may be
invisible). The Wi-Fi server has no documented authentication either — treat both links as
open to the whole LAN / airspace.

**In this app:** the PM5 joins the CardputerZero's own hotspot — see
[Devices](Devices.md#proxmark-5-over-wi-fi-cardputerzero-hotspot). The BWM keeps the network
(one at a time) and rejoins it by itself at power-on; `hw bwm wifi --status` shows the
address, `hw bwm wifi --stop` goes back to BLE only. While the PM5 is on USB its BLE is not
reachable.

**Measured here (BWM V5, power save off):** over the hotspot `hw status` ran at ~136 KB/s
and `hf search` in ~4 s with no drops; over BLE ~33 KB/s, and big replies dropped the link
often while the CardputerZero's Wi-Fi was busy (one radio does both).

**Speed (BWM V5, upstream figures):** ~140 KB/s over Wi-Fi, ~100 KB/s over BLE. A cold one-shot `-c` command
over BLE pays a heavy connection-setup cost (≈3.7 s vs ~0.5 s on USB). Mitigate by keeping
**one long-running session** (a persistent client — planned here), disabling power save, or
preferring Wi-Fi.

## Flashing & recovery

There are **four images**: bootrom, ARM OS `fullimage`, the FPGA bitstream `fpga_pm5.bin`,
and the BWM ESP32-C2 app. Documented order: remove the BWM → flash bootrom → flash
fullimage → configure FPGA → refit BWM → `script run update_fpga_and_bwm`.

- **Boot Mode:** hold the button ~4 s while plugging into the **button-side** port until LEDs
  **B and D light**. (B+D light then go **off** = DFU mode instead.)
- **Safe flash:** `pm3-flash-fullimage` (`--flash --image fullimage.elf`). Avoid
  `--unlock-bootloader` / `pm3-flash-bootrom` / `pm3-flash-all` (the dangerous path).
- **FPGA:** `script run update_fpga`; combined `script run update_fpga_and_bwm` also
  calibrates and updates the BWM and needs the battery ≥50%.
- **Updates are not USB-only:** BWM firmware and the FPGA update over **BLE or Wi-Fi**; the
  ARM OS flashes over **Wi-Fi** with a BWM-aware bootrom. OS-over-BLE still needs upstream
  PR #3996. **The bootrom must always be flashed over USB.**

**Recovery is DFU, not JTAG** (much easier than a PM3):
```
dfu-util -d 2e3c:df11 -D recovery/recovery.bin        # recover
dfu-util -d 2e3c:df11 -U pm5-full-flash-backup.bin    # full backup first
```
Note `recovery/recovery.bin` is a **build output, not in the repo** — it requires a
completed `make`. A bricked BWM is reflashed over its 5-pin header with esptool.

## Battery commands

- **`hw bwm setcap`** — calibrate the fuel gauge **once**: design capacity (default
  **500 mAh**), 4.2 V chemistry, 0% at **3300 mV**. The firmware skips it when the values
  already match, so a script re-running it is harmless, but don't force it repeatedly (it
  disrupts the gauge's learning).
- **`hw bwm autooff`** — **pulling USB powers the device off immediately** unless you set
  `--unplug off` first. Before a USB→wireless handover: `hw bwm autooff --unplug off`.
  Also `--idle <sec>` for battery idle-off (0 = never).
- **`hw bwm name --set <name>`** — BLE name (keep "Proxmark" in it so the app finds it).
- **`hw bwm vchg`** — charge target 3600–4200 mV (resets to 4200 at every boot).
- **`hw bwm charge`** — one-shot; the charger watchdog reverts it after ~160 s.
- Low battery: two chirps, then shutdown at 3300 mV (build options can remove both).

## Current limitations (as of the app's pin)

RRG itself labels the PM5 — and especially the BWM — **"not yet fully supported"**, and
suggests an RDV4 when stability matters. Known rough edges a front end will meet:

- USB-CDC link can **drop right after `lf em 4x50 info`** with the BWM fitted (Linux/WSL2).
- **Real-time LF sampling fails over BLE/Wi-Fi** ("got 0 of 500000"); use USB for live LF.
- BLE OS flashing and clean dropped-link handling are still pending upstream.
- Standalone modes are "disabled for now"; the smartcard stack isn't compiled on PM5.
- **The PM5 surface changes weekly and lives on master** — so to support it well, pin a
  vetted master commit rather than wait for a tag.

*Full detail with per-fact sources is in the research report
(`reports/PM5 Iceman updates and M5 submission.md`).*
