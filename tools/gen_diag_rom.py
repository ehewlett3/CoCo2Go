#!/usr/bin/env python3
"""
Generates src/core/diag_rom.h — a small, 100% original open-source MC6809
bring-up and diagnostic ROM (mapped at $E000-$FFFF) for CoCo2Go.

Tests end-to-end:
  1. MC6809 reset vector ($FFFE), stack, indexing, loops
  2. MC6821 PIA0 init & 60 Hz VSYNC IRQ ($FFF8) incrementing counter at $0200
  3. MC6847 VDG text display ($0400-$05FF): prints "COCO2GO 6809 READY"
  4. PIA0 8x7 keyboard matrix scan ($FF02/$FF00): echoes typed chars at $0440+
  5. Virtual Touch I/O ($FF70-$FF77): plots '*' at any tapped character cell
"""

import pathlib

ORG = 0xE000

class Asm6809:
    def __init__(self, org: int):
        self.org = org
        self.buf = bytearray()
        self.labels = {}
        self.fixups = []  # (offset, label, mode)

    @property
    def pc(self) -> int:
        return self.org + len(self.buf)

    def label(self, name: str):
        assert name not in self.labels, f"Duplicate label {name}"
        self.labels[name] = self.pc

    def emit(self, *bs):
        for b in bs:
            self.buf.append(b & 0xFF)

    def emit16(self, w: int):
        self.emit((w >> 8) & 0xFF, w & 0xFF)

    def bra8(self, opcode: int, label: str):
        self.emit(opcode)
        self.fixups.append((len(self.buf), label, "rel8"))
        self.emit(0x00)

    def lbra16(self, opcode1: int, opcode2: int, label: str):
        self.emit(opcode1, opcode2)
        self.fixups.append((len(self.buf), label, "rel16"))
        self.emit(0x00, 0x00)

    def abs16_ref(self, opcode: int, label: str):
        self.emit(opcode)
        self.fixups.append((len(self.buf), label, "abs16"))
        self.emit(0x00, 0x00)

    def resolve(self):
        for off, label, mode in self.fixups:
            assert label in self.labels, f"Unknown label {label}"
            target = self.labels[label]
            if mode == "rel8":
                next_pc = self.org + off + 1
                delta = target - next_pc
                assert -128 <= delta <= 127, f"rel8 out of range for {label}: {delta}"
                self.buf[off] = delta & 0xFF
            elif mode == "rel16":
                next_pc = self.org + off + 2
                delta = target - next_pc
                self.buf[off] = (delta >> 8) & 0xFF
                self.buf[off + 1] = delta & 0xFF
            elif mode == "abs16":
                self.buf[off] = (target >> 8) & 0xFF
                self.buf[off + 1] = target & 0xFF


def ascii_to_vdg(ch: str) -> int:
    c = ord(ch)
    if 0x40 <= c <= 0x5F:
        return c          # @, A-Z, [ \ ] ^ <- (normal green on black)
    if 0x20 <= c <= 0x3F:
        return c + 0x40   # space, ! " # ... 0-9 : ; < = > ? (normal green on black)
    return 0x60           # space


