#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Fill the reserved QW application header after ELF conversion."""
from pathlib import Path
import struct, sys, zlib
f = Path(sys.argv[1])
b = bytearray(f.read_bytes())
assert b[28:32] == b'HLNK' and b[32:44] == bytes(12)
assert 236 <= len(b) <= 112*1024
struct.pack_into('<4sI', b, 32, b'QWH4', len(b))
struct.pack_into('<I', b, 40, zlib.crc32(b))
f.write_bytes(b)
