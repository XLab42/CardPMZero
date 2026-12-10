# Guides & walkthroughs

Hands-on recipes for the most common jobs. Every command here is a real
Proxmark3 Iceman client command; you can run it from the app's **CLI** screen, save
it under **My commands**, or use the matching **preset**. Commands that write a card
are called out.

> **Only read, clone or write tags and systems you own or are explicitly authorized to
> test.** Cloning an access credential you don't own may be illegal where you live.

All dumps and keys the client saves land in `~/cardpmzero/dumps/` (the client runs
in that folder). File names follow `hf-mf-<uid>-dump.*` and `hf-mf-<uid>-key.*`.

---

## 1. MIFARE Classic: recover keys, dump, and clone

This is the classic "copy a MIFARE Classic fob" flow. It has three stages: recover
the keys, which also dumps the card; then write that dump to a new card.

### 1a. autopwn — recover keys and dump (preset)

Put the card on the Proxmark antenna and run the preset **"MIFARE Classic autopwn
(keys + dump)"**, or from the CLI:

```
hf mf autopwn
```

`autopwn` tries the dictionary, then the darkside / nested / hardnested / staticnested
attacks as needed. If it finds every key it saves both a dump and a key file, to disk
**and** to the Proxmark's emulator memory. The card size is taken from the SAK unless
you force it (`--1k`, `--4k`, …).

Useful variants:

| Command | What it does |
|---|---|
| `hf mf autopwn` | Full auto, size from SAK |
| `hf mf autopwn --1k -f mfc_default_keys` | 1K card, try a named dictionary first |
| `hf mf autopwn -s 0 -a -k FFFFFFFFFFFF` | Seed sector 0 key A, then crack the rest |
| `hf mf autopwn --ns` | Crack but don't save files (emulator only) |

If `autopwn` can't crack a sector it says so; that card needs a different approach,
not this app.

### 1b. Re-dump later (if you already have the keys)

```
hf mf dump --keys hf-mf-<uid>-key.bin
```

`hf mf dump` reads the whole card using a key file and writes `hf-mf-<uid>-dump.bin`
(and `.json`). `autopwn` already does this, so you only need it to re-read a card.

### 1c. Write the dump to a card

**Which card can take it matters.** A *plain* MIFARE Classic cannot change block 0
(its UID is locked at the factory), so you can copy the *data* to it but not the
original UID. To clone a card fully — UID and all — you need a **magic** card.

| Target card | Command | Notes |
|---|---|---|
| Normal card (default/known keys) | `hf mf restore` | Writes sectors 1-n + trailers; UID stays the card's own |
| Magic **gen1a** | `hf mf cload -f <dump>` | Writes everything incl. block 0 (UID) |
| Magic **gen2 / CUID** | `hf mf restore --force` | Block 0 is writable like a normal block |
| Magic **gen3** | `hf mf gen3uid --uid <uid>` | Sets the UID without touching the rest of block 0 |
| Magic **gen4 / GTU (UMC)** | `hf mf gload -f <dump>` | Run `script run hf_mf_ultimatecard` to set it up first |

**restore** (normal or gen2 card). It reads the UID from the card on the antenna and
looks for `hf-mf-<uid>-dump.bin`, or point it at a file:

```
hf mf restore --1k --uid 04010203 -f hf-mf-04010203-dump.bin
```

- By default it authenticates with the transport key `FFFFFFFFFFFF`. Add `--ka` to use
  the key file from the dump instead (it then tries both A and B keys).
- If the access bits in the dump are all zero, it substitutes safe defaults.
- Blocks with bad access-control bits are **skipped** unless you pass `--force` — which
  is also how you overwrite block 0 on a gen2/CUID magic card.

**cload** (magic gen1a). The whole card, UID included, in one shot:

```
hf mf cload -f hf-mf-04010203-dump.bin --1k
```

To blank a gen1a card back to factory: `hf mf cwipe`. To set only its UID/ATQA/SAK:
`hf mf csetuid -u 01020304 -a 0004 -s 08`.

> **Coming soon (#12):** the app will offer "write this dump to a card" right after a
> successful `autopwn`, picking `restore` or `cload` for you based on the target card.

---

## 2. LF (125 kHz) clone to a T5577

A T5577 (or Q5/T5555, EM4305) is a rewritable LF card you can clone most common
125 kHz credentials onto. First identify the original:

```
lf search
```

Then clone onto the blank T5577 (put the T5577 on the antenna):

| Original | Command |
|---|---|
| EM410x | `lf em 410x clone --id 0F0368568B` |
| HID Prox (by raw) | `lf hid clone -r 2006ec0c86` |
| HID Prox (by FC/CN) | `lf hid clone -w H10301 --fc 118 --cn 1603` |
| Indala (by FC/CN) | `lf indala clone --fc 123 --cn 1337` |
| Indala (by raw) | `lf indala clone -r a0000000a0002021` |

Add `--q5` to write a Q5/T5555 or `--em` to write an EM4305/4469 instead of a T5577.
To wipe a T5577 back to a default config block: `lf t55xx wipe`.

> This app bundles the **PM3GENERIC** (Proxmark3 Easy) firmware, which does LF and HF.
> LF is Proxmark-only — the PN532 is 13.56 MHz (HF) and can't do 125 kHz at all.

---

## 3. NTAG / MIFARE Ultralight

Two ways, depending on which reader you have on hand.

### With the Proxmark

```
hf mfu info            # identify (NTAG213/215/216, UL, UL-C, UL-EV1, …)
hf mfu dump            # saves hf-mf-<uid>-dump.bin/.json
hf mfu restore -f hf-mf-<uid>-dump.bin
```

For a password-protected tag add `-k <pwd>`. Writing a *magic* NTAG that lets you set
the UID uses `-s` (UID) and `-e` (version/signature); a normal NTAG keeps its own UID.

### With the PN532 (the app's PN532 screen)

Pick **PN532** on the device list (it shows **USB SEEN** when the board is plugged in),
then:

- **Read** — identify the tag and save a dump.
- **Write** — write the last dump to a tag.
- **Copy** — read one tag, swap tags, write it to another.

The PN532 path is deliberately limited to **default / no-key** NTAG and Ultralight
(MIFARE Classic can be *read* here, but write it with the Proxmark — see
[Devices](Devices.md#pn532-simple-read--write--copy) for why). It **never locks** a tag: lock bytes, the capability
container and the UID are always skipped, and config pages are written *open* (no
password, no config lock) even if the source tag was protected. Write and Copy need
the **same tag type and size** (NTAG215 → NTAG215). Locked or custom-key cards belong on
the Proxmark, not here. See the [Devices](Devices.md) page for the full scope.

---

## 4. Everyday checks

| Preset / command | Use |
|---|---|
| `hw version` | Which Proxmark and firmware is connected |
| `hw tune` | Antenna tuning (hold a card over each antenna) |
| `auto` | Auto-detect whatever tag is on the antenna (LF + HF) |
| `hf search` | Identify an HF tag |
| `lf search` | Identify an LF tag |

---

## Tips

- Long commands (autopwn, sniffing, simulation) run as long as they need. The header
  shows a timer; **ESC** stops a running command the way it does in the desktop client
  (press ESC again to force). If the Proxmark still looks busy after a forced stop,
  press its button.
- A command's exact options are in its own help: `hf mf autopwn -h`, `lf hid clone -h`,
  and so on — run them from the CLI screen. This is also the best way to confirm syntax
  after an Iceman update, since options do change between versions.
- The **Presets** screen shows a cleaned-up summary by default; press **7** for the full
  client log. The CLI and My commands always show the full log.
