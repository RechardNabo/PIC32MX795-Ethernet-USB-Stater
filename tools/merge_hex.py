"""
merge_hex.py - merge the bootloader and application Intel HEX files into one
ICSP provisioning image.

Usage (from the repo root):
    py tools/merge_hex.py

The bootloader must be ICSP-provisioned together with the first application
(the bootloader has no network stack; OTA updates arrive through the running
application's HTTP server). This merges:
  PIC32_Eth_Bootloader/bootloaderr/PIC32MX_Bootloader.X/dist/.../production.hex
  PIC32_ETH_Kit.X/dist/.../production.hex
into a single hex at PIC32_ETH_Kit.X/dist/default/production/provision_merged.hex.

Overlapping addresses are allowed only when both files carry identical data
(the config words). Extended-linear-address records are handled.
"""

from pathlib import Path

REPO   = Path(__file__).resolve().parent.parent
BL_HEX = REPO / "PIC32_Eth_Bootloader/bootloaderr/PIC32MX_Bootloader.X/dist/default/production/PIC32MX_Bootloader.X.production.hex"
APP_HEX= REPO / "PIC32_ETH_Kit.X/dist/default/production/PIC32_ETH_Kit.X.production.hex"
OUT    = REPO / "PIC32_ETH_Kit.X/dist/default/production/provision_merged.hex"


def parse_hex(path: Path) -> dict:
    mem = {}
    ext = 0
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line.startswith(":"):
            continue
        count = int(line[1:3], 16)
        addr  = int(line[3:7], 16)
        rtype = int(line[7:9], 16)
        data  = bytes.fromhex(line[9:9 + count * 2])
        if rtype == 0x00:                      # data
            base = (ext << 16) | addr
            for i, b in enumerate(data):
                a = base + i
                if a in mem and mem[a] != b:
                    raise SystemExit(f"CONFLICT at 0x{a:08X}: {mem[a]:02X} vs {b:02X}")
                mem[a] = b
        elif rtype == 0x04:                    # extended linear address
            ext = int.from_bytes(data, "big")
        elif rtype == 0x01:                    # EOF
            break
        # 0x05 (start linear address) ignored
    return mem


def write_hex(mem: dict, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    addrs = sorted(mem)
    lines = []
    cur_ext = None
    i = 0
    while i < len(addrs):
        a = addrs[i]
        ext = a >> 16
        if ext != cur_ext:
            cur_ext = ext
            lines.append(record(0x0000, 0x04, bytes([(ext >> 8) & 0xFF, ext & 0xFF])))
        chunk = bytearray()
        while i < len(addrs) and len(chunk) < 16:
            if addrs[i] != a + len(chunk):
                break
            chunk.append(mem[addrs[i]])
            i += 1
        lines.append(record(a & 0xFFFF, 0x00, chunk))
    lines.append(":00000001FF")
    path.write_text("\n".join(lines) + "\n")


def record(addr: int, rtype: int, data: bytes) -> str:
    body = bytes([len(data), (addr >> 8) & 0xFF, addr & 0xFF, rtype]) + data
    crc = (-sum(body)) & 0xFF
    return ":" + body.hex().upper() + f"{crc:02X}"


def main() -> int:
    bl = parse_hex(BL_HEX)
    app = parse_hex(APP_HEX)
    merged = dict(bl)
    for a, b in app.items():
        if a in merged and merged[a] != b:
            if a >= 0x1FC00000:
                # Boot flash belongs to the bootloader; the app's stray
                # debug-support stubs (._debug_exception etc.) are
                # debugger-provisioned and must not override it.
                print(f"note: boot-flash 0x{a:08X}: keeping bootloader byte "
                      f"(app had {b:02X})")
                continue
            raise SystemExit(f"CONFLICT at 0x{a:08X}: bl={merged[a]:02X} app={b:02X}")
        merged[a] = b
    write_hex(merged, OUT)
    print(f"merged {len(bl)} + {len(app)} -> {len(merged)} bytes at {OUT}")
    return 0


if __name__ == "__main__":
    sys_exit = main()
    raise SystemExit(sys_exit)
