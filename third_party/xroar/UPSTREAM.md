# Upstream XRoar Provenance

Files in `third_party/xroar/` are vendored verbatim from Ciaran Anscomb's **XRoar** emulator:

- **Repository:** `https://www.6809.org.uk/git/xroar.git`
- **Pinned Commit:** `62d346f6` (`mc6821: fix the irq fix`)
- **License:** GNU General Public License v3.0 or later (see repository root `LICENSE`)
- **Vendored Files:**
  - `mc6809.h`, `mc6809.c`, `mc6809_common.c`, `mc680x/mc680x_ops.c` (Motorola MC6809E cycle-accurate CPU core)
  - `font-6847.h`, `font-6847.c`, `font-6847t1.h`, `font-6847t1.c` (MC6847 / MC6847T1 VDG character ROMs)
- **Shim Layer:** `third_party/xroar/shim/` provides zero-allocation bare-metal stub headers so the vendored upstream files compile unmodified on both RP2350 (Pico SDK) and Host C11 targets.
