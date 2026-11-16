"""
make_ota_bin.py - generate the OTA application binary for the PIC32 bootloader.

Usage (from the repo root):
    py tools/make_ota_bin.py

Steps:
  1. xc32-objdump -h the application ELF to find every section whose LMA
     falls inside the application region [0x9D002000, 0x9D03F000).
  2. xc32-objcopy -O binary the ELF (xc32-objcopy ignores --remove-section,
     so the raw output spans app region -> config words, ~583 MB).
  3. Truncate to the application-region content length. Gaps are zero-fill,
     which is fine: the bootloader programs only `size` bytes and the rest
     of the app region stays erased (0xFF).
  4. Print the size and CRC32 (must match the value the on-device uploader
     reports after staging).

Output: PIC32_ETH_Kit.X/dist/default/production/PIC32_ETH_Kit.X.ota.bin
"""

import re
import subprocess
import sys
from pathlib import Path

REPO      = Path(__file__).resolve().parent.parent
PROJ      = REPO / "PIC32_ETH_Kit.X"
ELF       = PROJ / "dist/default/production/PIC32_ETH_Kit.X.production.elf"
RAW_BIN   = PROJ / "dist/default/production/PIC32_ETH_Kit.X.production.elf.rawbin"
OTA_BIN   = PROJ / "dist/default/production/PIC32_ETH_Kit.X.ota.bin"
OBJDUMP   = Path(r"C:/Program Files/Microchip/xc32/v5.10/bin/xc32-objdump.exe")
OBJCOPY   = Path(r"C:/Program Files/Microchip/xc32/v5.10/bin/xc32-objcopy.exe")

APP_BASE  = 0x9D002000
APP_END   = 0x9D03F000   # exclusive


def crc32(data: bytes) -> int:
    c = 0xFFFFFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ (0xEDB88320 if (c & 1) else 0)
    return c ^ 0xFFFFFFFF


def main() -> int:
    dump = subprocess.run([str(OBJDUMP), "-h", str(ELF)],
                          capture_output=True, text=True, check=True).stdout

    content_end = 0
    for line in dump.splitlines():
        m = re.match(r"\s*\d+\s+(\S+)\s+([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+([0-9a-fA-F]+)", line)
        if not m:
            continue
        size, lma = int(m.group(2), 16), int(m.group(4), 16)
        if size > 0 and APP_BASE <= lma < APP_END:
            content_end = max(content_end, lma + size - APP_BASE)

    if content_end == 0:
        print("ERROR: no sections found inside the app region", file=sys.stderr)
        return 1

    subprocess.run([str(OBJCOPY), "-O", "binary", str(ELF), str(RAW_BIN)], check=True)
    raw = RAW_BIN.read_bytes()
    RAW_BIN.unlink()

    if len(raw) < content_end:
        print(f"ERROR: raw bin {len(raw)} < content end {content_end}", file=sys.stderr)
        return 1

    image = bytearray(raw[:content_end])
    # The bootloader only accepts word-aligned sizes and copies size/4
    # words, so the image must be padded to a 4-byte boundary. 0xFF keeps
    # the tail in the erased state, matching what ICSP would leave there.
    while len(image) % 4 != 0:
        image.append(0xFF)
    OTA_BIN.write_bytes(image)
    digest = crc32(bytes(image))
    print(f"OTA bin : {OTA_BIN}")
    print(f"size    : {len(image)} bytes (0x{len(image):x})")
    print(f"crc32   : 0x{digest:08X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
