# CoCo2Go

**A pocket-sized TRS-80 Color Computer 1/2 (64 KB) emulator for the Waveshare RP2350-Touch-LCD-2.8** — featuring a portrait split-screen capacitive touch keyboard, toggleable touchpad joystick, lower-panel media launcher, instant `CLOAD`/`CLOADM`, 15 MB internal Flash media storage, and character-position touchscreen input for Color BASIC.

> **Legal Notice:** CoCo2Go contains **no copyrighted Tandy or Microsoft ROMs, tapes, disks, or cartridges**. You must supply your own legally obtained Color BASIC / Extended Color BASIC / Disk BASIC ROM images (and software). Without external ROMs, CoCo2Go includes a built-in open-source 6809 hardware diagnostic ROM so you can test the display, touch keyboard, joystick, and screen touch immediately.

---

## Features

- **Cycle-Accurate CoCo 1 / CoCo 2 (64 KB) Emulation**
  - Motorola **MC6809E** CPU core vendored from [XRoar](https://www.6809.org.uk/xroar/) (GPLv3) running at authentic 0.895 MHz, with **MC6883 SAM** speed pokes (`POKE 65495,0` address-dependent ~1.6× and `POKE 65497,0` full 2× 1.79 MHz) plus a **`1X / 2X / 4X` CPU Speed** override in `[MENU]`.
  - Dual **MC6821 PIAs**, **MC6847 / MC6847T1 VDG** scanline renderer (Text, Semigraphics 4/6/8/12/24, CG1–CG6, RG1–RG6 / PMODE 4 with selectable NTSC Red/Blue or Blue/Red artifacting, plus optional CoCo 2B lowercase T1 font).
  - **Character-cell-aware portrait scaling (`256×192 → 240×180`)** that preserves all 7 vertical glyph rows and 5 horizontal glyph columns on every character cell with zero dropped text pixels.
  - **6-bit DAC & 1-bit sound** mixed with optional tactile touch key-click over **PIO I²S** to the onboard PCM5101A DAC & speaker amplifier.
  - **Cassette (`.CAS`)** with **instant Color BASIC `CSRDON`/`BLKIN` fast-load** (loads 13 KB tapes in ~0.02 s, with an optional `FASTCAS: OFF` switch in `[MENU]` for authentic cycle-accurate 1500-baud FSK playback).
  - **FD-502 Floppy Controller (`.DSK` / `.JVC`)** & **Program Pak Cartridges (`.CCC`, up to 32 KB)**.
- **Portrait Split-Screen Capacitive Touch UI (`240 × 320`)**
  - **Upper Panel (`240 × 180`):** Live 4:3 CoCo display with **3-tier character-position touchscreen input** (`TAP(0..7)` / `TCH(0..7)` BASIC functions, `$FF70–$FF77` I/O registers, and KoalaPad `JOYSTK(0..1)` compatibility).
  - **Lower Panel (`240 × 140`):** Switches cleanly without hiding the CoCo screen between:
    1. **Touch Keyboard:** High-contrast black-on-silver CoCo QWERTY (`ABC`) and one-tap auto-shifted BASIC punctuation (`123/SYM`) layers, sticky/locked `SHF`, full arrow keys, and a bottom-right `ENT` key.
    2. **`[LOAD]` Media Browser:** Lists all `.CAS`, `.DSK`/`.JVC`, and `.CCC` files from both Internal Flash and MicroSD. Opening a `.CAS` tape scans its program headers and offers 1-tap `CLOAD "NAME"` / `CLOADM "NAME"` while you watch the CoCo screen live on top.
    3. **`[JOY]` Touchpad Joystick:** Large analog touchpad (`168 × 140`, Spring / Hold / Digital-Arrow modes), dedicated lower-right `FIRE` button (`64 × 86`), an `8 px` safety dead-zone, and an upper-right `[KEY]` toggle (`64 × 38`).
- **Dual Storage: 15 MB Onboard Internal Flash + MicroSD (4-bit SDIO)**
  - Uses the Waveshare board's **16 MB Flash**: `0x10000000` (1 MB) holds CoCo2Go firmware (~190 KB), while `0x10100000` (**15 MB**) holds a CRC32-verified internal media volume (`tools/pack_media.py`) for ROMs, tapes, disks, and carts — **no MicroSD card required**.
  - Optional FAT32 MicroSD card support via 4-bit SDIO (`no-OS-FatFS-SD-SDIO-SPI-RPi-Pico`), seamlessly merged with internal Flash.
- **Dual-Role USB-C (PC Device Mode ↔ USB-C HID Keyboard Host Mode)**
  - When plugged into a computer, CoCo2Go enumerates as standard **USB CDC serial** + **`picotool` reset interface** (typing over `/dev/cu.usbmodem*` or `/dev/ttyACM0` injects keystrokes straight into the CoCo keyboard matrix while logging live FPS, battery, and IMU status).
  - When booted on **battery** (or on a 5 V OTG Y-splitter without a PC), CoCo2Go automatically switches into **USB-C HID Keyboard Host Mode** after 2.5 seconds (or switch anytime via `[MENU]` → `USB: PC MODE / KBD HOST`), mapping standard US-QWERTY keyboards onto the CoCo PIA0 matrix with full multi-key rollover, accurate CoCo punctuation translation, and `F1–F6` emulator hotkeys.
- **Battery Power Mode & QMI8658 IMU Auto-Rotate Full-Screen Landscape (`320 × 240`)**
  - Supports the Waveshare board's **MX1.25 3.7 V LiPo battery** (`GP26` power latch, 2-second hold on `GP25` power button or `[MENU]` → `PWR OFF`, live `GP27` ADC voltage & percentage).
  - Uses the onboard **QMI8658 6-axis IMU** (`I²C1 0x6B`) so that when a USB keyboard is connected and you rotate the display sideways (left or right), the on-screen keyboard automatically hides and the CoCo display expands across the entire **`320 × 240`** landscape screen (exact 5:4 upscale, zero dropped pixels!). Rotating upright or unplugging the keyboard automatically restores the portrait on-screen keyboard. You can also lock/cycle screen rotation manually via `F4` or `[MENU]` → `ROT: AUTO / LAND-R / LAND-L / PORT`.

---

## Portrait Layout (`240 × 320`)

```text
+------------------------------------------+ y = 0
|                                          |
|      TRS-80 Color Computer Display       |
|         240 x 180  (4:3, 32x16)          |
|   Tap directly for character-cell touch  |
|                                          |
+------------------------------------------+ y = 180
| [MENU] [LOAD] [123] [SHF]  60   [ JOY ]  |  Toolbar (20 px)
+------------------------------------------+ y = 200
|  Q   W   E   R   T   Y   U   I   O   P   |
|  A   S   D   F   G   H   J   K   L  CLR  |  Keyboard Mode (120 px)
| SHF  Z   X   C   V   B   N   M   <-  ->  |  (or [LOAD] Media List,
| 123  BRK    SPACE      ^   v     ENT     |   or [JOY] Touchpad+FIRE)
+------------------------------------------+ y = 319
```

---

## Supported Hardware

- **Board:** [Waveshare RP2350-Touch-LCD-2.8](https://www.waveshare.com/rp2350-touch-lcd-2.8.htm) ([Waveshare Wiki](https://www.waveshare.com/wiki/RP2350-Touch-LCD-2.8))
- **MCU:** Raspberry Pi RP2350A (Dual Cortex-M33 @ 150 MHz, 520 KB SRAM, 16 MB QSPI Flash)
- **Display:** 2.8" IPS `240 × 320` ST7789T3 (SPI1 @ 75 MHz + DMA)
- **Touch Controller:** Auto-detects **both** board revisions at boot:
  - **V1:** `CST328` (I²C1 `0x1A`)
  - **V2:** `CST3530` (I²C1 `0x58`)

<details>
<summary>Verified Waveshare RP2350-Touch-LCD-2.8 GPIO Pinout</summary>

| Subsystem | Pins | Notes |
|---|---|---|
| **ST7789T3 LCD** | `SCLK=GP10`, `MOSI=GP11`, `CS=GP13`, `DC=GP14`, `RST=GP15`, `BL=GP16` | SPI1 Mode 3 @ 75 MHz + 10 kHz PWM backlight |
| **Touch (I²C1)** | `SDA=GP6`, `SCL=GP7`, `TP_RST=GP17`, `TP_INT=GP18` | 400 kHz; auto-probes CST3530 (`0x58`) & CST328 (`0x1A`) |
| **IMU (I²C1)** | `SDA=GP6`, `SCL=GP7` | QMI8658 6-axis accelerometer/gyro (`0x6B`) for auto-landscape |
| **Battery** | `BAT_KEY=GP25`, `BAT_EN=GP26`, `BAT_ADC=GP27` | MX1.25 3.7 V LiPo latch, 2 s power-off button, ADC1 divider |
| **Audio (I²S)** | `BCK=GP2`, `LRCK=GP3`, `DIN=GP4` | PIO1 → PCM5101A DAC + NS4150B speaker amp |
| **MicroSD (SDIO)** | `CLK=GP19`, `CMD=GP20`, `D0=GP21`, `D1=GP22`, `D2=GP23`, `D3=GP24` | PIO0 4-bit SDIO via `no-OS-FatFS` |

</details>

---

## Quick Start: Build & Flash

Full prerequisite and troubleshooting details are in [docs/BUILD.md](docs/BUILD.md).

### 1. Prerequisites
- **CMake** (≥ 3.16), **Ninja**, **Python 3**
- **Arm GNU Toolchain** (`arm-none-eabi-gcc` with Cortex-M33 newlib, e.g. [Arm GNU Toolchain 14.2](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads))
- **[Raspberry Pi Pico SDK 2.x](https://github.com/raspberrypi/pico-sdk)** (cloned with submodules, set `PICO_SDK_PATH`)
- **[picotool](https://github.com/raspberrypi/picotool)** (optional, for one-command CLI flashing without touching the BOOT button)

*(Note: Both XRoar's MC6809/MC6847 sources and `no-OS-FatFS` are already vendored under `third_party/`, so no extra submodules are required.)*

### 2. Build & Run Host Unit Tests (No Hardware Required)
```bash
cmake -B build-host -G Ninja -DCOCO2GO_TARGET=HOST
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

### 3. Build RP2350 Firmware (`coco2go.uf2`)
```bash
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -B build-pico -G Ninja -DCOCO2GO_TARGET=PICO
cmake --build build-pico
```
If your Arm toolchain is not on `PATH`, pass `-DPICO_TOOLCHAIN_PATH=/path/to/arm-gnu-toolchain`.

### 4. Flash Firmware to the Board
- **Via `picotool`:**
  ```bash
  picotool load -f -v -x build-pico/coco2go.uf2
  ```
- **Or drag-and-drop:** Hold `BOOT`, tap `RESET` (or plug in USB-C while holding `BOOT`), and copy `build-pico/coco2go.uf2` onto the `RP2350` USB drive.

---

## Loading CoCo ROMs & Software

CoCo2Go checks **MicroSD** first and falls back transparently to **Internal 16 MB Flash** (merging directory listings from both). You only need **one** of these methods:

### Option A: Internal 16 MB Flash (No MicroSD Card Needed)
1. Place your own legally obtained files in local workspace folders (all ignored by `.gitignore`):
   - `ROMs/` — `bas12.rom` (required, or `bas13.rom`/`bas11.rom`/`bas10.rom`), `extbas11.rom` (optional), `disk11.rom` (optional)
   - `tapes/` — any `.cas` cassette files
   - `disks/` — any `.dsk` or `.jvc` floppy images (mounted write-protected from Flash)
   - `carts/` — any `.ccc` or `.rom` Program Pak cartridges (up to 32 KB)
2. Pack and flash straight to `0x10100000` (never overwrites your firmware at `0x10000000`):
   ```bash
   python3 tools/pack_media.py --flash
   ```

### Option B: FAT32 MicroSD Card
Format a MicroSD card as FAT32 and copy your files into:
```text
/coco/roms/bas12.rom
/coco/roms/extbas11.rom
/coco/roms/disk11.rom
/coco/tapes/*.cas
/coco/disks/*.dsk
/coco/carts/*.ccc
```

---

## Using CoCo2Go

- **Loading Tapes, Disks & Carts:** Tap the gold **`[LOAD]`** button on the keyboard toolbar. Select any `[CAS]`, `[DSK]`, or `[CRT]` file and tap **`[OPEN TAPE]` / `[MOUNT DSK]` / `[RUN CART]`**. Opening a `.CAS` tape parses its headers so you can tap any program on the tape and hit **`[CLOAD]`** / **`[CLOADM]`** for instant loading.
- **Settings Menu (`[MENU]`):**
  - Browse Disk 0 / Tape / Cart
  - Cycle **NTSC Artifact** colors (`OFF` / `RED/BLU` / `BLU/RED`)
  - Toggle **VDG Font** (`6847` / `COCO2`) & **Screen Rotation** (`AUTO` / `LAND-R` / `LAND-L` / `PORT`)
  - Cycle **Joystick Pad** (`SPRING` / `HOLD` / `ARROWS`) & toggle **Key Click**
  - Cycle **CPU Speed** (`1X` / `2X` / `4X`) & toggle **Cell Reticle**
  - Toggle **`TAP()` BASIC Extension** & **Instant `FASTCAS`** (`ON` / `OFF`)
  - Switch **USB Mode** (`PC MODE` / `KBD HOST`) & adjust **Backlight Brightness** (`25–100%`)
  - **Reset**, toggle the built-in **6809 Diagnostic ROM**, or **Power Off** (`PWR OFF` releases battery latch)
- **Battery Mode & External USB-C Keyboard:**
  - **Powering on battery:** Connect a 3.7 V LiPo pack to the side `MX1.25` BAT port (or power via a battery pack on the 5 V power header). Hold the side power button (`GP25`) for **2 seconds** (or tap `[MENU]` → `PWR OFF`) for a clean battery shutdown.
  - **USB-C Keyboard Host:** After 2.5 seconds without a PC host, CoCo2Go switches to **USB-C HID Keyboard Host Mode** automatically (a cyan **`KB`** badge appears on the toolbar when a keyboard connects).
  - **Hardware power note:** The Waveshare RP2350-Touch-LCD-2.8's `ETA6098` charger does **not** boost 3.7 V battery power back out to the USB-C `VBUS` pin. A **self-powered USB-C keyboard** (with its own internal battery) works directly on battery power; a **bus-powered USB keyboard** requires 5 V via a **USB-C OTG power-injection Y-splitter** or powered USB hub (both automatically switch into Keyboard Host Mode after 2.5 s).
  - **Full-Screen Landscape (`320 × 240`):** With a USB keyboard connected and `ROT: AUTO` (default), rotating the board sideways hides the on-screen keyboard and stretches the CoCo screen across the entire `320 × 240` display (in landscape, **2-finger tap anywhere** or press **`F1`/`F10`** to open `[MENU]`; single-finger touch still drives `TAP()`/`TCH()`).
  - **USB Keyboard Hotkeys:** `F1`/`F10` Menu, `F2` Load Browser, `F3` Joy/Key, `F4` Cycle Rotation (`AUTO`/`LAND-R`/`LAND-L`/`PORT`), `F5` Reset, `F6` CPU Speed (`1X`/`2X`/`4X`), `Esc`/`Ctrl+C` `BREAK`, `Home`/`Delete` `CLEAR`, `Backspace` `LEFT`.
- **Classic CoCo Speed Pokes:** Both `POKE 65495,0` (authentic address-dependent double speed; `POKE 65494,0` normal) and `POKE 65497,0` (full 1.79 MHz double speed; `POKE 65496,0` normal) work cleanly with zero video glitching.

---

## Screen-Touch Programming in Color BASIC

Tapping anywhere on the upper `240 × 180` CoCo screen immediately feeds three layers of touch input without modifying a single byte of any Tandy/Microsoft ROM. See **[docs/TOUCH_INPUT.md](docs/TOUCH_INPUT.md)** for complete documentation and examples.

Quick example in Disk Extended Color BASIC:
```basic
10 CLS
20 IF TAP(5)<>2 THEN 20
30 PRINT @ TAP(0),"*";
40 GOTO 20
```
- `TAP(0)` — `PRINT @` screen offset (`0..511`), or `-1` if untouched
- `TAP(1)` / `TAP(2)` — character column (`0..31`) / row (`0..15`)
- `TAP(3)` / `TAP(4)` — VDG pixel X (`0..255`) / Y (`0..191`)
- `TAP(5)` — status (`0` = idle, `1` = finger down, `2` = latched tap; reading clears latch)
- `TAP(6)` / `TAP(7)` — ASCII / raw VDG screen byte at touched cell
- Aliases: `TCH(0..7)` and `USR9(0..7)` (plus raw hardware registers `$FF70–$FF77` and KoalaPad `JOYSTK(0..1)`).

---

## Project Structure

```text
CoCo2Go/
├── CMakeLists.txt                  # Dual-target build (HOST CTest & PICO RP2350 UF2)
├── boards/
│   └── waveshare_rp2350_touch_lcd_28.h
├── docs/
│   ├── BUILD.md                    # Full build, flashing & developer guide
│   └── TOUCH_INPUT.md              # 3-tier touchscreen programming reference
├── src/
│   ├── main.c                      # Dual-core RP2350 entry point (Core 0 emu / Core 1 UI)
│   ├── core/                       # Portable CoCo 1/2 machine, VDG, PIA/SAM, FDC, CAS, FlashFS
│   ├── hal/                        # Platform-independent Display, Touch, Audio, Storage, System HALs
│   ├── platform/
│   │   ├── pico/                   # RP2350 ST7789 DMA, CST328/CST3530, PIO I2S, SDIO + FlashFS
│   │   └── host/                   # Headless POSIX HAL for fast desktop testing
│   └── ui/                         # Text-safe scaler, keyboard, [LOAD] media panel, joystick & OSD
├── tests/                          # 5 Host CTest suites (6809, PIA matrix, VDG, touch E2E)
├── third_party/
│   ├── xroar/                      # Vendored MC6809E & MC6847/T1 fonts (GPLv3) + bare-metal shim
│   └── fatfs/                      # Vendored no-OS-FatFS-SD-SDIO-SPI-RPi-Pico (Apache-2.0)
└── tools/
    ├── pack_media.py               # Packs ROMs/tapes/disks/carts into 15 MB internal Flash
    ├── gen_diag_rom.py             # Generates built-in open-source 6809 bring-up ROM
    └── gen_touch_basic_ext.py      # Generates $FC00 open-source TAP()/TCH() 6809 extension ROM
```

---

## License & Acknowledgments

CoCo2Go is licensed under the **GNU General Public License v3.0 or later** — see [LICENSE](LICENSE).

- **[XRoar](https://www.6809.org.uk/xroar/)** by Ciaran Anscomb (GPLv3) — Motorola MC6809E CPU core and MC6847 / MC6847T1 character ROM tables (`third_party/xroar/`).
- **[no-OS-FatFS-SD-SDIO-SPI-RPi-Pico](https://github.com/carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico)** by Carl Kugler (Apache-2.0) — RP2350 4-bit SDIO FatFs driver (`third_party/fatfs/`).
- **[Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk)** (BSD-3-Clause).
- **[Waveshare RP2350-Touch-LCD-2.8](https://www.waveshare.com/wiki/RP2350-Touch-LCD-2.8)** hardware documentation and ST7789T3 / CST328 / CST3530 initialization references.
