<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/lanetag-logo-dark.svg">
    <img src="docs/logo/lanetag-logo.svg" alt="LaneTag logo" width="520">
  </picture>
</p>

# LaneTag Station Wi-Fi

LaneTag Station Wi-Fi (formerly just "LaneTag") is the Wi-Fi station of the
LaneTag family: it talks to the printers and Spoolman itself.

> **Parts:** the printers, boards, readers and other gear that go with this project are listed at [projects.die-hard.net/gear](https://projects.die-hard.net/gear) (Amazon affiliate links).
>
> **New here?** [The LaneTag family: how the pieces work together](https://projects.die-hard.net/guides/lanetag-family) shows what each LaneTag tool does and which ones you need.

A Wi-Fi NFC/RFID filament tag reader for 3D printers, built from an
**ESP32** and a **PN532**, **RC522** or **PN5180** module. Hold a spool's
tag to the reader and the printer's slot, lane or tray gets the spool's
material and color. It works with:

* **Klipper** printers through Moonraker: **Happy Hare** MMUs, **AFC** units
  (Box Turtle, Night Owl, ...) and plain Moonraker lane data on any Klipper
  printer;
* **Bambu Lab** printers with an AMS or the external spool, in LAN mode;
* **Creality K1 / K2 / Hi** printers with a CFS, on stock firmware;
* **Qidi Plus4 / Q2 / Max4** printers with a Qidi Box, on stock firmware;
* **Anycubic Kobra** printers (Kobra 3 / S1 generation) with an ACE, in
  LAN mode;
* the **Snapmaker U1**, on stock firmware or paxx12's
  [Extended firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware)
  (for Spoolman matching);
* the **Flashforge AD5X** and **Creator 5**, on stock firmware,
  [Zmod](https://github.com/ghzserg/zmod) or Kiln OS, and the **AD5M** on
  Zmod or Forge-X.

With no printer at all, it is a stand-alone reader for **Spoolman** (find,
bind and add spools; tested on an ESP32-C3 with Spoolman 0.27.0). See
[What has been tested](#what-has-been-tested).

One reader can serve several printers and needs no USB port on the printer.
Everything is set up on the reader's own web page: Wi-Fi, printers and their
IP addresses, and how each printer is reached.

## What has been tested

LaneTag Station Wi-Fi is an early release. The Flashforge printers were the first ones it
was built and tested on, and Bambu Lab has since been tested on a real
printer too. The Creality, Qidi and Anycubic methods are tested against
emulated printers and still wait for a run on a real one. Reports are
welcome, whether it worked or not.

| Area | Tested on real hardware | Not tried yet |
|------|-------------------------|---------------|
| **Flashforge AD5X / Creator 5** | LaneTag for Klipper on Zmod (the printer's slot prompt and a fixed slot); stock firmware on an AD5X and an unmodified Creator 5 Pro | Zmod basic; a factory-fresh printer |
| **Klipper** | Moonraker lane data; AFC (confirmed by a user, next-lane mode) | Happy Hare |
| **Snapmaker U1** | Extended firmware | Stock firmware |
| **Bambu Lab** | LAN mode (MQTT) | |
| **Creality, Qidi, Anycubic** | | All three (emulated printers only) |
| **Spoolman (no printer)** | Spoolman 0.27.0 | |
| **Readers** | PN532 over I2C and HSU (ESP32-C3, classic ESP32); RC522 (ESP32-C3) | PN532 over SPI; PN5180 (it builds; its driver follows the NXP datasheet and LaneTag for Klipper's command layer) |
| **Tags** | OpenSpool (NTAG); Snapmaker, Bambu Lab and Creality (MIFARE Classic, keys derived from the UID; Creality read on a PN532 with LaneTag for Klipper, whose decoder and keys LaneTag Station matches); Elegoo (NTAG, read on a PN532 with LaneTag for Klipper on a Creator 5) | OpenTag3D and TigerTag; OpenPrintTag on a real PN5180 |
| **Boards** | See [Tested boards and screens](#tested-boards-and-screens); the CYD's touch buttons work with an AD5X on LaneTag for Klipper | ESP32-S3 |

The firmware builds for ESP32, ESP32-S3, ESP32-C3, ESP32-C6 and ESP32-C5
without warnings. Its tag decoders and MIFARE key derivation give the same
results as [LaneTag for Klipper](https://github.com/DIEHARDave/lanetag-klipper)'s for every tag
in LaneTag for Klipper's decoder tests, including its six OpenPrintTag dumps.

## Printer methods

Each printer on the reader's list uses one of these methods:

| Printer & Method | Printer runs | What a scan does |
|------------------|--------------|------------------|
| **Klipper**<br><br>Happy Hare MMU | Klipper with [Happy Hare](https://github.com/moggieuk/Happy-Hare) | The gate gets the tag's material, color, name, vendor and temperature through Moonraker (`MMU_GATE_MAP`), plus the tag's UID (Happy Hare 4 keeps it with the gate). With Happy Hare's Spoolman support on, a tag naming a Spoolman spool assigns that spool to the gate; in **pull** mode, where the gate map comes from Spoolman, only such tags can change a gate (`MMU_SPOOLMAN`). OrcaSlicer reads Happy Hare's gate map by itself. Each reader covers four gates (0-3, 4-7, ...). |
| **Klipper**<br><br>AFC | Klipper with [AFC](https://github.com/AFCProject/AFC-Klipper-Add-On) (Box Turtle, Night Owl, ...) | A tag naming a Spoolman spool is assigned to the lane with `SET_SPOOL_ID` (when AFC has Spoolman), and AFC fills in material, color, temperatures and weight from Spoolman; other tags set the lane's material, color and temperatures (`SET_MATERIAL`, `SET_COLOR`, `AFC_SET_SPOOL_TEMP`). AFC writes the lane's lane_data for OrcaSlicer itself. Each reader covers four lanes in AFC's order (whatever they are named). With **Tags naming a Spoolman spool: Go to the next lane loaded**, no lane is picked: the spool ID goes to AFC's `SET_NEXT_SPOOL_ID`, and AFC gives it to whichever lane you load next (other tags still go to the reader's slot). |
| **Klipper**<br><br>Moonraker lane data | Any Klipper printer with Moonraker | The tool's entry in Moonraker's **lane_data** (read by OrcaSlicer's filament sync) gets the material, color, vendor, temperatures and Spoolman spool ID. On a printer with a **single lane**, a tag naming a Spoolman spool also makes it Moonraker's **active spool** (with Spoolman set up in Moonraker). Each reader covers up to four lanes (T0-T3, T4-T7, ...): one per extruder Klipper has, or as many as the printer's lane_data already lists when that is more (an AD5X's IFS feeds four lanes into one extruder). So a plain single-extruder printer only ever offers **T0**. Only fills a gap: on a printer whose lane_data already has a producer (AFC, Zmod, or a record with another `writer` such as HelixScreen or, on a printer with an IFS or several tools, Kiln's `kiln_lanes`), LaneTag Station leaves lane_data alone and says who writes it ([lane-status-spec](https://github.com/prestonbrown/lane-status-spec) §5). |
| **Bambu Lab (X1, P1, A1, ...)**<br><br>LAN mode (MQTT) | Bambu firmware with LAN mode on | The tray's **material, color, nozzle temperatures and filament preset** go to the printer's own MQTT broker (TLS on port 8883, user `bblp`, the printer's **access code**) with `ams_filament_setting`, as Bambu Studio sets a tray. The preset is Bambu's own one from a Bambu tag, otherwise Bambu Studio's matching **Generic** preset (Generic PLA, PLA Silk, PETG-CF, ...). Each reader serves **one AMS** (trays A1-A4, B1-B4, ...) or the **external spool**. Needs the printer's **serial number** and **access code**; newer Bambu firmware only takes commands from other programs with **LAN Only mode and Developer Mode** on. No Spoolman. |
| **Creality K1 / K1 Max / K1C / K2 / Hi**<br><br>Stock firmware (CFS) | A CFS, stock firmware | The slot's **material, color, nozzle temperatures** and the matching **entry of the printer's material library** go over the WebSocket Creality Print uses (port 9999, `modifyMaterial`), so the printer's screen and the slicer see it as if it had been picked in Creality Print. The library entry is the tag's own material on a Creality tag, else the tag's brand and material, else a Generic one of the material (its pressure advance comes along). Each reader serves **one CFS** (slots 1A-1D, 2A-2D, ...) or the **external spool**. Like Creality Print it leaves slots alone while the printer prints or the CFS feeds, and never touches a slot holding a Creality RFID spool (the CFS reads that tag itself). Nothing to enter but the IP address. No Spoolman. |
| **Qidi Plus4 / Q2 / Max4**<br><br>Stock firmware (Box) | A Qidi Box, stock firmware | The slot gets the **filament profile, color and vendor** the way the Box's own RFID reader and Qidi Studio set them: three `SAVE_VARIABLE`s through Moonraker (stock Klipper, nothing to install), naming rows of the printer's own `officiall_filas_list.cfg`. The profile is the printer's entry for the tag's material, one named for the tag's modifier first (PLA Silk, PLA Matte, ...), then the Basic one; the color is the closest of the Box's palette (CIEDE2000), and the vendor the tag's brand when the Box knows it, else Generic. Each reader serves **one Box** (slots 1-4). Not while printing. Firmware that stores the newer filament codes (seen on an updated Q2) is refused with a message until that format is known. No Spoolman. |
| **Anycubic Kobra 3 / 3 V2 / 3 Max / S1 / S1 Max**<br><br>LAN mode (ACE) | An ACE Pro or ACE 2, LAN mode on | The slot's **material and color** go to the printer's own MQTT broker (TLS, port 9883) with `multiColorBox` `setInfo`, as Anycubic Slicer Next sets a slot. The reader logs in by itself through the printer's LAN handshake (port 18910), so there is **nothing to enter but the IP address**; the handshake is signed with the time, which the reader takes from the internet (NTP) or else from the printer. The material is mapped to the ACE's own list (PLA, PETG, ABS, ASA, HIPS, PA, PACF, PC); the ACE takes no TPU. Each reader serves **one ACE** (slots 1-4; ACE 2 etc. for more than one). Slots are left alone while the printer is busy. No Spoolman. |
| **Snapmaker U1**<br><br>Extended firmware | paxx12's [Extended firmware](https://github.com/paxx12-snapmaker-u1/SnapmakerU1-Extended-Firmware) | The scan reaches the head **as if the head's own RFID reader had read it**: the reader decodes the tag and posts it to Klipper's `filament_detect/set` endpoint through Moonraker, as the firmware's OpenRFID does (vendor "Generic" unless it is Snapmaker filament, so the slicer finds a profile). The screen, the slicer and the firmware's **SpoolLink** see it like any other read: with Spoolman set up in the firmware, SpoolLink looks the tag's UID up in Spoolman and loads that spool. A tag naming a Spoolman spool ID is bound to it with `SET_SPOOL_ID`; a tag with no filament data works when its UID is already bound to a spool. Nothing to install. Heads are not changed while the printer prints. Each reader is **always fixed to one head** (no "Ask"). |
| **Snapmaker U1**<br><br>LaneTag for Klipper | paxx12's Extended firmware with [LaneTag for Klipper](https://github.com/DIEHARDave/lanetag-klipper) in place of OpenRFID | The reader sends the raw read to LaneTag for Klipper, as on Zmod. The printer decodes it, finds the spool in Spoolman (by UID, the tag's spool ID, or the one spool with its brand, material and color), adds a spool when none matches, and links the tag's UID to it. Then it gives the read to the head like the head's own reader. SpoolLink finds the spool by UID and loads it, even on a tag's first scan. Each reader is **always fixed to one head**. |
| **Snapmaker U1**<br><br>Stock firmware | Snapmaker stock firmware | The head gets the tag's **material, vendor and color** with Snapmaker's own `SET_PRINT_FILAMENT_CONFIG` through Moonraker, the way an edit on the printer's screen sets it (vendor "Snapmaker" with its subtype for Snapmaker filament, else "Generic", so the slicer finds a profile). No Spoolman matching (that needs the Extended firmware's SpoolLink). Heads are not changed while the printer prints. Each reader is **always fixed to one head**. |
| **FLSUN T1 / T1 Pro**<br><br>LaneTag for Klipper plugin | The [LaneTag for Klipper](https://github.com/DIEHARDave/lanetag-klipper) plugin (formerly FLSUN_NFC; Klipper model) | Same as on the AD5X / Creator 5: the whole read goes to the plugin, which looks the spool up in **Spoolman**, makes it Moonraker's **active spool** and fills in **lane_data**. One toolhead, so there's no slot prompt. |
| **Flashforge AD5X / Creator 5**<br><br>Stock firmware | Flashforge firmware | Material and color through the printer's local API (`msConfig_cmd` on port 8898) - that is all the stock API offers. Needs the printer's **serial number** and **check code**. The stock screens can only draw their own 24 colors (a different set on each model), so the color is snapped to the closest one (CIEDE2000), and on the Creator 5 the material to its list. |
| **Flashforge AD5X / Creator 5**<br><br>LaneTag for Klipper plugin | Zmod (AD5X, Creator 5) or Kiln OS (AD5X) with the [LaneTag for Klipper](https://github.com/DIEHARDave/lanetag-klipper) plugin | The **whole tag read** goes through Moonraker to the plugin (no extra port or service on the printer), which handles it exactly like a tag on a USB reader plugged into the printer: it decodes every format LaneTag for Klipper knows, looks the spool up in **Spoolman** (spool ID on the tag, or the tag's UID), shows its **slot popup on the printer's screen** (or takes the slot you insert filament into), sets the slot (on Zmod through zmod_afclite's `SET_SPOOL_ID` or Zmod's `CHANGE_ZCOLOR`, on Kiln OS with `IFS_SET_MATERIAL`), and hands the spool to the printer's lane_data producer (LaneTag for Klipper writes lane_data itself only where there is none). The reader's web page can pick the slot too. |
| **Flashforge AD5X / Creator 5**<br><br>Zmod basic | Zmod, no plugin | Material and color go to the slot through Moonraker (`CHANGE_ZCOLOR`), snapped to Zmod's material list and color palette. Zmod then updates the slot's **lane_data** itself (it is the producer there), so OrcaSlicer sees the palette color. No Spoolman lookup. |
| **Spoolman (no printer)**<br><br>Spoolman API | A [Spoolman](https://github.com/Donkie/Spoolman) server (port 7912) | No printer: the reader is a **Spoolman station** (by the shelf, the dryer, the scale). The spool is the one whose ID is on the tag, else the one with the tag's UID in its **Card UIDs** field (or nfc2klipper's `nfc_id`), else the only spool with the tag's brand, material and color, and the tag's UID is then added to its Card UIDs. With **Add them as new spools** (the default), a tag with filament data that matches nothing becomes a new spool (vendor and filament reused when Spoolman has them, "Card UIDs" field created if missing). An optional **location** is set on every scanned spool. The reply names the spool and its remaining weight. These are the UIDs LaneTag for Klipper, zmod_afclite and the U1's SpoolLink match, so spools bound here are found by those printers too. |

For the three Klipper methods, a tag **names a Spoolman spool** when the spool
ID is written on it, or when its UID is linked to a spool in the Spoolman that
Moonraker uses (Spoolman 0.27's own tag links, or the spool's **Card UIDs** /
`nfc_id` field). So tags you only linked in Spoolman, without writing to them,
work too.

> **Flashforge stock firmware and Zmod basic: give each printer a fixed slot.** Only
> LaneTag for Klipper can show a "which slot?" popup on the printer's screen. With the
> other two methods the printer cannot ask, so set **Slot for this reader**
> on the Printers tab (new stock and Zmod basic printers start on slot 1):
> every scan then fills that slot by itself. If you choose **"Ask on this
> web page"** instead, nothing is set until you pick the slot on the
> reader's web page after each scan, so that page has to be open in a
> browser (a phone works) whenever you scan. See
> [One reader per slot](#one-reader-per-slot) for one reader per slot.

## Hardware

* An **ESP32** board: classic ESP32 (DevKit, WROOM-32), ESP32-S3,
  ESP32-C3 (SuperMini works), ESP32-C6 (DevKitC / SuperMini) or ESP32-C5
  (Wi-Fi on 2.4 and 5 GHz). See [Tested boards and screens](#tested-boards-and-screens)
  for what has run on real hardware.
* A reader module, one of:
  * a **PN532**, e.g. the common red or blue "PN532 NFC RFID V3" boards or
    Elechouse's (good range, the tested one), on I2C, SPI or HSU (UART);
  * an **RC522** (MFRC522), the cheap blue "RFID-RC522" board, on SPI;
  * a **PN5180** board, on SPI. The only one of the three that also reads
    **ISO 15693** tags (ICODE SLIX/SLIX2), which **OpenPrintTag** uses.

  All three read ISO 14443A tags: NTAG21x, MIFARE Ultralight, MIFARE
  Classic and Type 4.

  **Boards with a built-in color screen take a PN532 on HSU or I2C only.**
  On the Waveshare ESP32-C5/C6 LCD boards and the ideaspark 1.9" and 1.14"
  LCD boards the screen has the board's SPI bus, so the **RC522**, the
  **PN5180** and the **PN532 in SPI mode** cannot be used there (the web
  page refuses them). That also means no OpenPrintTag tags on those boards,
  since only the PN5180 reads them. The **CYD** is different: its screen
  has a bus of its own, so SPI readers can go on the SD card slot's pins
  (GPIO 18, 19, 23 and 5), though that has not been tried.
* ESP32-C3 SuperMini boards have a weak antenna. If the reader drops off
  your network, change **Settings > Wi-Fi transmit power**: the usual advice
  of 8.5 dBm lost most packets on the tested board, which worked well from
  11 dBm up (15 dBm is the C3 default).
* Optional: an LED and an **active** buzzer. The board's own LED is used by
  default (GPIO 2 on ESP32 DevKits, GPIO 8 on the C3 SuperMini, the RGB LED
  on the CYD); an RGB LED or a WS2812 shows what happened in color (see
  [LED colors](#led-colors)). The board's
  BOOT button picks the slot (GPIO 0, GPIO 9 on the C3; see
  [Choosing the slot with the button](#choosing-the-slot-with-the-button)).
* Optional: a 128x64 I2C OLED (SSD1306 0.96" or SH1106 1.3"), see
  [The display](#the-display), or a 16x2 I2C LCD, see
  [A 16x2 character LCD](#a-16x2-character-lcd).
* Or an **ESP32-2432S028** ("Cheap Yellow Display", CYD): a classic ESP32
  with a 2.8" 320x240 touch screen on the board. It shows the filament's
  color and has touch buttons for the printer and slot, see
  [The CYD touch screen](#the-cyd-touch-screen). Wiring:
  [CYD](#cyd-esp32-2432s028).
* Or a **Waveshare ESP32-C6-LCD-1.47** or **ESP32-C5-LCD-1.47**: a small
  board with a 1.47" color screen (the **ESP32-C6-Touch-LCD-1.47** adds
  touch), see
  [The Waveshare ESP32-C6-LCD-1.47 and ESP32-C5-LCD-1.47](#the-waveshare-esp32-c6-lcd-147-and-esp32-c5-lcd-147).
* Or an **ideaspark ESP32 1.9" LCD** or **1.14" LCD**: a classic ESP32 with
  a small color screen, see
  [The ideaspark ESP32 1.9" and 1.14" LCD](#the-ideaspark-esp32-19-and-114-lcd).

### Tested boards and screens

| Board | Build | Screen | Reader tried on it |
|---|---|---|---|
| ESP32-C3 SuperMini | `esp32-c3` | SSD1306 0.96" OLED, 16x2 I2C LCD | PN532 (I2C and HSU), RC522 |
| Classic ESP32 (ideaspark 0.96" OLED V3.0) | `esp32dev` | its SSD1306 OLED | PN532 (HSU) |
| ESP32-2432S028 (CYD, ST7789 version) | `cyd` | 2.8" 320x240 touch | PN532 (HSU) |
| Waveshare ESP32-C5-LCD-1.47 | `esp32-c5-lcd` | 1.47" 172x320 | PN532 (HSU) |
| Waveshare ESP32-C6-LCD-1.47 | `esp32-c6-lcd` | 1.47" 172x320 | PN532 (HSU) |
| Waveshare ESP32-C6-Touch-LCD-1.47 | `esp32-c6-touch-lcd` | 1.47" 172x320 touch | PN532 (HSU) |
| Waveshare ESP32-C6-LCD-1.69 | `esp32-c6-lcd169` | 1.69" 240x280 | PN532 (HSU) |
| ideaspark ESP32 1.9" LCD | `ideaspark-lcd19` | 1.9" 170x320 | PN532 (HSU) |
| ideaspark ESP32 1.14" LCD | `ideaspark-lcd114` | 1.14" 135x240 | PN532 (HSU) |
| ESP32-C6 DevKit / SuperMini | `esp32-c6` | none | PN532 (HSU) |
| ESP32-C6-DevKitC-1-N8 (8 MB flash) | `esp32-c6-n8` | none | PN532 (HSU) |
| ESP32-C5-DevKitC-1-N8R8 (8 MB flash) | `esp32-c5-n8` | none | PN532 (HSU) |

The ESP32-S3 build, the SH1106 OLED, the PN5180 driver and the PN532 in
SPI mode have not been run on hardware yet. Reports of other boards are
welcome.

### Wiring

Pick the reader on the web page (**Settings > NFC reader**); the pins
below are the defaults and can all be changed there.

#### PN532

Power the PN532 from **3.3 V**, so its signals stay at the ESP32's 3.3 V
levels. Set the PN532's mode switches for the bus you use:

| Mode | Switch 1 (SEL0) | Switch 2 (SEL1) |
|------|-----------------|-----------------|
| I2C (default) | ON | OFF |
| SPI | OFF | ON |
| HSU (UART) | OFF | OFF |

Default pins (all can be changed on the web page):

| Board | I2C SDA | I2C SCL | UART RX (to PN532 TXD) | UART TX (to PN532 RXD) | LED | Button |
|-------|---------|---------|------------------------|------------------------|-----|--------|
| ESP32 | 21 | 22 | 16 | 17 | 2 | 0 (BOOT) |
| ESP32-S3 | 8 | 9 | 18 | 17 | none | 0 (BOOT) |
| ESP32-C3 | 6 | 7 | 20 | 21 | 8 (lit when low) | 9 (BOOT) |
| ESP32-C6 | 6 | 7 | 17 | 16 | none | 9 (BOOT) |
| ESP32-C5 | 4 | 5 | 9 | 10 | none | 28 (BOOT) |

```
PN532          ESP32 (I2C)          PN532          ESP32 (HSU)
 VCC  ──────── 3V3                   VCC  ──────── 3V3
 GND  ──────── GND                   GND  ──────── GND
 SDA  ──────── GPIO 21               TXD  ──────── GPIO 16 (RX)
 SCL  ──────── GPIO 22               RXD  ──────── GPIO 17 (TX)
```

**If the PN532 is not found on I2C, try HSU.** The I2C pins double as the
HSU pins (SDA is TXD, SCL is RXD), so no wire moves: set both switches OFF,
choose HSU on the Settings tab with **RX** = the GPIO that SDA is on and
**TX** = the GPIO that SCL is on, and power the PN532 off and on (it reads
its switches only at power-up). On an Ideaspark "ESP32 OLED 0.96" board,
two PN532 V3 boards that work on I2C on an ESP32-C3 held SCL low and were
never found on I2C, and both worked in HSU. The reader's status names an
I2C line that stays low.

**SPI** (switch 1 OFF, switch 2 ON; choose **SPI** under **Settings > NFC
reader > Connection**) uses the same default pins as the RC522 below. The
PN532 V3 board's SPI header is labeled SCK, MISO, MOSI and **SS** (or NSS),
the chip select. IRQ stays unconnected; RSTPDN can go to a GPIO set as the
RST pin, or stay unconnected (-1). The boards with a built-in color screen
(Waveshare, ideaspark) give their SPI bus to the screen, so there the PN532
goes on HSU or I2C. SPI mode is new and not yet tried on hardware; reports
are welcome.

| Board | SCK | MISO | MOSI | SS |
|-------|-----|------|------|----|
| ESP32 | 18 | 19 | 23 | 5 |
| ESP32-S3 | 12 | 13 | 11 | 10 |
| ESP32-C3 | 4 | 5 | 6 | 7 |
| ESP32-C6 | 21 | 20 | 19 | 18 |
| ESP32-C5 | 6 | 8 | 10 | 9 |

```
PN532          ESP32 (SPI)
 VCC  ──────── 3V3
 GND  ──────── GND
 SCK  ──────── GPIO 18
 MISO ──────── GPIO 19
 MOSI ──────── GPIO 23
 SS   ──────── GPIO 5
```

#### RC522

The RC522 is a **3.3 V only** chip: power it from 3V3, never 5 V. It talks
SPI; its **SDA** pin is the SPI chip select. IRQ stays unconnected. RST can
go to 3V3 instead of a GPIO (set the RST pin to -1).

| Board | SCK | MISO | MOSI | SDA (SS) | RST |
|-------|-----|------|------|----------|-----|
| ESP32 | 18 | 19 | 23 | 5 | 4 |
| ESP32-S3 | 12 | 13 | 11 | 10 | 14 |
| ESP32-C3 | 4 | 5 | 6 | 7 | 3 |
| ESP32-C6 | 21 | 20 | 19 | 18 | 3 |
| ESP32-C5 | 6 | 8 | 10 | 9 | 3 |

```
RC522          ESP32
 3.3V ──────── 3V3
 GND  ──────── GND
 SDA  ──────── GPIO 5
 SCK  ──────── GPIO 18
 MOSI ──────── GPIO 23
 MISO ──────── GPIO 19
 RST  ──────── GPIO 4
 IRQ           (not connected)
```

The RC522's antenna is small: hold the tag flat on the board, within
2-3 cm. One tag at a time: with two tags in the field the RC522 reads
neither.

#### PN5180

The usual PN5180 boards have both a **5V** pin (the RF transmitter) and a
**3.3V** pin (the chip's logic and its SPI levels): connect both. Besides
SPI it needs **BUSY**; RST is optional (-1 when it is not wired). IRQ,
GPIO, AUX and REQ stay unconnected.

| Board | SCK | MISO | MOSI | NSS | BUSY | RST |
|-------|-----|------|------|-----|------|-----|
| ESP32 | 18 | 19 | 23 | 5 | 27 | 4 |
| ESP32-S3 | 12 | 13 | 11 | 10 | 15 | 14 |
| ESP32-C3 | 4 | 5 | 6 | 7 | 10 | 3 |
| ESP32-C6 | 21 | 20 | 19 | 18 | 2 | 3 |
| ESP32-C5 | 6 | 8 | 10 | 9 | 1 | 3 |

```
PN5180         ESP32
 5V   ──────── 5V (VIN)
 3.3V ──────── 3V3
 GND  ──────── GND
 NSS  ──────── GPIO 5
 SCK  ──────── GPIO 18
 MOSI ──────── GPIO 23
 MISO ──────── GPIO 19
 BUSY ──────── GPIO 27
 RST  ──────── GPIO 4
```

The PN5180 looks for an ISO 14443A tag and an ISO 15693 tag in turn, so a
tag can take a moment longer to be noticed than on the PN532. One tag at a
time, as with the RC522.

#### CYD (ESP32-2432S028)

The screen, touch controller and SD slot use most of the CYD's pins. A
PN532 in **HSU** mode (both switches OFF) goes on the 4-pin **CN1**
connector, which has everything it needs. These are the defaults of the
`cyd` build:

```
PN532          CYD CN1
 VCC  ──────── 3.3V
 GND  ──────── GND
 TXD  ──────── IO27 (RX)
 RXD  ──────── IO22 (TX)
```

The LED is the blue part of the CYD's RGB LED (GPIO 17), and the BOOT
button steps the slot. Tested with a PN532 V3 on a CYD with a USB-C port
and an ST7789 panel.

## Install

### From a release

Each [release](https://github.com/DIEHARDave/LaneTag/releases) has two files
per board, named after the PlatformIO builds below:

* `lanetag-<version>-<board>-factory.bin`: the whole flash image for a new
  board. Flash it at **0x0** over USB, with
  `esptool --chip <chip> write_flash 0x0 lanetag-...-factory.bin` or the browser
  flasher [esptool-js](https://espressif.github.io/esptool-js/).
  It erases the reader's settings.
* `lanetag-<version>-<board>.bin`: an update for a reader that already runs
  LaneTag Station Wi-Fi. Upload it under **Settings > Firmware**; settings are kept.

The web page shows the running version and board under **Settings >
Firmware**. **Check for updates** asks GitHub for the latest release (your
browser asks, so this works without internet access on the reader). When a
newer one is out the button turns into **Install update**: the reader then
downloads its board's `.bin` from GitHub itself, checks the file's SHA-256
against the release and restarts into it, with settings kept. That needs
internet access on the reader; without it, download the file and upload it
under the same card.

### Building it yourself

Build and flash with [PlatformIO](https://platformio.org/) (the VS Code
extension, or `pip install platformio`):

```sh
pio run -e esp32dev -t upload      # classic ESP32
pio run -e esp32-s3 -t upload      # ESP32-S3
pio run -e esp32-c3 -t upload      # ESP32-C3
pio run -e esp32-c6 -t upload      # ESP32-C6
pio run -e esp32-c5 -t upload      # ESP32-C5
pio run -e esp32-c6-n8 -t upload   # ESP32-C6 with 8 MB flash (DevKitC-1-N8)
pio run -e esp32-c5-n8 -t upload   # ESP32-C5 with 8 MB flash (DevKitC-1-N8R8)
pio run -e cyd -t upload           # ESP32-2432S028 (CYD)
pio run -e esp32-c6-lcd -t upload  # Waveshare ESP32-C6-LCD-1.47
pio run -e esp32-c6-touch-lcd -t upload  # Waveshare ESP32-C6-Touch-LCD-1.47
pio run -e esp32-c6-lcd169 -t upload  # Waveshare ESP32-C6-LCD-1.69
pio run -e esp32-c5-lcd -t upload  # Waveshare ESP32-C5-LCD-1.47
pio run -e ideaspark-lcd19 -t upload  # ideaspark ESP32 1.9" LCD
pio run -e ideaspark-lcd114 -t upload # ideaspark ESP32 1.14" LCD
pio device monitor                 # log output
```

The `cyd` build is the classic ESP32 firmware with the CYD's screen, PN532
pins and LED as defaults; the `esp32dev` build can drive the CYD screen too
once it is picked under **Settings > Display**. If an upload stops at
"Connecting..." or reports "Wrong boot mode", hold the **BOOT** button until
the upload starts (the tested CYD did not enter flash mode by itself).

The `esp32-c6` build uses the [pioarduino](https://github.com/pioarduino/platform-espressif32)
platform (Arduino core 3.x), because the Arduino core 2.x the other builds
use has no ESP32-C6 support; PlatformIO downloads it on the first build.
The `esp32-c6-lcd` build is the same with the Waveshare ESP32-C6-LCD-1.47's
screen, PN532 (HSU) and RGB LED as defaults; the tested board did not start
the firmware after a USB upload until it was unplugged and plugged back in.

The `esp32-c5` and `esp32-c5-lcd` builds use a newer pioarduino release
(Arduino core 3.3, the first with the ESP32-C5), and `esp32-c5-lcd` a newer
LovyanGFX than the other screen builds. On Windows, build them from
PowerShell or cmd: the platform's tool installer refuses to run under Git
Bash (MSYS). The platform decides whether it is online by connecting to
1.1.1.1 port 53; where that is blocked it skips installing its Python tools
and the build stops with a "file not found" error.

Later updates can be uploaded from the web page (**Settings > Firmware**,
the file is `.pio/build/<board>/firmware.bin`). A build's version is
`git describe` (`v0.2.0`, or `v0.2.0-3-gb86244a` three commits later,
`-dirty` with uncommitted changes).

### Making a release

Push a tag such as `v0.2.1`: the Release workflow builds every board with
`tools/release.py` and attaches the files above to a GitHub release of that
name. `python tools/release.py [board ...]` writes the same files into
`dist/` locally (needs `pip install esptool`).

## Setup

1. On first start the reader opens a Wi-Fi network **`lanetag-setup-xxxx`**
   (password **`lanetag1`**). Join it; the setup page opens (or browse to
   `http://192.168.4.1`). The LED blinks slowly while the setup network is
   up.
2. Under **Settings**, enter your Wi-Fi network and password and save. The
   reader restarts and joins it. If it cannot connect within 30 seconds,
   the setup network comes back, and the reader tries your network again
   every 30 seconds (every two minutes while someone is connected to the
   setup network, since each try briefly disturbs it). The same happens
   when the reader loses your network for a minute while running.

   On a mesh network (several access points with one name) the reader
   joins the strongest one it hears and skips any more than 10 dB weaker:
   a far node often keeps turning an ESP32 away (`AUTH_EXPIRE` in the log)
   while a near one lets it in. If a reader still struggles to join, look
   for "fast roaming" (802.11r) or client steering in the mesh's settings,
   or give the readers a plain 2.4 GHz network of their own.
3. Open the reader at **`http://lanetag-xxxx.local`** (the name is on the
   Settings tab) or its IP address from your router.

   ![The Settings tab: Wi-Fi and device name, the NFC reader's connection and pins, LED, slot button and sleep, Spoolman tag scanning, the screen, and firmware updates](docs/webui-settings.png)
4. Under **Printers**, click **Find printers**, or add each printer by
   hand: name, IP address, the printer model, and the method. **Test**
   checks the connection.

   ![The Printers tab with two AD5Xs on Zmod + LaneTag for Klipper (one fixed to slot 4, one asking on the printer's screen), a Snapmaker U1 on Extended firmware, a FLSun T1 on Moonraker lane data and a Spoolman server](docs/webui-printers.png)

   * **Find printers** searches the reader's network (its /24) for about
     45 seconds. Printers appear as they are found, each with an **Add**
     button that fills in a new printer with the model and method it found.
     Check the slot, enter any code it needs, and **Save**. It finds:
     Moonraker printers, sorted by what Klipper loads (Happy Hare, AFC, Qidi
     Box, Snapmaker U1 Extended or stock, Zmod AD5X / Creator 5 / AD5M and
     whether LaneTag for Klipper is installed, Kiln OS AD5X with LaneTag for Klipper, else lane
     data); Flashforge stock
     firmware by its own UDP discovery (fills in the serial number);
     Bambu printers by their SSDP announcements (fills in the serial
     number); Creality's WebSocket (port 9999), Anycubic's LAN handshake
     (port 18910) and Spoolman servers (port 7912). Printers that are off,
     asleep, or on another subnet do not show up.
   * **Klipper**: pick **Happy Hare MMU**, **AFC** or **Moonraker lane
     data** (Moonraker, port 7125; nothing to install), and which four
     gates, lanes or tools this reader covers. The reader asks the printer
     how many exist (extruders, Happy Hare gates, AFC lanes) and offers
     only those. Enter a Moonraker API key if the reader is not in
     Moonraker's `trusted_clients`.
   * **Bambu Lab**: the method is always **LAN mode (MQTT)**. Turn on LAN
     mode on the printer, and on current firmware **Developer Mode** too
     (Settings > Network / LAN Only on the printer's screen); without it the
     printer ignores the reader and the reader says so. Enter the serial
     number and the **access code** shown there, and pick the AMS this
     reader is for (A-D) or the external spool.
   * **Creality K1 / K2 / Hi**: the method is always **Stock firmware
     (CFS)**; just the IP address (the printer's WebSocket, port 9999).
     Pick the CFS this reader is for (1-4) or the external spool. A
     rooted Creality running Moonraker can use **Klipper** instead.
   * **Qidi Plus4 / Q2 / Max4**: the method is always **Stock firmware
     (Box)** (Moonraker, port 7125; nothing to install). Pick the Box this
     reader is for. Enter a Moonraker API key if the reader is not in
     Moonraker's `trusted_clients`.
   * **Anycubic Kobra**: turn on **LAN mode** on the printer's screen
     (it drops the Anycubic cloud while on). The method is always **LAN
     mode (ACE)**; just the IP address. Pick the ACE this reader is for.
     Kobra 2 and Kobra X use an older handshake and are not supported.
   * **Snapmaker U1**: pick **Extended firmware** when the printer runs
     paxx12's Extended firmware, or **Stock firmware** on Snapmaker's own
     (both Moonraker, port 7125; nothing to install). Pick the head this
     reader is for. For Spoolman matching, use the Extended firmware and
     turn on Spoolman in its settings. When
     [LaneTag for Klipper](https://github.com/DIEHARDave/lanetag-klipper)
     replaces OpenRFID on the U1, pick **LaneTag for Klipper** (found
     printers get it on their own): the printer then finds or adds the
     tag's spool in Spoolman and links the tag before the head gets it,
     so SpoolLink loads the spool even on a tag's first scan.
   * **Flashforge stock firmware** (AD5X or Creator 5 without Zmod): enter
     the printer's serial number and its check code, the code the printer
     shows for LAN connections (the one OrcaSlicer and FlashPrint ask for
     when you add the printer).
   * **Flashforge AD5X / Creator 5, LaneTag for Klipper plugin**: install or update
     LaneTag for Klipper on the printer (Zmod or
     Kiln OS). The reader reaches it through Moonraker (port 7125); LaneTag for Klipper
     adds endpoints to Moonraker's API rather than opening a port of its
     own.
   * **Flashforge AD5X / Creator 5, Zmod basic**: nothing to install; uses
     Moonraker on port 7125.
   * Both Zmod methods work when the reader's address is in Moonraker's
     `[authorization] trusted_clients`, which Zmod sets to every address by
     default. If you narrowed it, enter a Moonraker API key.
   * **Flashforge AD5M (Zmod / Forge-X)**: needs Zmod or
     [Forge-X](https://github.com/DrA1ex/ff5m) (Moonraker, port 7125).
     The method is always **Moonraker lane data** for its one tool, T0:
     OrcaSlicer's filament sync reads it, and with Spoolman set up on the
     printer a tag naming a spool makes it the active spool. Stock AD5M
     firmware has nothing a scan could set: neither it nor the mods keep a
     filament on the AD5M, unlike the AD5X and Creator 5. If Moonraker
     refuses the reader, add its address to `trusted_clients` or enter an
     API key.
   * **Spoolman (no printer)**: the IP address of the Spoolman server (port
     7912 unless yours differs). **Tags Spoolman does not know**: by
     default, a tag with filament data that matches no spool is added as a
     new spool. **Location for scanned
     spools** (optional) moves every scanned spool there, e.g. "Dry box".
     Spoolman has no login; the API key field is only for a proxy in front
     of it that wants `X-Api-Key`. Add it beside your printers and pick it
     as the active target when the reader sits at the shelf.
5. On the **Scan** tab, choose which printer scans go to, and hold a tag to
   the reader.

You can also set a password for the web page (user `admin`) under
**Settings**.

## Using it

![The Scan tab after a Creality PLA Strawberry Milk spool (an OpenSpool tag) went into slot 4 of an AD5X as Spoolman spool 76, with the AD5X's four slots below](docs/webui-scan.png)

The **Scan** tab shows the last tag: its color, what it decoded to and what
the printer did, plus the target printer's slots. After a whole read the
reader rests for 3 seconds, so the spool read again as it is lifted off or
put back cannot replace a good scan (**Read the tag again** on the page
skips the wait). **Clear** forgets the last scan, so the page and screen go
back to waiting for a tag; a printer still asking for the slot is told to stop.

* **LaneTag for Klipper plugin:** the printer's screen asks which slot the spool goes
  in, just like with a USB reader. Tap a slot there, insert the filament
  into an empty slot, or click a slot on the reader's page. **Send to
  printer again** reopens the popup.
* **Zmod basic / stock:** with a fixed slot, the scan fills it straight away
  (the LED gives a long blink when the printer took it). With "Ask on this
  web page", keep the reader's page open and click the slot after each
  scan; the printer's screen cannot ask.
* **Snapmaker U1:** the scan fills the reader's head straight away. With
  the Extended firmware the head's screen shows it as if the head had read
  the tag itself; with stock firmware it is set as if edited on the
  screen. The
  button, the web page and the CYD screen step through heads 1-4 only.
* **Bambu Lab:** with a fixed tray the scan sets it straight away;
  otherwise pick the tray on the reader's page. The reader then waits a few
  seconds for the printer to report the tray back, and says if the
  printer ignored it (see Developer Mode above). Load the spool first: the
  printer may not keep settings for an empty tray.
* **Anycubic:** with a fixed slot the scan sets that ACE slot straight
  away; otherwise pick it on the reader's page. The reader reads the slot
  back and says if the printer refused or ignored it.
* **Qidi:** with a fixed slot the scan sets that Box slot straight away;
  otherwise pick it on the reader's page. The reply names the profile and
  says when the color was snapped to the Box's palette.
* **Creality:** with a fixed slot the scan sets that CFS slot straight
  away; otherwise pick it on the reader's page. The reader reads the slot
  back and says if the printer did not take it. Busy printers and slots
  with a Creality RFID spool are refused, as Creality Print does.
* **Spoolman:** every scan is looked up at once; the reply says how the
  spool was found ("found by its tag", "named on the tag", "same filament;
  tag bound to it", "added"), and its remaining weight. When several spools
  share the tag's brand, material and color, nothing is bound: the reply
  lists their IDs and the tag's UID to add by hand.
* **Klipper:** with a fixed slot the scan sets that gate, lane or tool
  straight away; otherwise pick it on the reader's page. The reply shows
  what the printer now has there, including the Spoolman spool, and says
  when Happy Hare or AFC did not take the tag's spool (AFC, for one,
  refuses a spool already in another lane and says why only in its
  console). AFC set to the next lane loaded: scan the spool, then load it
  into any lane; the reply can only say that AFC has the spool ID, as AFC
  does not report it back. A second scan before loading replaces the
  first.

### One reader per slot

On the Scan tab, click a slot (or **Ask**) to choose where the next scans
of the active printer go; the chosen one is outlined and marked "next scan".
Only while a scan waits for its slot does a click put that scan there.

Each printer entry has a **Slot for this reader** setting. Set it, and every
scan on this reader goes straight into that slot (or toolhead on the
Creator 5) with no question asked. Mount one reader at each IFS slot, set
each to its own slot, and a spool is assigned just by setting it on its
slot's reader.

With LaneTag for Klipper, everything else still happens: the Spoolman lookup, lane
data, and Zmod's color popup is skipped when you then insert the filament.
A reader can have a fixed slot on one printer and ask on another.

The LED (and buzzer) signal: a short blink when a tag is read, a long one
when the printer took it, three short ones on an error.

#### LED colors

Under **Settings > LED**, the LED can be a single LED, an **RGB LED** on
three pins (common cathode: lights when high; common anode: lights when low;
a 220-330 ohm resistor on each color) or one **WS2812 / NeoPixel** on one
data pin (such as the built-in one on many ESP32-S3 and C6 DevKitC boards:
GPIO 48 or 38 on the S3, GPIO 8 on the C6). In color:

| Event | Color |
|-------|-------|
| Tag read | short blue flash |
| The printer took it | long green |
| Error | three short red |
| A slot has to be picked | two short yellow |
| Slot button (slot number) | blue blinks |
| Setup access point up (no Wi-Fi) | slow purple blink |
| After the green, on a WS2812 | the spool's own color, for 10 s or until the next scan |

The spool color is shown at full brightness, so dark shades show their hue
(a dark navy shows blue). Greys and white show as white light, dimmer for
darker greys, and black as a slow white pulse. It needs a tag that carries
a color, and is skipped while the printer still waits for a slot.

The CYD uses its RGB LED (red 4, green 16, blue 17) in color by default;
one set up before this setting keeps its blue LED until changed to RGB.

### Choosing the slot with the button

The board's **BOOT button** changes the slot of the active printer (the one
picked on the Scan tab; choosing the printer stays on the web page):

* Press once: the LED shows the current slot - one blink for slot 1 (T0 on
  the Creator 5), two for slot 2, and so on; one long blink means "ask".
* Press again within 5 seconds of the last press: on to the next slot, and
  the LED shows it. The order is ask, 1, 2, 3, 4, ask, ...

The next scan goes into the shown slot. The choice is the same setting as
**Slot for this reader** on the Printers tab, and is saved 5 seconds after
the last press. Another button (wired from a GPIO to GND) can be set under
**Settings > Slot button pin**, or -1 to turn this off. Don't hold BOOT while
the board resets or powers up: that starts the ESP32's flash mode.

### Sleep (running on a battery)

Awake, the reader draws about 150-250 mA (Wi-Fi and the reader's RF field
are always on), so a 2000 mAh cell lasts some 8 hours. **Settings > Sleep
after minutes unused** puts the board into deep sleep after that long
without a scan, button press, touch or use of the web page (the page merely
being open does not count). The PN532 or RC522, the screen, the LED and
Wi-Fi switch off; a press of the slot button wakes the board, which starts
as after a reset and is back on the network in a few seconds. It does not
sleep while the setup access point is up or a scan waits for its slot.

Only some pins can wake the board, so sleep needs the slot button on one of
them: GPIO 0-5 on the C3 (not its BOOT button, GPIO 9; GPIO 1 works), GPIO
0-7 on the C6 (not BOOT either), GPIO 0-6 on the C5 (not BOOT, GPIO 28),
GPIO 0-21 on the S3, and GPIO 0, 2, 4,
12-15, 25-27 or 32-39 on the ESP32 (BOOT, GPIO 0, works; 34-39 need a 10k
pull-up to 3.3 V). A PN5180 has no power-down here and stays on, as do
the power LEDs of the reader and board.

After a wake from sleep, a C3 (seen on a SuperMini; possibly the C6 and S3
too) cannot be flashed over USB: esptool stops with "Unable to verify flash
chip connection" and leaves the board in flash mode. Unplug it for a few
seconds (or hold BOOT while plugging it in) and flash again. Updates from
**Settings > Firmware** go over Wi-Fi instead of USB.

### Spoolman tag scanning

Spoolman 0.27 and newer can follow a tag reader: in Spoolman's settings,
under **Tag scanning**, a browser can pair with a reader (or auto-navigate)
and then opens whatever spool or filament the reader scans. To make the
LaneTag Station one of those readers, enter your Spoolman's address (`host` or
`host:port`, port 7912 by default) under **Settings > Spoolman tag
scanning > Report every scan to Spoolman at**. Every scan is then
reported to Spoolman before it goes to the active printer, whichever
printer that is; the reader appears under **Recent readers** after its
first scan (Spoolman forgets the list when it restarts, until the next
scan).

Spoolman resolves a scan through the tags linked in Spoolman itself. A
**Spoolman (no printer)** entry links them as it finds or adds spools
(keeping the Card UIDs field for the printers too), so scanning your
spools once at a Spoolman entry is enough for the browser to know them
afterwards.

### Writing Spoolman spools to tags (experimental)

The **Write tag** tab lists the spools in your Spoolman (the active
Spoolman entry, else the address under **Settings > Spoolman tag
scanning**, else any Spoolman entry). Pick one, then hold a tag to the
reader within a minute (touch screens have the same list under
**Write** in the header; see the CYD section). Switch **List** to **Filaments** to tag a spool
Spoolman does not have yet: filaments without an active spool come first,
and picking one adds a new spool of it once a tag has been accepted (if
the write then fails, that spool is removed again).

* **NTAG213/215/216** (and other NFC Forum Type 2 tags) get
  [OpenSpool](https://openspool.io) JSON with the spool's material, color,
  brand, temperatures, weight, diameter and its Spoolman `spool_id`, so
  every LaneTag method finds the spool in Spoolman. An NTAG213 holds only
  144 bytes: the optional fields are left out, least useful first, and
  with a long brand name the spool ID too (the page says what was left
  out). NTAG215 tags have room for everything.
* **ISO 15693 tags** (ICODE SLIX2) get [OpenPrintTag](https://openprinttag.org),
  filling the tag as the spec recommends: material, brand, name, color,
  temperatures, density, diameter, full and empty weights in the main
  section, the used weight and the spool ID (general purpose range, user
  `spoolman`, key 65400) in the aux section. Writing these needs a PN5180
  reader. The format menu can also put OpenSpool on them.

**Wipe a tag** (on the touch screens: **Wipe** at the top of the list)
waits for a tag, writes an empty NDEF message over it and zeros the rest
of its data area (the capability container stays, nothing is locked),
then unlinks its UID everywhere in Spoolman: Spoolman's own tag links on
spools and filaments, and the Card UIDs / `nfc_id` fields. The spool itself
stays. Vendor tags and locked tags keep their data; they are only
unlinked.

Only blank tags and tags that already hold OpenSpool, OpenPrintTag or a
Spoolman link are written. MIFARE Classic tags (Bambu Lab, Creality,
Snapmaker), Type 4 tags, tags with other vendors' data and read-only or
locked tags are refused, and the spool keeps waiting for another tag.
Set **Vendor tags** to **Overwrite** (`"force": true` on `/api/write`) to
write over another vendor's data on an NTAG or ISO 15693 tag (Elegoo,
Anycubic, TigerTag, plain text, ...). The rest of the tag is zeroed with it,
so the vendor's printer no longer reads its old data. That data is lost.
MIFARE Classic, Type 4 and locked tags are still refused. Type 2
tags must be NDEF formatted (new NTAGs are); the reader never writes
their one-time capability container. Nothing is locked after writing.

Tested on a PC against LaneTag's and LaneTag for Klipper's decoders
(`tools/tagwrite`). Writing and wiping NTAG tags (OpenSpool) works on real
hardware: an ESP32-C3 and the CYD with a PN532, from the web page and the
CYD touch picker. OpenPrintTag writing on ISO 15693 tags (PN5180) has not
been tested on hardware yet.

### Weighing spools on a scale (experimental)

Every build except `esp32-c5`, `esp32-c5-lcd`, `esp32-c6` and `esp32-c6-lcd`
(no flash left for Bluetooth; a C5 or C6 board with 8 MB of flash can run
`esp32-c5-n8` or `esp32-c6-n8` instead) can use a scale that
weighs the scanned spool and sends the weight to Spoolman. It is off until
you turn it on under **Settings > Scale**. The scale is a Bluetooth kitchen
scale or a load cell wired to the board through an HX711 (**Settings >
Scale > Kind**).

Bluetooth: it reads the scale families
[SpoolKid](https://github.com/marko-p/SpoolKid) reads:

| Scale | Notes |
|---|---|
| Renpho smart nutrition scale (ES-SNG01) | Tare from the Scan tab |
| Etekcity nutrition scales (ESN00 family) | |
| "CA" scales: Futula Kitchen Scale ("Kitchen Scale3"), AccuWeight CK780BLE | |
| AiLink / Elink scales (many rebadged kitchen scales) | The weight is masked until LaneTag knows the scale's zero (below) |

**Load cell on an HX711:** wire the HX711 to 3.3 V, GND and two free GPIO
pins (DT to DOUT, SCK to SCK; on a C3 with the PN532 on I2C 6/7, for example
DOUT 3 and SCK 4; avoid the strapping pins 2, 8 and 9). Set **Kind** to
**Load cell on an HX711** and the two pins. Then, once, on the Scan tab:
press **Tare** with the pan empty, put something of known weight on, enter
its grams and press **Calibrate**. Both are kept; press **Tare** again
whenever the empty pan drifts. A weight counts as settled when one second
of readings spreads over 3 g or less.

Bluetooth: turn it on under **Settings > Scale** and set the scale's
Bluetooth name (or the start of it, or its address). While LaneTag looks
for the scale, the Scan tab lists the scales it hears nearby, with a
**Use this scale** button. Then scan a spool's tag and put the spool on the
scale, in either order. Once the weight settles, LaneTag sends the gross
weight to Spoolman (`PUT /api/v1/spool/{id}/measure`). Spoolman takes off
the empty spool's weight, set on the spool or its filament, and keeps what
is left. The result appears as the scan's status:
"Weighed 1012 g: 812 g left of ...".

If the wrong spool was on the scale, **Undo weight** on the Scan tab puts
the spool back to what Spoolman had before this scan's weight (LaneTag
reads the spool's used weight before it sends the first one). The weight
still on the pan is not sent again on its own; lift the spool, or put the
right one on, and the new weight is.

- **Which spool:** the spool the printer found for the tag, or the spool ID
  on the tag. Failing those, LaneTag uses the spool Spoolman's tag scanning
  matched or a tag linked to a spool in Spoolman.
- **Which Spoolman:** the **Spoolman (no printer)** entry when it is the
  active target, else the **Report every scan to Spoolman at** address, else
  any Spoolman entry.
- **When:** up to 2 minutes after a scan, and again when the settled weight
  changes by 2 g or more. Less than 50 g is ignored. A spool left on the
  scale from the last weighing is not sent to the next scanned tag. Set
  **Send the weight** to **Only with the Send button** to send by hand from
  the Scan tab.
- **AiLink zero:** these scales send the weight XORed with a value of their
  own, which is what they send with an empty pan. LaneTag learns it when the
  empty pan rests for 4 seconds (the scale never calls an empty pan
  settled), and keeps it for that scale. **Pan is empty** on the Scan tab
  sets it at once.
- The scale takes one Bluetooth connection: close its own app (and SpoolKid)
  while LaneTag holds it. Scales switch themselves off when idle; LaneTag
  reconnects when the scale is switched on again.

Frame formats: SpoolKid's captures (Etekcity, CA, AiLink) and
[ha-renpho-food-scale](https://github.com/lapelotanodobla/ha-renpho-food-scale)
(Renpho). `tools/scale/test_scale_frames.cpp` checks the decoders on a PC
against those frames. Tested on hardware: an ESP32-C3 with a Renpho ES-SNG01
(weight, tare, sending to Spoolman). The other Bluetooth scales and the
HX711 have not run on hardware yet. While a Bluetooth scale is on, Wi-Fi
power saving stays on (Bluetooth and Wi-Fi share the radio), so the web page
can answer a little slower.

### The display

![The reader on an Ideaspark ESP32 with its built-in two-color 0.96" OLED, after a Snapmaker PLA SnapSpeed spool went into slot 1 of an AD5X as Spoolman spool 14](docs/oled-display.jpg)

With an OLED set up under **Settings > Display**, the reader shows:

* at the bottom, the active printer and its slot (`Ask`, `Slot 1`-`4` on the AD5X, `T0`-`T3`
  on the Creator 5, `Head 1`-`4` on the Snapmaker U1); pressing the slot button shows the slot in large type
* after a scan, the filament it found: the material in the top 16 rows (the
  yellow band on two-color OLEDs), brand, the Spoolman spool
  (`#19`), a color name with its hex value (the screen is monochrome) and
  the nozzle temperature, then what happened (sent, assigned, pick the slot
  on the printer, or the error). Tags only the LaneTag for Klipper plugin can decode show
  the printer's name for the spool.
* with no scan for 5 minutes: "Ready" and the IP address, or the reader error
* in setup mode: the setup network, its password and the address to open

The screen turns off after 10 minutes without a change (OLEDs burn in) and
comes back on the next scan or button press; **Screen off after** changes
this. The display may share the PN532's I2C pins. With the PN532 on I2C, a
display on other pins needs a second I2C bus, which the ESP32-C3 does not
have; with the PN532 on HSU or SPI (or an RC522/PN5180) the display can go on any
two free pins. Boards with a built-in 0.96" OLED (Ideaspark ESP32 and
similar) have it on SDA 21 / SCL 22 at 0x3C.

![An ESP32-C3 SuperMini with a PN532 (HSU) and a separate 0.96" two-color OLED on SDA 6 / SCL 7, after a Snapmaker PLA SnapSpeed spool went into head 1 of a Snapmaker U1 as Spoolman spool 14](docs/u1-c3-oled.jpg)

If the display stays dark, **Settings** shows why: which addresses answer on
its pins, whether SDA or SCL is held low, or that nothing answers at all
(usually a loose jumper, VCC/GND, or SDA and SCL swapped).

### A 16x2 character LCD

![A 1602 I2C LCD on an ESP32-C3 SuperMini after a scan of a PLA Strawberry spool: the filament name and the LaneTag for Klipper status scroll along the two rows](docs/lcd1602-display.jpg)

The common "1602 I2C" LCD (an HD44780 with a PCF8574 backpack) works too:
choose **LCD 1602** under **Settings > Display**, its SDA and SCL pins and
address **0x27** (**0x3F** on backpacks with a PCF8574A). It shows the same
screens as the OLED in two rows of 16 characters, and rows too long for it
scroll:

* idle: the active printer and its slot, then the IP address
* after a scan: the filament (and Spoolman spool `#19`), then brand, color,
  nozzle temperature and what happened, or the error or the slot to pick
* the slot button: `Scans -> Slot 2`

These modules run on 5 V: below that the characters are barely visible.
Power the module from 5V (VIN), not 3V3. The backpack's pull-ups then
hold SDA and SCL at 5 V, which the ESP32 is not made for. Take its two
pull-up resistors off (or use a level shifter) and put 4.7 kΩ pull-ups to
3V3 instead; the PCF8574 reads 3.3 V fine. If the screen lights but stays
empty, or shows a row of blocks, turn the contrast trimmer on the back.
**Screen off after** switches the backlight off.

### The CYD touch screen

![The reader on a CYD with a PN532 in HSU mode, after a Snapmaker PLA SnapSpeed spool went into slot 4 of an AD5X as Spoolman spool 14](docs/cyd-display.jpg)

On an ESP32-2432S028, choose **CYD 2.8" touch** under **Settings >
Display** (the `cyd` build starts with it). There are two versions of the
board: if the picture is mirrored or only fills a square, pick **CYD 2.8"
touch, ST7789** instead (usually the version with a USB-C port). The screen
shows:

* at the top, the active printer: **tap it for the next printer** (the
  triangle shows when there is more than one), with the reader's IP address
* after a scan, a swatch in the filament's color, the material, brand, the
  Spoolman spool, color name and hex value, the nozzle temperature and
  what happened
* when a scan waits for its slot, four buttons: **tap one to put the scan
  there**, instead of choosing on the printer or the web page
* at the bottom, the reader's fixed slot: **tap Ask, 1-4 (T0-T3 on the
  Creator 5)** to change it; the same setting as the BOOT button and **Slot
  for this reader**, saved at once
* **Write** in the header opens the tag writer (see [Writing Spoolman spools
  to tags](#writing-spoolman-spools-to-tags-experimental)): Spoolman's spools,
  five to a page with ▲/▼, each with its color, ID, name and grams left.
  **Material** and **Brand** step through the materials and brands in the
  list (tap again for the next, until **all**). Tap **Spools** at the top to
  switch to **Filaments** for a new spool (those with no spool yet first),
  **Wipe** to wipe and unlink the next tag held up, **< Back** to leave. Tap a spool and hold a tag to the reader; tap the bar
  at the bottom to cancel. The picker closes after two minutes untouched or
  when a tag is scanned. The ESP32-C6-Touch-LCD-1.47 has the same picker,
  four rows to a page.

The backlight turns off after **Screen off after** minutes without a
change; a touch wakes it (that touch does nothing else).

### The Waveshare ESP32-C6-LCD-1.47 and ESP32-C5-LCD-1.47

![The reader on a Waveshare ESP32-C5-LCD-1.47 with a PN532 in HSU mode, ready, with scans going straight into slot 4 of an AD5X](docs/lcd147-ready.jpg)

![The same board after a Creality PLA Strawberry Milk spool went into slot 4 of an AD5X as Spoolman spool 76](docs/lcd147-scan.jpg)

The two boards look the same and show the same screens (the photos are of
the C5 one). The `esp32-c6-lcd` and `esp32-c5-lcd` builds show them on the
board's 1.47"
172x320 screen, turned sideways and without touch: the printer and the
fixed slot are changed with the BOOT button or on the web page, and a scan
waiting for its slot is put into one on the printer or the web page. The
screen uses GPIO 6, 7, 14, 15, 21 and 22 and the C6's only SPI bus, so the
reader is a PN532: in HSU mode, PN532 TXD to GPIO 17 (RX on the header),
RXD to GPIO 16 (TX), or over I2C on GPIO 19 (SDA) and 20 (SCL). The RGB LED
(a WS2812 on GPIO 8) shows the scan colors.

On the **ESP32-C5-LCD-1.47** the screen uses GPIO 6, 7, 10, 23, 24 and 26.
The PN532 goes on the header's RXD and TXD pins: PN532 TXD to **RXD**
(GPIO 12), RXD to **TXD** (GPIO 11), VCC to 3V3 and GND to GND, or over I2C
on GPIO 2 (SDA) and 3 (SCL). The WS2812 is on GPIO 8 here too.

The **ESP32-C6-Touch-LCD-1.47** (`esp32-c6-touch-lcd` build) has a JD9853
screen of the same size with an AXS5106L touch controller, so it has the
CYD's touch buttons: tap the printer name for the next printer, the bottom
row for the fixed slot, and a waiting scan's slot buttons (they take the
bottom row while it waits). The screen uses GPIO 1, 2, 14, 15, 22 and 23,
the touch controller 20 and the I2C bus on GPIO 18 (SDA) and 19 (SCL). The
PN532 goes on TX/RX in HSU mode as on the other C6 board (TXD to GPIO 17,
RXD to GPIO 16), or on that I2C bus (it then shares 18 and 19 with the
touch controller). This board has no RGB LED.

The **ESP32-C6-LCD-1.69** (`esp32-c6-lcd169` build) has a 1.69" 240x280
ST7789, shown sideways as 280x240 with the CYD's full-size screens (without
touch: the BOOT button changes the slot). The screen uses GPIO 1-6, the
audio 19-23, GPIO 15 keeps the board on when it runs from its battery and
18 is the PWR button. The PN532 goes on GPIO 17 (to the PN532's TXD) and 16
(to its RXD) in HSU mode, or on the I2C bus on GPIO 8 (SDA) and 7 (SCL),
which it shares with the board's motion sensor, clock and audio codec. No
RGB LED.

#### Voice commands (ESP32-C6-LCD-1.69)

The 1.69" board has a microphone, so the `esp32-c6-lcd169` build takes
voice commands: hold the **PWR** button, say a command, let go. The bottom
of the screen shows "Listening..." and then what it heard and did:

| Command | Does |
|---|---|
| Next printer / Previous printer | switches the active printer |
| Lane 1 ... Lane 4 | sets the slot scans go to; with a scan waiting for its slot, puts it there |
| Ask | scans ask for their slot (LaneTag for Klipper printers) |

Recognition runs on the board itself, with no server or internet: it
compares what it hears with recordings of your own voice (MFCC features and
dynamic time warping, in fixed point since the C6 has no FPU). Train it
under **Settings > Voice commands**: click **Train** for a command, then
hold PWR and say it three times. Any words work, in any language. **Add 3
more** keeps up to six takes per command; takes from another day, or with
the board held differently, make it noticeably surer. It knows the voice
it was trained with. A press shorter than about a third of a second is
ignored, and an answer that is too close between two commands shows "Not
sure what was said" instead of doing the wrong thing.

`/api/voice/last.wav` is the last recording, and
`POST /api/voice/take?command=N&take=T` with a WAV file (`curl -F
file=@take.wav`) stores a take made from a recording.
[tools/voice](tools/voice) has a PC build of the matcher (`eval.cpp`) to
test settings against recorded takes, and `capture.sh` to save every
attempt's recording while training.

This build uses the 8 MB partition layout (1.5 MB for the voice takes), so
the first install is over USB; updates after that work over Wi-Fi.

### The ideaspark ESP32 1.9" and 1.14" LCD

Classic ESP32 (WROOM-32) boards with a CH340 USB port and a small ST7789
screen: 170x320 on the 1.9" board (`ideaspark-lcd19` build), 135x240 on
the 1.14" one (`ideaspark-lcd114`, with a tighter layout for its 135 rows).
Both show the same screens as the 1.47" boards above, turned sideways and
without touch: the printer and the fixed slot are changed with the BOOT
button or on the web page. The screen uses GPIO 2, 4, 15, 18, 23 and 32
(D2, D4, D15, D18, D23 and D32 on the header: leave them free) and the
VSPI bus, so the reader is a PN532: in HSU mode, PN532 TXD to **RX2**
(GPIO 16), RXD to **TX2** (GPIO 17), VCC to 3V3 and GND to GND, or over
I2C (GPIO 21 SDA, 22 SCL by default). The boards have no LED of their own
(GPIO 2 is the screen's); D25, D26, D27 and D33 are free for an LED or an
active buzzer.

## Tag formats

| Format | Decoded on the reader | Decoded by LaneTag for Klipper |
|--------|-----------------------|---------------------|
| OpenSpool (NDEF JSON) | yes | yes |
| Spoolman links and nfc2klipper `SPOOL:` | spool ID only | yes, with the Spoolman lookup |
| Bambu Lab (MIFARE Classic) | yes | yes |
| Creality (MIFARE Classic) | yes | yes |
| Snapmaker U1 (MIFARE Classic) | yes | yes |
| Elegoo (NTAG) | yes | yes |
| SpoolEase, Anycubic, Qidi | yes | yes |
| OpenTag3D (NDEF) | yes, needs testing | yes |
| TigerTag (NTAG, offline ID tables) | yes, needs testing | yes |
| Simple text (`PLA:FF0000`, JSON) | yes | yes |
| OpenPrintTag (ISO 15693) | yes, with a PN5180 (the PN532 and RC522 cannot read ISO 15693) | yes |

The reader also writes OpenSpool and OpenPrintTag tags for Spoolman spools;
see [Writing Spoolman spools to tags](#writing-spoolman-spools-to-tags-experimental).

The reader's OpenTag3D and TigerTag decoders are ported from LaneTag for Klipper but
have not been tried with real tags yet; reports either way are welcome.

The reader derives the Bambu, Creality and Snapmaker MIFARE keys from each
tag's UID, as LaneTag for Klipper does, so those tags are read completely. Reading real
Bambu Lab spool tags is tested and works. With the
LaneTag for Klipper method the raw read is decoded on the printer, with LaneTag for Klipper's own
decoders.

## Notes

* The reader and the printers talk plain HTTP on your local network
  (Bambu and Anycubic printers: MQTT over TLS, but the printer's
  certificate is not checked). Do not
  expose the reader or the printers to the internet. Set a page password if
  others share your network.
* A tag that only names a Spoolman spool (a Spoolman QR/NFC link) has no
  material or color of its own: use the LaneTag for Klipper method, which looks it up.
* The reader sends a tag once; take it away and back to send it again, or
  press **Read the tag again**.

## Web API

The page uses a small JSON API, also usable from scripts: `GET /api/status`
(reader, Wi-Fi, last scan), `GET/POST /api/config`, `POST /api/active
{"printer": n}`, `GET /api/slots?printer=n`, `POST /api/assign
{"printer": n, "slot": s}`, `POST /api/fixed_slot {"printer": n, "slot": s}`
(0: ask), `POST /api/page_only {"on": true}` (test scans: shown on the page, sent to no printer or Spoolman, until a printer is picked or a restart), `POST /api/resend`, `POST /api/cancel`,
`POST /api/test`, `POST /api/rescan`, `POST /api/clear`, `GET /api/networks`,
`POST /api/discover` (start a printer search) and `GET /api/discover` (its
progress and the printers found so far),
`POST /api/restart`, `GET /api/spools` and `GET /api/filaments` (Spoolman's spools and filaments), `POST /api/write
{"spool": id, "format": "auto"|"openspool"|"openprinttag", "force": false}` (write the
spool to the next tag; `"force": true` overwrites vendor data such as an Elegoo tag's; `{"filament": id}` adds a new spool of that
filament when the tag is written; `{"wipe": true}` wipes the next tag
and unlinks it in Spoolman; `{"cancel": true}` stops waiting; progress in the
`write` object of `/api/status`), `POST /update` (firmware upload), and `POST /api/ota
{"url": release file, "sha256": hex}` (install a release from GitHub) with
`GET /api/ota` (its progress). Builds with the scale (see above) add `POST /api/scale
{"send": true}` (send the weight on the pan for the last scan), `{"undo": true}`
(put that spool back to its weight before the scan),
`{"tare": true}` and `{"calibrate": grams}` (HX711), and a `scale` object in `/api/status`. The protocol between the
reader and LaneTag for Klipper is in that plugin's
[docs/remote-api.md](https://github.com/DIEHARDave/lanetag-klipper/blob/main/docs/remote-api.md).

## Credits

The tag reading, decoders and key derivations are ported from
[LaneTag for Klipper](https://github.com/DIEHARDave/lanetag-klipper), which adapted them from
[OpenRFID](https://github.com/suchmememanyskill/OpenRFID) (GPL-3.0), building
on the Bambu Research Group RFID guide, the Creality CFS RFID research,
DnG-Crafts' ACE-RFID and U1-RFID, and the TigerTag project. The stock
Flashforge API details come from GhostTypes'
[ff-5mp-api](https://github.com/GhostTypes/ff-5mp-api-ts) documentation. The Bambu
`ams_filament_setting` command follows
[ha-bambulab](https://github.com/greghesp/ha-bambulab), and the Generic
preset IDs come from BambuStudio's filament profiles. The Happy Hare and AFC
commands follow their sources (`MMU_GATE_MAP`, `MMU_SPOOLMAN`, and AFC's
lane commands). The Anycubic LAN handshake and topics follow
[anycubic_ha_local](https://github.com/alexmohr/anycubic_ha_local)'s
validated protocol notes, and the ACE `setInfo` payload
[anycubic-cloud-api](https://pypi.org/project/anycubic-cloud-api/). The Qidi Box variables follow
[qidi-spoolman-sync](https://github.com/mikiahgroff/qidi-spoolman-sync) and
HelixScreen's Qidi Box backend. The Creality CFS protocol follows
[creality-orca-integration](https://github.com/heydemoura/creality-orca-integration)'s
protocol notes and [ha_creality_ws](https://github.com/3dg1luk43/ha_creality_ws).

## License

GPL-3.0, see [LICENSE](LICENSE).
