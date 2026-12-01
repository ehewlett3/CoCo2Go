# CoCo2Go — Screen-Touch Input Programming Guide

Tapping directly on the upper `240 × 180` TRS-80 Color Computer display feeds **three simultaneous, zero-ROM-patch input tiers** — so both classic 1980s software and brand-new touch-aware Color BASIC or 6809 assembly programs work seamlessly.

---

## Coordinate Mapping

Every tap on the upper `240 × 180` CoCo viewport (`y = 0..179`) is mapped deterministically to CoCo display coordinates:

| Coordinate | Range | Formula |
|---|---|---|
| Character Column (`col`) | `0..31` | `floor(x * 32 / 240)` |
| Character Row (`row`) | `0..15` | `floor(y * 16 / 180)` |
| `PRINT @` Offset (`pos`) | `0..511` | `row * 32 + col` |
| Active VDG Pixel X (`px_x`) | `0..255` | `floor(x * 256 / 240)` |
| Active VDG Pixel Y (`px_y`) | `0..191` | `floor(y * 192 / 180)` |

---

## Tier 1: Native BASIC Functions `TAP(0..7)` & `TCH(0..7)`

When **Disk Extended Color BASIC** boots, CoCo2Go maps an original 152-byte open-source 6809 extension ROM into `$FC00–$FDFF` (using **0 bytes** of user BASIC RAM and modifying **0 bytes** of any Tandy/Microsoft ROM) and registers **`TAP(n)`** and **`TCH(n)`** via Color BASIC's official RAM `COMVEC` table (`$013E–$0151`).

*(Why `TAP`/`TCH` instead of `TOUCH`? Color BASIC's greedy tokenizer matches the primary keyword `TO` first, which would split `TOUCH` into `TO` + `UCH`! `TAP` and `TCH` have zero prefix collisions and are fast to type on a 2.8" screen.)*

`USR9(0..7)` is also wired to the exact same evaluator as a universal fallback (and works in Extended Color BASIC even without Disk BASIC; plain Color BASIC without ECB wires `USR(0..7)`).

| Expression | Return Value |
|---|---|
| `TAP(0)` | `PRINT @` offset (`0..511`), or `-1` if never touched |
| `TAP(1)` | Character column (`0..31`), or `-1` |
| `TAP(2)` | Character row (`0..15`), or `-1` |
| `TAP(3)` | Active CoCo pixel X (`0..255`), or `-1` |
| `TAP(4)` | Active CoCo pixel Y (`0..191`), or `-1` |
| `TAP(5)` | Status: `0` = idle, `1` = finger currently down, `2` = latched tap *(reading `2` automatically clears the tap latch)* |
| `TAP(6)` | ASCII code (`32..95`) of the character currently displayed at the touched cell, or `-1` |
| `TAP(7)` | Raw MC6847 VDG screen RAM byte at `$0400 + TAP(0)`, or `-1` |

### Example 1: Tap-to-Plot Screen Sketchpad
```basic
10 CLS
20 PRINT @ 0,"TAP ANYWHERE ON SCREEN";
30 IF TAP(5)<>2 THEN 30
40 PRINT @ TAP(0),"*";
50 GOTO 30
```

### Example 2: Touch-Driven Menu Reading On-Screen Characters
```basic
10 CLS
20 PRINT @ 64,"TAP A LETTER:  [A]  [B]  [Q]"
30 IF TAP(5)<>2 THEN 30
40 C=TAP(6):IF C<65 OR C>90 THEN 30
50 PRINT @ 160,"YOU TAPPED: ";CHR$(C);" (COL";TAP(1);"ROW";TAP(2);")  "
60 IF C=81 THEN END
70 GOTO 30
```

### Example 3: Continuous Finger Drawing in `PMODE 4`
```basic
10 PMODE 4,1:SCREEN 1,1:PCLS
20 IF TAP(5)=0 THEN 20
30 PSET(TAP(3),TAP(4),1)
40 GOTO 20
```

---

## Tier 2: Virtual Touch I/O Peripheral (`$FF70–$FF77`)

Works from **any** BASIC (via `PEEK`/`POKE`) or 6809 machine language — even when a cartridge occupies `$C000–$FEFF` or Disk BASIC is not loaded.

| Address | Decimal | R/W | Name | Description |
|---|---:|---|---|---|
| `$FF70` | `65392` | R | `TCH_STAT` | Bit 0: finger down (`1`); Bit 1: latched tap since clear (`2`); Bit 2: drag active (`4`); Bits 4..6: touch point count |
| `$FF71` | `65393` | R | `TCH_COL` | Last touched character column (`0..31`), or `255` (`$FF`) if untouched |
| `$FF72` | `65394` | R | `TCH_ROW` | Last touched character row (`0..15`), or `255` (`$FF`) if untouched |
| `$FF73` | `65395` | R | `TCH_POS_H` | High byte of `PRINT @` offset (`0..1`) |
| `$FF74` | `65396` | R | `TCH_POS_L` | Low byte of `PRINT @` offset (`0..255`) |
| `$FF75` | `65397` | R | `TCH_PX_X` | Active VDG pixel X (`0..255`) |
| `$FF76` | `65398` | R | `TCH_PX_Y` | Active VDG pixel Y (`0..191`) |
| `$FF77` | `65399` | R | `TCH_CHAR` | ASCII character at touched cell in current VDG screen RAM |
| `$FF77` | `65399` | W | `TCH_CTRL` | Bit 0: write `1` to clear tap latch & FIRQ; Bit 1: enable KoalaPad `JOYSTK` mirror (default `1`); Bit 2: enable FIRQ on tap |

### Example: Reading Raw `$FF70–$FF77` in Plain Color BASIC
```basic
10 IF (PEEK(65392) AND 2)=0 THEN 10
20 C=PEEK(65393):R=PEEK(65394)
30 POKE 65399,3
40 PRINT "COL=";C;" ROW=";R;" POS=";R*32+C
50 GOTO 10
```

---

## Tier 3: Classic CoCo KoalaPad / `JOYSTK(0..1)` Mirror

Whenever the lower panel is in **Keyboard Mode** (and `TCH_CTRL` bit 1 is set, which is the default), touching the upper CoCo screen automatically mirrors onto the **Right Joystick** analog axes (`JOYSTK(0)` / `JOYSTK(1)`) and Right Fire Button (`PEEK(65280)` bit 0):

- `JOYSTK(0)` = `col * 2 + 1` → recover exact column via `INT(JOYSTK(0) / 2)` (`0..31`)
- `JOYSTK(1)` = `row * 4 + 2` → recover exact row via `INT(JOYSTK(1) / 4)` (`0..15`)
- `(PEEK(65280) AND 1) = 0` while finger is touching the CoCo screen!

When you toggle the lower panel into **`[JOY]` Touchpad Joystick Mode**, the lower touchpad takes exclusive ownership of `JOYSTK(0..1)` and the fire button (so accidental screen taps never hijack your game joystick), while Tiers 1 (`TAP()`) and 2 (`$FF70–$FF77`) remain active.
