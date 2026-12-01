#!/usr/bin/env python3
"""
CoCo2Go — Pack local CoCo ROMs, .CAS tapes, .DSK/.JVC disks, and .CCC carts
into a CRC32-verified Internal 16 MB Flash Media Volume ("C2GF") at 0x10100000.

By default, automatically scans workspace folders if present:
  ROMs/  (or roms/)  -> /coco/roms/
  tapes/             -> /coco/tapes/
  disks/             -> /coco/disks/
  carts/             -> /coco/carts/

Firmware lives at 0x10000000..0x100FFFFF (1 MB), and this media volume occupies
0x10100000..0x10FFFFFF (up to 15 MB), so firmware updates never erase media and
media updates never touch firmware.

Examples:
    python3 tools/pack_media.py --flash
    python3 tools/pack_media.py --tape "tapes/Stellar Empire (Chromasette).cas" --flash
"""

import argparse
import pathlib
import struct
import subprocess
import zlib

FLASH_FS_XIP_ADDR  = 0x10100000
FLASH_FS_MAX_BYTES = 15 * 1024 * 1024
FLASH_FS_MAGIC     = 0x46473243  # "C2GF"
FLASH_FS_VERSION   = 1
FLASH_FS_MAX_FILES = 256

HDR_STRUCT   = "<5I44s"   # 64 bytes
ENTRY_STRUCT = "<96s4I"   # 112 bytes

UF2_MAGIC_START0   = 0x0A324655
UF2_MAGIC_START1   = 0x9E5D5157
UF2_MAGIC_END      = 0x0AB16F30
UF2_FLAG_FAMILY    = 0x00002000
RP2350_FAMILY_DATA = 0xE48BFF58
RP2350_FAMILY_ABS  = 0xE48BFF57


def safe_flash_name(filename: str, used_lower: set[str], max_len: int = 58) -> str:
    """Keep stored basename <= 58 chars so it fits hal_dirent_t.name[64] and path[96]."""
    p = pathlib.Path(filename)
    stem, ext = p.stem, p.suffix
    cand = filename
    if len(cand) > max_len:
        # Preserve distinguishing suffixes like "(no loader)" when trimming long stems
        keep = max_len - len(ext)
        if keep < 8:
            keep = 8
        cand = stem[:keep].rstrip(" -_(") + ext
    # Ensure case-insensitive uniqueness inside the directory
    base_stem = pathlib.Path(cand).stem
    idx = 2
    while cand.lower() in used_lower:
        suffix = f"_{idx}"
        trim = max_len - len(ext) - len(suffix)
        cand = base_stem[:trim].rstrip(" -_(") + suffix + ext
        idx += 1
    used_lower.add(cand.lower())
    return cand


def collect_dir(directory: pathlib.Path, exts: set[str], dest_prefix: str, items: list):
    if not directory.is_dir():
        return
    used_lower: set[str] = set()
    for p in sorted(directory.iterdir()):
        if not p.is_file() or p.name.startswith("."):
            continue
        if p.suffix.lower() in exts:
            stored = safe_flash_name(p.name, used_lower)
            items.append((f"{dest_prefix}/{stored}", p))


