#!/usr/bin/env python3
"""
Generates src/core/touch_basic_ext.h — a compact, 100% original open-source
MC6809 BASIC extension mapped at $FC00-$FDFF (0 bytes of user BASIC RAM!).

Implements the TOUCH(n) BASIC function (and USR fallback) backed by $FF70-$FF77:
  TOUCH(0) -> PRINT @ screen offset (0..511), or -1 if untouched
  TOUCH(1) -> Character column (0..31), or -1 if untouched
  TOUCH(2) -> Character row (0..15), or -1 if untouched
  TOUCH(3) -> Active CoCo pixel X (0..255), or -1 if untouched
  TOUCH(4) -> Active CoCo pixel Y (0..191), or -1 if untouched
  TOUCH(5) -> Status (0=idle, 1=down, 2=latched tap; reading clears tap latch)
  TOUCH(6) -> ASCII character currently at touched cell, or -1 if untouched
  TOUCH(7) -> Raw MC6847 VDG screen byte at touched cell, or -1 if untouched

Hooks cleanly via Color BASIC / Extended Color BASIC COMVEC RAM table ($0134 / $013E)
without modifying a single byte of any copyrighted Tandy/Microsoft ROM.
"""

import pathlib

ORG = 0xFC00
ROM_CHKNUM = 0xB143  # Color BASIC: verify numeric FPA0 & return to expression evaluator
ROM_PAREXP = 0xB262  # Color BASIC: parse '(' + evaluate expression into FPA0 + parse ')'
ROM_INTCNV = 0xB3ED  # Color BASIC: FPA0 -> signed 16-bit integer in D
ROM_GIVABF = 0xB4F4  # Color BASIC: signed 16-bit integer in D -> FPA0 & RTS


class Asm6809:
    def __init__(self, org: int):
        self.org = org
        self.buf = bytearray()
        self.labels = {}
        self.fixups = []

    @property
    def pc(self) -> int:
        return self.org + len(self.buf)

    def label(self, name: str):
        self.labels[name] = self.pc

    def emit(self, *bs):
        for b in bs:
            self.buf.append(b & 0xFF)

    def bra8(self, opcode: int, label: str):
        self.emit(opcode)
        self.fixups.append((len(self.buf), label, "rel8"))
        self.emit(0x00)

    def word_ref(self, label: str):
        self.fixups.append((len(self.buf), label, "abs16"))
        self.emit(0x00, 0x00)

    def resolve(self):
        for off, label, mode in self.fixups:
            target = self.labels[label]
            if mode == "rel8":
                delta = target - (self.org + off + 1)
                assert -128 <= delta <= 127, f"rel8 overflow for {label}: {delta}"
                self.buf[off] = delta & 0xFF
            elif mode == "abs16":
                self.buf[off] = (target >> 8) & 0xFF
                self.buf[off + 1] = target & 0xFF


