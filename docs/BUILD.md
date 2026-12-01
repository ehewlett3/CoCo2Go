# CoCo2Go — Build, Flash & Developer Guide

This guide covers setting up the build environment on macOS and Linux, running the headless host test suite, building and flashing the RP2350 firmware, packing internal Flash media, and using the USB CDC serial bridge.

---

## 1. Installing Prerequisites

### macOS (Apple Silicon / Intel)

1. **Install CMake, Ninja, and `picotool` via Homebrew:**
   ```bash
   brew install cmake ninja picotool
   ```
2. **Install the Arm GNU Toolchain (with Cortex-M33 newlib):**
   > **Note:** Homebrew's `arm-none-eabi-gcc` formula sometimes omits newlib standard C headers (`stdint.h`). Installing the official [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi.tar.xz` on Apple Silicon) avoids missing-header errors.

   You can install it system-wide or extract it right into `.deps/arm-toolchain` inside the repo (automatically detected by `CMakeLists.txt` and ignored by git).
3. **Clone the Raspberry Pi Pico SDK (2.x):**
   ```bash
   git clone --depth 1 https://github.com/raspberrypi/pico-sdk.git .deps/pico-sdk
   git -C .deps/pico-sdk submodule update --init --depth 1
   ```
   *(Or point `PICO_SDK_PATH` to an existing Pico SDK 2.x checkout anywhere on your machine.)*

### Linux (Debian / Ubuntu)