def build_rom() -> bytes:
    a = Asm6809(ORG)

    # Zero-page / RAM scratchpad:
    # $0200-$0201: VSYNC IRQ counter (uint16)
    # $0202-$0203: Echo cursor ptr ($0440..$05DF)
    # $0204:       Previous pressed key index ($FF = none)
    # $0205:       Temp column index (0..7)
    # $0206:       Temp strobe byte
    # $0207:       Temp row index (0..6)

    a.label("RESET")
    a.emit(0x1A, 0x50)              # ORCC #$50 (mask IRQ/FIRQ)
    a.emit(0x10, 0xCE, 0x03, 0xFF)  # LDS #$03FF

    # Init PIA0 ($FF00-$FF03)
    a.emit(0x4F)                    # CLRA
    a.emit(0xB7, 0xFF, 0x01)        # STA $FF01 (CRA=0 -> select DDRA)
    a.emit(0xB7, 0xFF, 0x00)        # STA $FF00 (DDRA=$00 -> all inputs)
    a.emit(0x86, 0x04)              # LDA #$04  (CRA=$04 -> select Data A)
    a.emit(0xB7, 0xFF, 0x01)        # STA $FF01

    a.emit(0x4F)                    # CLRA
    a.emit(0xB7, 0xFF, 0x03)        # STA $FF03 (CRB=0 -> select DDRB)
    a.emit(0x86, 0xFF)              # LDA #$FF  (DDRB=$FF -> all outputs)
    a.emit(0xB7, 0xFF, 0x02)        # STA $FF02
    a.emit(0x86, 0x05)              # LDA #$05  (CRB=$05 -> select Data B, enable CB1 VSYNC IRQ on falling edge)
    a.emit(0xB7, 0xFF, 0x03)        # STA $FF03
    a.emit(0xB6, 0xFF, 0x00)        # LDA $FF00 (clear flags)
    a.emit(0xB6, 0xFF, 0x02)        # LDA $FF02 (clear flags)

    # Clear VDG text screen $0400..$05FF with VDG space ($60)
    a.emit(0x8E, 0x04, 0x00)        # LDX #$0400
    a.emit(0x86, 0x60)              # LDA #$60
    a.label("CLR_LOOP")
    a.emit(0xA7, 0x80)              # STA ,X+
    a.emit(0x8C, 0x06, 0x00)        # CMPX #$0600
    a.bra8(0x26, "CLR_LOOP")        # BNE CLR_LOOP

    # Copy banner to $0400
    a.abs16_ref(0x8E, "STR_BANNER") # LDX #STR_BANNER
    a.emit(0x10, 0x8E, 0x04, 0x00)  # LDY #$0400
    a.label("CPY_BANNER")
    a.emit(0xA6, 0x80)              # LDA ,X+
    a.bra8(0x27, "CPY_BANNER_DONE") # BEQ CPY_BANNER_DONE
    a.emit(0xA7, 0xA0)              # STA ,Y+
    a.bra8(0x20, "CPY_BANNER")      # BRA CPY_BANNER
    a.label("CPY_BANNER_DONE")

    # Copy prompt to row 1 ($0420)
    a.abs16_ref(0x8E, "STR_PROMPT") # LDX #STR_PROMPT
    a.emit(0x10, 0x8E, 0x04, 0x20)  # LDY #$0420
    a.label("CPY_PROMPT")
    a.emit(0xA6, 0x80)              # LDA ,X+
    a.bra8(0x27, "CPY_PROMPT_DONE") # BEQ CPY_PROMPT_DONE
    a.emit(0xA7, 0xA0)              # STA ,Y+
    a.bra8(0x20, "CPY_PROMPT")      # BRA CPY_PROMPT
    a.label("CPY_PROMPT_DONE")

    # Init state vars
    a.emit(0xCC, 0x00, 0x00)        # LDD #$0000
    a.emit(0xFD, 0x02, 0x00)        # STD $0200 (vsync_count = 0)
    a.emit(0xCC, 0x04, 0x40)        # LDD #$0440
    a.emit(0xFD, 0x02, 0x02)        # STD $0202 (echo_cursor = $0440)
    a.emit(0x86, 0xFF)              # LDA #$FF
    a.emit(0xB7, 0x02, 0x04)        # STA $0204 (last_key = none)

    # Enable IRQ
    a.emit(0x1C, 0xEF)              # ANDCC #$EF

    # ================= MAIN LOOP =================
    a.label("MAIN_LOOP")

    # 1. Show heartbeat hex nibble of $0201 (low byte of VSYNC counter) at $041F
    a.emit(0xB6, 0x02, 0x01)        # LDA $0201
    a.emit(0x84, 0x0F)              # ANDA #$0F
    a.emit(0x81, 0x0A)              # CMPA #$0A
    a.bra8(0x25, "HEX_DIGIT")       # BLO HEX_DIGIT
    a.emit(0x8B, 0x37)              # ADDA #$37  (10->'A'=$41)
    a.bra8(0x20, "HEX_STORE")
    a.label("HEX_DIGIT")
    a.emit(0x8B, 0x70)              # ADDA #$70  (0->VDG '0'=$70)
    a.label("HEX_STORE")
    a.emit(0xB7, 0x04, 0x1F)        # STA $041F

    # 2. Check Virtual Touch I/O ($FF70 bit 1 = latched tap)
    a.emit(0xB6, 0xFF, 0x70)        # LDA $FF70
    a.emit(0x85, 0x02)              # BITA #$02
    a.bra8(0x27, "CHECK_KBD")       # BEQ CHECK_KBD
    a.emit(0xFC, 0xFF, 0x73)        # LDD $FF73 (16-bit PRINT @ offset 0..511)
    a.emit(0xC3, 0x04, 0x00)        # ADDD #$0400
    a.emit(0x1F, 0x01)              # TFR D,X
    a.emit(0x86, ascii_to_vdg('*')) # LDA #'*' (VDG $6A)
    a.emit(0xA7, 0x84)              # STA ,X
    a.emit(0x86, 0x01)              # LDA #$01
    a.emit(0xB7, 0xFF, 0x77)        # STA $FF77 (clear touch latch)

    # 3. Scan PIA0 8x7 Keyboard Matrix (skip SHIFT at row 6 col 7 for primary key)
    a.label("CHECK_KBD")
    a.emit(0x7F, 0x02, 0x05)        # CLR $0205 (col = 0)
    a.emit(0x86, 0xFE)              # LDA #$FE  (strobe col 0 low)
    a.emit(0xB7, 0x02, 0x06)        # STA $0206

    a.label("COL_LOOP")
    a.emit(0xB6, 0x02, 0x06)        # LDA $0206
    a.emit(0xB7, 0xFF, 0x02)        # STA $FF02 (drive column strobe)
    a.emit(0xB6, 0xFF, 0x00)        # LDA $FF00 (read rows)
    a.emit(0x43)                    # COMA      (invert: 1 = pressed)
    a.emit(0x84, 0x7F)              # ANDA #$7F (mask bit 7 joystick comp)
    # If col == 7, ignore bit 6 (SHIFT) so SHIFT can chord with other keys
    a.emit(0xF6, 0x02, 0x05)        # LDB $0205
    a.emit(0xC1, 0x07)              # CMPB #$07
    a.bra8(0x26, "NO_MASK_SHF")     # BNE NO_MASK_SHF
    a.emit(0x84, 0x3F)              # ANDA #$3F (mask out row 6 SHIFT)
    a.label("NO_MASK_SHF")
    a.emit(0x4D)                    # TSTA
    a.bra8(0x26, "KEY_FOUND")       # BNE KEY_FOUND

    # Next column
    a.emit(0x7C, 0x02, 0x05)        # INC $0205 (col++)
    a.emit(0x1A, 0x01)              # ORCC #$01 (set carry = 1 to rotate 1 in)
    a.emit(0x79, 0x02, 0x06)        # ROL $0206 (strobe next col low)
    a.emit(0xB6, 0x02, 0x05)        # LDA $0205
    a.emit(0x81, 0x08)              # CMPA #$08
    a.bra8(0x25, "COL_LOOP")        # BLO COL_LOOP

    # No non-SHIFT key pressed -> clear debounce
    a.emit(0x86, 0xFF)              # LDA #$FF
    a.emit(0xB7, 0x02, 0x04)        # STA $0204
    a.lbra16(0x10, 0x20, "MAIN_LOOP")  # LBRA MAIN_LOOP

    a.label("KEY_FOUND")
    # Find lowest set bit in A -> row index in B (0..6)
    a.emit(0x5F)                    # CLRB
    a.label("ROW_BIT_LOOP")
    a.emit(0x44)                    # LSRA
    a.bra8(0x25, "ROW_BIT_DONE")    # BCS ROW_BIT_DONE
    a.emit(0x5C)                    # INCB
    a.bra8(0x20, "ROW_BIT_LOOP")
    a.label("ROW_BIT_DONE")
    # Key index = row * 8 + col (in B)
    a.emit(0x58)                    # ASLB
    a.emit(0x58)                    # ASLB
    a.emit(0x58)                    # ASLB
    a.emit(0xFB, 0x02, 0x05)        # ADDB $0205
    # Debounce: if B == last_key ($0204), skip echo
    a.emit(0xF1, 0x02, 0x04)        # CMPB $0204
    a.lbra16(0x10, 0x27, "MAIN_LOOP")  # LBEQ MAIN_LOOP
    a.emit(0xF7, 0x02, 0x04)        # STB $0204

    # Check if SHIFT (row 6, col 7) is currently held
    a.emit(0x86, 0x7F)              # LDA #$7F (col 7 low)
    a.emit(0xB7, 0xFF, 0x02)        # STA $FF02
    a.emit(0xB6, 0xFF, 0x00)        # LDA $FF00
    a.emit(0x85, 0x40)              # BITA #$40 (row 6 active-low)
    a.bra8(0x26, "UNSHIFTED_TBL")   # BNE UNSHIFTED_TBL (bit6=1 => not pressed)
    a.abs16_ref(0x8E, "KEY_TBL_SHF")# LDX #KEY_TBL_SHF
    a.bra8(0x20, "LOOKUP_CHAR")
    a.label("UNSHIFTED_TBL")
    a.abs16_ref(0x8E, "KEY_TBL")    # LDX #KEY_TBL
    a.label("LOOKUP_CHAR")
    a.emit(0xA6, 0x85)              # LDA B,X (VDG screen char)
    a.bra8(0x27, "KEY_DONE")        # BEQ KEY_DONE (non-printing)

    # Write char to echo cursor [$0202] and advance within $0440..$05FF
    a.emit(0xBE, 0x02, 0x02)        # LDX $0202
    a.emit(0xA7, 0x80)              # STA ,X+
    a.emit(0x8C, 0x06, 0x00)        # CMPX #$0600
    a.bra8(0x25, "SAVE_CUR")        # BLO SAVE_CUR
    a.emit(0x8E, 0x04, 0x40)        # LDX #$0440
    a.label("SAVE_CUR")
    a.emit(0xBF, 0x02, 0x02)        # STX $0202

    a.label("KEY_DONE")
    a.lbra16(0x10, 0x20, "MAIN_LOOP")

    # ================= VSYNC IRQ HANDLER =================
    a.label("IRQ_HANDLER")
    a.emit(0xB6, 0xFF, 0x02)        # LDA $FF02 (ack PIA0 CB1 VSYNC IRQ)
    a.emit(0xFC, 0x02, 0x00)        # LDD $0200
    a.emit(0xC3, 0x00, 0x01)        # ADDD #$0001
    a.emit(0xFD, 0x02, 0x00)        # STD $0200
    a.emit(0x3B)                    # RTI

    a.label("DUMMY_RTI")
    a.emit(0x3B)                    # RTI

    # ================= STRINGS & TABLES =================
    a.label("STR_BANNER")
    for ch in "COCO2GO 6809 READY":
        a.emit(ascii_to_vdg(ch))
    a.emit(0x00)

    a.label("STR_PROMPT")
    for ch in "TAP SCREEN OR TYPE:":
        a.emit(ascii_to_vdg(ch))
    a.emit(0x00)

    # 56-byte CoCo key matrix lookup tables (row 0..6 x col 0..7)
    unshifted = (
        "@ABCDEFG"
        "HIJKLMNO"
        "PQRSTUVW"
        "XYZ^v<> "
        "01234567"
        "89:;,-./"
        "\x00\x00\x00\x00\x00\x00\x00\x00"
    )
    shifted = (
        "@ABCDEFG"
        "HIJKLMNO"
        "PQRSTUVW"
        "XYZ^v<> "
        "0!\"#$%&'"
        "()*+<=>?"
        "\x00\x00\x00\x00\x00\x00\x00\x00"
    )
    assert len(unshifted) == 56 and len(shifted) == 56

    a.label("KEY_TBL")
    for ch in unshifted:
        a.emit(0x00 if ch == '\x00' else ascii_to_vdg(ch))

    a.label("KEY_TBL_SHF")
    for ch in shifted:
        a.emit(0x00 if ch == '\x00' else ascii_to_vdg(ch))

    a.resolve()

    # Build 8 KB ROM image ($E000-$FFFF) with vectors at $FFF0-$FFFF
    rom = bytearray([0xFF] * 0x2000)
    assert len(a.buf) <= 0x1FF0, f"Diag ROM too big: {len(a.buf)}"
    rom[0:len(a.buf)] = a.buf

    def set_vec(addr: int, label: str):
        val = a.labels[label]
        off = addr - ORG
        rom[off] = (val >> 8) & 0xFF
        rom[off + 1] = val & 0xFF

    set_vec(0xFFF2, "DUMMY_RTI")    # SWI3
    set_vec(0xFFF4, "DUMMY_RTI")    # SWI2
    set_vec(0xFFF6, "DUMMY_RTI")    # FIRQ
    set_vec(0xFFF8, "IRQ_HANDLER")  # IRQ
    set_vec(0xFFFA, "DUMMY_RTI")    # SWI
    set_vec(0xFFFC, "DUMMY_RTI")    # NMI
    set_vec(0xFFFE, "RESET")        # RESET

    return bytes(rom), len(a.buf), a.labels