def build_ext():
    a = Asm6809(ORG)

    # Entry point at $FC00: works identically as COMVEC secondary function TOUCH(n) and USR(n)
    a.label("TOUCH_EVAL")
    a.emit(0xBD, (ROM_INTCNV >> 8) & 0xFF, ROM_INTCNV & 0xFF)  # JSR INTCNV (arg -> D)
    # Parameter n is in B (0..7)
    a.emit(0xC1, 0x05)                 # CMPB #5
    a.bra8(0x27, "CASE_STAT")          # BEQ CASE_STAT (status always works even if untouched)

    # For all other queries, check if col ($FF71) == $FF (never touched)
    a.emit(0xB6, 0xFF, 0x71)           # LDA $FF71 (TCH_COL)
    a.emit(0x81, 0xFF)                 # CMPA #$FF
    a.bra8(0x27, "RET_NEG1")           # BEQ RET_NEG1

    a.emit(0x5D)                       # TSTB
    a.bra8(0x27, "CASE_POS")           # BEQ CASE_POS (n==0)
    a.emit(0xC1, 0x01)                 # CMPB #1
    a.bra8(0x27, "CASE_COL")           # BEQ CASE_COL (n==1)
    a.emit(0xC1, 0x02)                 # CMPB #2
    a.bra8(0x27, "CASE_ROW")           # BEQ CASE_ROW (n==2)
    a.emit(0xC1, 0x03)                 # CMPB #3
    a.bra8(0x27, "CASE_PXX")           # BEQ CASE_PXX (n==3)
    a.emit(0xC1, 0x04)                 # CMPB #4
    a.bra8(0x27, "CASE_PXY")           # BEQ CASE_PXY (n==4)
    a.emit(0xC1, 0x06)                 # CMPB #6
    a.bra8(0x27, "CASE_ASCII")         # BEQ CASE_ASCII (n==6)
    a.emit(0xC1, 0x07)                 # CMPB #7
    a.bra8(0x27, "CASE_RAW")           # BEQ CASE_RAW (n==7)

    a.label("RET_NEG1")
    a.emit(0xCC, 0xFF, 0xFF)           # LDD #$FFFF (-1)
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)  # JMP GIVABF

    a.label("CASE_POS")                # n=0: 16-bit PRINT @ offset ($FF73:$FF74)
    a.emit(0xFC, 0xFF, 0x73)           # LDD $FF73
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_COL")                # n=1: col 0..31
    a.emit(0x4F)                       # CLRA
    a.emit(0xF6, 0xFF, 0x71)           # LDB $FF71
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_ROW")                # n=2: row 0..15
    a.emit(0x4F)                       # CLRA
    a.emit(0xF6, 0xFF, 0x72)           # LDB $FF72
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_PXX")                # n=3: pixel X 0..255
    a.emit(0x4F)                       # CLRA
    a.emit(0xF6, 0xFF, 0x75)           # LDB $FF75
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_PXY")                # n=4: pixel Y 0..191
    a.emit(0x4F)                       # CLRA
    a.emit(0xF6, 0xFF, 0x76)           # LDB $FF76
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_STAT")               # n=5: 2=latched tap (clears latch), 1=down, 0=idle
    a.emit(0xB6, 0xFF, 0x70)           # LDA $FF70 (TCH_STAT)
    a.emit(0x85, 0x02)                 # BITA #$02 (latched tap?)
    a.bra8(0x27, "STAT_CHECK_DOWN")    # BEQ STAT_CHECK_DOWN
    # Clear tap latch while preserving mode bit 1 (JOY_MIRROR)
    a.emit(0x86, 0x03)                 # LDA #$03 (CLR_LATCH | JOY_MIRROR)
    a.emit(0xB7, 0xFF, 0x77)           # STA $FF77
    a.emit(0xCC, 0x00, 0x02)           # LDD #2
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("STAT_CHECK_DOWN")
    a.emit(0x85, 0x01)                 # BITA #$01 (currently down?)
    a.bra8(0x27, "STAT_IDLE")          # BEQ STAT_IDLE
    a.emit(0xCC, 0x00, 0x01)           # LDD #1
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("STAT_IDLE")
    a.emit(0xCC, 0x00, 0x00)           # LDD #0
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_ASCII")              # n=6: ASCII char at active VDG cell ($FF77)
    a.emit(0x4F)                       # CLRA
    a.emit(0xF6, 0xFF, 0x77)           # LDB $FF77
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    a.label("CASE_RAW")                # n=7: Raw VDG byte at $0400 + PRINT @ offset
    a.emit(0xFC, 0xFF, 0x73)           # LDD $FF73
    a.emit(0xC3, 0x04, 0x00)           # ADDD #$0400
    a.emit(0x1F, 0x01)                 # TFR D,X
    a.emit(0x4F)                       # CLRA
    a.emit(0xE6, 0x84)                 # LDB ,X
    a.emit(0x7E, (ROM_GIVABF >> 8) & 0xFF, ROM_GIVABF & 0xFF)

    # COMVEC secondary function dispatcher (entered via JMP [$0146] before '(' is parsed)
    a.label("TOUCH_DISPATCH")
    a.emit(0xBD, (ROM_PAREXP >> 8) & 0xFF, ROM_PAREXP & 0xFF)  # JSR PAREXP ('(' expr ')')
    a.emit(0xBD, (ORG >> 8) & 0xFF, ORG & 0xFF)                # JSR TOUCH_EVAL ($FC00)
    a.emit(0x7E, (ROM_CHKNUM >> 8) & 0xFF, ROM_CHKNUM & 0xFF)  # JMP CHKNUM ($B143)

    # Secondary keyword dictionary for COMVEC registration
    a.label("CMD_WORDS")
    a.emit(0x80)

    # Secondary function keywords (avoiding "TO" prefix collision with Color BASIC's FOR..TO):
    #   TAP(0..7) — concise 3-letter function name
    #   TCH(0..7) — alias
    # High bit set on final character of each keyword.
    a.label("FUNC_WORDS")
    a.emit(ord('T'), ord('A'), ord('P') | 0x80)
    a.emit(ord('T'), ord('C'), ord('H') | 0x80)

    a.resolve()
    assert len(a.buf) <= 512
    return bytes(a.buf), a.labels


def main():
    code, labels = build_ext()
    out_path = pathlib.Path(__file__).resolve().parent.parent / "src" / "core" / "touch_basic_ext.h"
    lines = [
        "/* Auto-generated by tools/gen_touch_basic_ext.py — DO NOT EDIT BY HAND */",
        "/* Original open-source 6809 extension ROM at $FC00-$FDFF for TOUCH(0..7). */",
        "#ifndef COCO2GO_TOUCH_BASIC_EXT_H",
        "#define COCO2GO_TOUCH_BASIC_EXT_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define TOUCH_EXT_BASE          0x{ORG:04X}u",
        f"#define TOUCH_EXT_END           0x{ORG + 0x1FF:04X}u",
        f"#define TOUCH_EXT_LEN           {len(code)}u",
        f"#define TOUCH_EXT_EVAL_ADDR     0x{labels['TOUCH_EVAL']:04X}u",
        f"#define TOUCH_EXT_DISPATCH_ADDR 0x{labels['TOUCH_DISPATCH']:04X}u",
        f"#define TOUCH_EXT_CMD_WORDS     0x{labels['CMD_WORDS']:04X}u",
        f"#define TOUCH_EXT_FUNC_WORDS    0x{labels['FUNC_WORDS']:04X}u",
        "",
        f"static const uint8_t touch_basic_ext_rom[{len(code)}] = {{",
    ]
    for i in range(0, len(code), 12):
        chunk = ", ".join(f"0x{b:02X}" for b in code[i:min(i + 12, len(code))])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* COCO2GO_TOUCH_BASIC_EXT_H */")
    lines.append("")
    out_path.write_text("\n".join(lines))
    print(f"Generated {out_path} ({len(code)} bytes @ $FC00)")


if __name__ == "__main__":
    main()