def build_c2gf_image(items: list[tuple[str, pathlib.Path]], label: str) -> bytes:
    if len(items) > FLASH_FS_MAX_FILES:
        raise SystemExit(f"Error: too many files ({len(items)} > {FLASH_FS_MAX_FILES})")

    hdr_size = struct.calcsize(HDR_STRUCT)
    entry_size = struct.calcsize(ENTRY_STRUCT)
    table_end = hdr_size + len(items) * entry_size

    entries_bytes = bytearray()
    payload_bytes = bytearray()
    cur_off = (table_end + 3) & ~3
    pad_after_table = cur_off - table_end

    for coco_path, src in items:
        data = src.read_bytes()
        path_b = coco_path.encode("ascii", errors="replace")
        if len(path_b) >= 96:
            raise SystemExit(f"Error: path too long (>=96 chars): {coco_path}")
        path_padded = path_b.ljust(96, b"\x00")
        entries_bytes += struct.pack(ENTRY_STRUCT, path_padded, cur_off, len(data), 0, 0)
        payload_bytes += data
        pad = (-len(data)) % 4
        payload_bytes += b"\x00" * pad
        cur_off += len(data) + pad

    total_size = cur_off
    if total_size > FLASH_FS_MAX_BYTES:
        raise SystemExit(f"Error: total volume {total_size} bytes exceeds 15 MB limit")

    label_b = label.encode("ascii", errors="ignore")[:43].ljust(44, b"\x00")
    body_for_crc = label_b + bytes(entries_bytes) + (b"\x00" * pad_after_table) + bytes(payload_bytes)
    crc = zlib.crc32(body_for_crc) & 0xFFFFFFFF

    hdr = struct.pack(HDR_STRUCT, FLASH_FS_MAGIC, FLASH_FS_VERSION, len(items), total_size, crc, label_b)
    img = hdr + bytes(entries_bytes) + (b"\x00" * pad_after_table) + bytes(payload_bytes)
    assert len(img) == total_size
    return img


def bin_to_rp2350_uf2(image: bytes, base_addr: int) -> bytes:
    pad = (-len(image)) % 256
    padded = image + b"\xFF" * pad
    nblocks = len(padded) // 256
    out = bytearray()

    # RP2350-E10 absolute dummy block (matches picotool --abs-block)
    abs_hdr = struct.pack(
        "<8I",
        UF2_MAGIC_START0, UF2_MAGIC_START1,
        0x0000A000,         # NO_FLASH | FAMILY_ID_PRESENT
        0x10FFFF00,
        256, 0, 2,
        RP2350_FAMILY_ABS,
    )
    out += abs_hdr + (b"\x00" * 476) + struct.pack("<I", UF2_MAGIC_END)

    for i in range(nblocks):
        chunk = padded[i * 256:(i + 1) * 256]
        hdr = struct.pack(
            "<8I",
            UF2_MAGIC_START0, UF2_MAGIC_START1,
            UF2_FLAG_FAMILY,
            base_addr + i * 256,
            256, i, nblocks,
            RP2350_FAMILY_DATA,
        )
        out += hdr + chunk + (b"\x00" * (476 - 256)) + struct.pack("<I", UF2_MAGIC_END)
    return bytes(out)


