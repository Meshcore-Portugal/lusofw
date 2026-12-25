#!/usr/bin/env python3
"""Make a GDFU radio-update package (ZIP for the GDFU app) from an ESP32 firmware.bin.

The image is compressed (GDZ1: 16-byte header + raw DEFLATE, see
src/helpers/gdfu/GdfuImageStream.h) unless --plain is given, then wrapped in a Nordic
DFU ZIP with adafruit-nrfutil. Device type 0x52 (82) is what the GDFU app accepts; the
ESP32 target checks that the (decompressed) image is an ESP32 image for its own chip.

  tools/gdfu_esp32_pkg.py .pio/build/Heltec_v3_repeater/firmware.bin out.zip
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
import zlib


def gdz1(plain: bytes) -> bytes:
    co = zlib.compressobj(9, zlib.DEFLATED, -15)   # raw DEFLATE, 32 KB window (tinfl)
    body = co.compress(plain) + co.flush()
    return b"GDZ1" + bytes([1, 0, 0, 0]) + struct.pack("<I", len(plain)) + bytes(4) + body


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("firmware", help="ESP32 app image (firmware.bin, starts with 0xE9)")
    ap.add_argument("zip", help="output package for the GDFU app")
    ap.add_argument("--plain", action="store_true", help="do not compress")
    ap.add_argument("--dev-type", default="0x0052", help="init packet device type (default 0x0052)")
    a = ap.parse_args()

    plain = open(a.firmware, "rb").read()
    if len(plain) < 24 or plain[0] != 0xE9:
        sys.exit("not an ESP32 app image (first byte must be 0xE9)")
    img = plain if a.plain else gdz1(plain)

    with tempfile.TemporaryDirectory() as td:
        path = os.path.join(td, "fw.bin")
        open(path, "wb").write(img)
        subprocess.run(["adafruit-nrfutil", "dfu", "genpkg", "--application", path,
                        "--dev-type", a.dev_type, "--sd-req", "0xFFFE", a.zip],
                       check=True, stdout=subprocess.DEVNULL)
    print(f"{a.zip}: {len(img)} bytes sent ({len(plain)} plain, {100 * len(img) // len(plain)}%)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