def main():
    rom, code_len, labels = build_rom()
    out_path = pathlib.Path(__file__).resolve().parent.parent / "src" / "core" / "diag_rom.h"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        "/* Auto-generated by tools/gen_diag_rom.py — DO NOT EDIT BY HAND */",
        "/* Original open-source MC6809 bring-up & diagnostic ROM ($E000-$FFFF). */",
        "#ifndef COCO2GO_DIAG_ROM_H",
        "#define COCO2GO_DIAG_ROM_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define DIAG_ROM_BASE      0x{ORG:04X}u",
        f"#define DIAG_ROM_CODE_LEN  {code_len}u",
        f"#define DIAG_ROM_RESET_PC  0x{labels['RESET']:04X}u",
        f"#define DIAG_ROM_IRQ_PC    0x{labels['IRQ_HANDLER']:04X}u",
        "",
        "/* Compact code payload loaded at $E000 + 16-byte vector table at $FFF0 */",
        f"static const uint8_t diag_rom_code[{code_len}] = {{",
    ]
    for i in range(0, code_len, 12):
        chunk = ", ".join(f"0x{b:02X}" for b in rom[i:min(i+12, code_len)])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append("static const uint8_t diag_rom_vectors[16] = {")
    vec_chunk1 = ", ".join(f"0x{b:02X}" for b in rom[0x1FF0:0x1FF8])
    vec_chunk2 = ", ".join(f"0x{b:02X}" for b in rom[0x1FF8:0x2000])
    lines.append(f"    {vec_chunk1},")
    lines.append(f"    {vec_chunk2},")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* COCO2GO_DIAG_ROM_H */")
    lines.append("")
    out_path.write_text("\n".join(lines))
    print(f"Generated {out_path} ({code_len} bytes code + 16 bytes vectors)")


if __name__ == "__main__":
    main()
