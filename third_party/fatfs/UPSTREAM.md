# Upstream no-OS-FatFS Provenance

Files in `third_party/fatfs/` are vendored from Carl Kugler's **no-OS-FatFS-SD-SDIO-SPI-RPi-Pico** library (providing RP2350-compatible 4-bit SDIO + FatFs support):

- **Repository:** `https://github.com/carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico`
- **Pinned Commit:** `8a0a43b` (`Merge pull request #81 from carlk3/dev`)
- **License:** Apache License 2.0 (see `third_party/fatfs/LICENSE`; compatible with GPLv3)
- **Notes:** Nested `.git/` and unused `examples/` were removed for clean vendoring; `LICENSE`, `README.md`, `include/`, and `src/` are preserved intact.