```bash
sudo apt install cmake ninja-build gcc-arm-none-eabi libnewlib-arm-none-eabi build-essential python3 git
git clone --depth 1 https://github.com/raspberrypi/pico-sdk.git .deps/pico-sdk
git -C .deps/pico-sdk submodule update --init --depth 1
```
Optional: build/install [`picotool`](https://github.com/raspberrypi/picotool) for CLI flashing (otherwise drag-and-drop `.uf2` in BOOTSEL mode works on every OS).

---

## 2. Building & Running Host Tests

CoCo2Go compiles its entire CoCo 1/2 machine core, VDG, text-safe scaler, keyboard matrix, touch UI, and FlashFS against a headless POSIX HAL (`COCO2GO_TARGET=HOST`) with `-Wall -Wextra -Werror`:

```bash
cmake -B build-host -G Ninja -DCOCO2GO_TARGET=HOST
cmake --build build-host
ctest --test-dir build-host --output-on-failure -V
```

Included CTest suites (`tests/`):
- `test_6809_diag` — Boots the built-in 6809 diagnostic ROM and verifies VSYNC IRQ cadence (60 Hz) and VDG screen RAM output.
- `test_keyboard_matrix` — Verifies PIA0 8×7 matrix scanning and auto-shift BASIC punctuation sequencing (`HI"2+2=4"`).
- `test_touch_viewport` — Verifies `240×180 → 256×192 → 32×16` cell mapping, `$FF70–$FF77` registers, tap latching, and KoalaPad joystick arbitration.
- `test_touch_e2e` — End-to-end held-key debounce regression, auto-shift macro typing, FlashFS CRC32 validation, `[LOAD]` media picker + `.CAS` header scanning, viewport touch, joystick mode + 8 px dead-zone safety gap.
- `test_vdg_render` — Verifies MC6847 normal/inverted polarity, text-safe vertical scaling (all 7 glyph rows preserved on all 16 text rows), and PMODE 4 NTSC artifact phases.

---

## 3. Building & Flashing RP2350 Firmware

```bash
cmake -B build-pico -G Ninja -DCOCO2GO_TARGET=PICO \
  -DPICO_SDK_PATH=/path/to/pico-sdk \
  -DPICO_TOOLCHAIN_PATH=/path/to/arm-gnu-toolchain
cmake --build build-pico
```
*(If `.deps/pico-sdk` and `.deps/arm-toolchain` exist in the repository root, `CMakeLists.txt` picks them up automatically without needing `-D` flags.)*

Build output: `build-pico/coco2go.uf2` (~190 KB text, ~215 KB static BSS out of 520 KB SRAM).

### Flashing via `picotool`
```bash
picotool load -f -v -x build-pico/coco2go.uf2
```
`-f` asks running CoCo2Go firmware to reboot into BOOTSEL automatically over USB CDC, flashes `0x10000000`, verifies, and reboots into the emulator.

### Flashing via Drag-and-Drop
Hold the board's `BOOT` button, press `RESET` (or plug in USB-C while holding `BOOT`), then copy `build-pico/coco2go.uf2` onto the mounted `RP2350` volume.

---

## 4. 16 MB Internal Flash Memory Map

| Address Range | Size | Contents |
|---|---|---|
| `0x10000000 – 0x100FFFFF` | 1 MB | CoCo2Go firmware (`coco2go.uf2`, ~190 KB used) |
| `0x10100000 – 0x10FFFFFF` | 15 MB | `"C2GF"` CRC32-verified Internal Flash Media Volume (`tools/pack_media.py`) |

Flashing firmware (`coco2go.uf2`) only touches sectors starting at `0x10000000`; flashing media (`tools/pack_media.py --flash`) only writes starting at `0x10100000`.

### Packing & Flashing Media
```bash
# Auto-scans workspace folders ROMs/, tapes/, disks/, carts/:
python3 tools/pack_media.py --flash

# Or specify files explicitly:
python3 tools/pack_media.py --no-auto \
  --rom /path/to/bas12.rom \
  --rom /path/to/extbas11.rom \
  --rom /path/to/disk11.rom \
  --tape /path/to/game.cas \
  --disk /path/to/mydisk.dsk \
  --cart /path/to/pak.ccc \
  --flash
```

---

## 5. USB CDC Serial Console & Keyboard Bridge

CoCo2Go enables `pico_stdio_usb` at 115200 baud (`/dev/cu.usbmodem*` on macOS, `/dev/ttyACM0` on Linux):
- **Telemetry:** Prints boot diagnostics (detected touch IC, ROM/Flash mount status) and a periodic heartbeat (`touch_ic`, `fps`, `frames`, `mode`, `paused`, `storage`, `flash`).
- **Host Keyboard Typing:** Any ASCII characters sent over USB serial are injected into the CoCo's PIA0 keyboard matrix (`key_matrix_enqueue_ascii`), letting you type or paste BASIC listings directly from your Mac/PC!

---

## 6. Regenerating Open-Source 6809 ROM Headers

Two compact, 100% original 6809 ROMs are generated by Python scripts in `tools/`:

```bash
# Built-in 6809 bring-up & hardware diagnostic ROM -> src/core/diag_rom.h
python3 tools/gen_diag_rom.py

# $FC00-$FDFF TAP(0..7)/TCH(0..7) Color BASIC extension -> src/core/touch_basic_ext.h
python3 tools/gen_touch_basic_ext.py
```

---

## 7. Architecture Notes

- **Core 0 (`src/main.c`):** Runs the paced 59.92 Hz CoCo machine (`coco_run_frame`: 262 scanlines/frame, 57 cycles/line @ 0.895 MHz, scanline MC6847 rendering, 31.44 kHz audio synthesis, HSYNC/VSYNC PIA interrupts, and optional `instruction_hook` instant `BLKIN`/`CSRDON` tape loading).
- **Core 1 (`core1_ui_loop`):** Drives ST7789T3 ping-pong 16-line RGB565 SPI DMA streaming, interrupt-driven CST328/CST3530 capacitive multi-touch polling, lower-panel Keyboard / `[LOAD]` / Joystick UI, full-screen `[MENU]` OSD, and PIO1 I²S audio DMA.
- **Zero-Malloc Runtime:** All framebuffers, guest 64 KB RAM, ROM banks, file handles, and XRoar's `MC6809` state are statically allocated for deterministic embedded operation.
