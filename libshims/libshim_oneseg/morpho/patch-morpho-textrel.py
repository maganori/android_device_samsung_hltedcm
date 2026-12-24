#!/usr/bin/env python3
"""Remove the single text relocation from stock libmorpho_frame_interp2.so.

The only R_ARM_RELATIVE entry inside the RX segment is at 0x28bc, the
literal pool word of the __cxa_finalize(__dso_handle) tail stub at
0x28b0:

    28b0: add r0, pc, #4        ; &literal
    28b4: ldr r0, [r0]          ; __dso_handle (0x31180, relocated)
    28b8: b   __cxa_finalize@plt
    28bc: .word 0x31180

Android 11 refuses TEXTREL for platform-API processes, and merely
clearing DT_TEXTREL makes the linker write to the RX page
(SEGV_ACCERR, verified on device 2026-12-24). Rewrite the stub to be
PC-relative instead:

    28b0: ldr r0, [pc, #4]      ; offset literal
    28b4: add r0, pc, r0        ; pc(0x28bc) + 0x2e8c4 = 0x31180
    28b8: b   __cxa_finalize@plt
    28bc: .word 0x2e8c4

and neutralise the relocation entry (type R_ARM_NONE), clear
DT_TEXTREL and the DF_TEXTREL flag bit. Idempotent.
"""
import struct
import sys

path = sys.argv[1]
data = bytearray(open(path, "rb").read())

def u32(off):
    return struct.unpack_from("<I", data, off)[0]

def put32(off, val):
    struct.pack_into("<I", data, off, val)

# Already patched?
if u32(0x28b0) == 0xE59F0004 and u32(0x28bc) == 0x2E8C4:
    print("already patched")
    sys.exit(0)

assert u32(0x28b0) == 0xE28F0004, hex(u32(0x28b0))  # add r0, pc, #4
assert u32(0x28b4) == 0xE5900000, hex(u32(0x28b4))  # ldr r0, [r0]
assert u32(0x28bc) == 0x00031180, hex(u32(0x28bc))  # __dso_handle

put32(0x28b0, 0xE59F0004)  # ldr r0, [pc, #4]
put32(0x28b4, 0xE08F0000)  # add r0, pc, r0
put32(0x28bc, 0x31180 - 0x28BC)  # PC-relative offset

# Neutralise the .rel.dyn entry for 0x28bc (first entry, file off
# 0x2764): type RELATIVE(23) -> NONE(0). Swap it with the last entry
# so the remaining RELATIVE entries stay contiguous at the front
# (RELCOUNT optimisation assumes that layout).
assert u32(0x2764) == 0x28BC, hex(u32(0x2764))
assert u32(0x2768) == 23, hex(u32(0x2768))
last = 0x2764 + 35 * 8
assert u32(last + 4) == 23, hex(u32(last + 4))
first_entry = (u32(0x2764), 0)
last_entry = (u32(last), u32(last + 4))
put32(0x2764, last_entry[0]); put32(0x2768, last_entry[1])
put32(last, first_entry[0]); put32(last + 4, first_entry[1])

# Dynamic section at 0x31014, 25 entries of 8 bytes.
for i in range(25):
    off = 0x31014 + i * 8
    tag, val = u32(off), u32(off + 4)
    if tag == 0x16:  # DT_TEXTREL -> DT_FLAGS_1 = 0 (ignored)
        put32(off, 0x6FFFFFFB)
        put32(off + 4, 0)
    elif tag == 0x1E:  # DT_FLAGS: clear DF_TEXTREL (0x4)
        put32(off + 4, val & ~0x4)
    elif tag == 0x6FFFFFFA:  # RELCOUNT: one fewer RELATIVE
        put32(off + 4, val - 1)

open(path, "wb").write(data)
print("patched", path)