def main():
    root = pathlib.Path(__file__).resolve().parent.parent
    p = argparse.ArgumentParser(description="Pack CoCo ROMs, tapes, disks & carts for RP2350 internal 16MB Flash")
    p.add_argument("--roms-dir", default=None, help="Directory with .rom files (default: auto ROMs/ or roms/)")
    p.add_argument("--tapes-dir", default=None, help="Directory with .cas files (default: auto tapes/)")
    p.add_argument("--disks-dir", default=None, help="Directory with .dsk/.jvc files (default: auto disks/)")
    p.add_argument("--carts-dir", default=None, help="Directory with .ccc/.rom cart files (default: auto carts/)")
    p.add_argument("--rom", action="append", default=[], help="Explicit ROM file to include in /coco/roms/")
    p.add_argument("--tape", action="append", default=[], help="Explicit .cas file to include in /coco/tapes/")
    p.add_argument("--disk", action="append", default=[], help="Explicit .dsk/.jvc file to include in /coco/disks/")
    p.add_argument("--cart", action="append", default=[], help="Explicit .ccc/.rom file to include in /coco/carts/")
    p.add_argument("--no-auto", action="store_true", help="Disable auto-scanning workspace ROMs/tapes/disks/carts dirs")
    p.add_argument("--label", default="CoCo2Go Flash Media", help="Volume label stored in header")
    p.add_argument("-o", "--out", default=str(root / "build-pico" / "coco_media.bin"), help="Output .bin or .uf2 path")
    p.add_argument("--flash", action="store_true", help="Flash to connected RP2350 via picotool load -f -v")
    args = p.parse_args()

    items: list[tuple[str, pathlib.Path]] = []
    seen_paths: set[str] = set()

    def add_item(coco_path: str, src: pathlib.Path):
        key = coco_path.lower()
        if key not in seen_paths:
            seen_paths.add(key)
            items.append((coco_path, src))

    def scan_dir(dpath: pathlib.Path, exts: set[str], prefix: str):
        tmp = []
        collect_dir(dpath, exts, prefix, tmp)
        for cp, sp in tmp:
            add_item(cp, sp)

    if not args.no_auto:
        roms_dir = pathlib.Path(args.roms_dir) if args.roms_dir else (root / "ROMs" if (root / "ROMs").is_dir() else root / "roms")
        tapes_dir = pathlib.Path(args.tapes_dir) if args.tapes_dir else (root / "tapes")
        disks_dir = pathlib.Path(args.disks_dir) if args.disks_dir else (root / "disks")
        carts_dir = pathlib.Path(args.carts_dir) if args.carts_dir else (root / "carts")
        scan_dir(roms_dir, {".rom"}, "/coco/roms")
        scan_dir(tapes_dir, {".cas"}, "/coco/tapes")
        scan_dir(disks_dir, {".dsk", ".jvc"}, "/coco/disks")
        scan_dir(carts_dir, {".ccc", ".rom"}, "/coco/carts")
    else:
        if args.roms_dir:  scan_dir(pathlib.Path(args.roms_dir), {".rom"}, "/coco/roms")
        if args.tapes_dir: scan_dir(pathlib.Path(args.tapes_dir), {".cas"}, "/coco/tapes")
        if args.disks_dir: scan_dir(pathlib.Path(args.disks_dir), {".dsk", ".jvc"}, "/coco/disks")
        if args.carts_dir: scan_dir(pathlib.Path(args.carts_dir), {".ccc", ".rom"}, "/coco/carts")

    for f in args.rom:  add_item(f"/coco/roms/{pathlib.Path(f).name}", pathlib.Path(f))
    for f in args.tape: add_item(f"/coco/tapes/{pathlib.Path(f).name}", pathlib.Path(f))
    for f in args.disk: add_item(f"/coco/disks/{pathlib.Path(f).name}", pathlib.Path(f))
    for f in args.cart: add_item(f"/coco/carts/{pathlib.Path(f).name}", pathlib.Path(f))

    if not items:
        raise SystemExit("Error: no ROM, tape, disk, or cart files found to pack.")

    img = build_c2gf_image(items, args.label)
    out_path = pathlib.Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    if out_path.suffix.lower() == ".bin":
        out_path.write_bytes(img)
    else:
        out_path.write_bytes(bin_to_rp2350_uf2(img, FLASH_FS_XIP_ADDR))

    print(f"Packed {len(items)} files into {out_path} ({len(img)} B volume / {FLASH_FS_MAX_BYTES // (1024*1024)} MB max):")
    for cp, sp in items:
        print(f"  {cp:48s}  {sp.stat().st_size:7d} B")
    free_kb = (FLASH_FS_MAX_BYTES - len(img)) // 1024
    print(f"Internal Flash remaining for media: {free_kb} KB ({free_kb / 1024:.2f} MB)")

    if args.flash:
        bin_path = out_path
        if out_path.suffix.lower() != ".bin":
            bin_path = out_path.with_suffix(".bin")
            bin_path.write_bytes(img)
        cmd = ["picotool", "load", "-f", "-v", str(bin_path), "-t", "bin", "-o", hex(FLASH_FS_XIP_ADDR)]
        print("Running:", " ".join(cmd))
        subprocess.run(cmd, check=True)


if __name__ == "__main__":
    main()
