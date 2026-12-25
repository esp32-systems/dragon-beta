# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      cputables.py
#       Purpose :   Generates src/cpu_tables.c, the 6809 addressing mode and cycle tables.
#       Date :      16th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       Run from this directory : python3 cputables.py > ../src/cpu_tables.c
#
#       A cost is the cycles, and how many of them are dead : AVMA is low, and the address bus
#       has $FFFF, so another CPU can have the bus. A read whose result is not used (such as
#       the byte after a one byte instruction) is not dead. Which are which is as in the
#       cycle accurate FPGA 6809, github.com/cavnex/mc6809.
#
# *******************************************************************************************
# *******************************************************************************************

INH, IMM8, IMM16, DIR, IDX, EXT, ILL = range(7)

modes = [[ILL] * 256 for _ in range(3)]                         # Pages : 0, $10, $11
costs = [[(2, 0)] * 256 for _ in range(3)]                      # [page][opcode] : undefined ones take 2.

def op(page, opcodes, mode, cycles, dead):
    """Set the mode, cycles and dead cycles of opcodes."""
    for o in opcodes if isinstance(opcodes, (list, range)) else [opcodes]:
        modes[page][o] = mode
        costs[page][o] = (cycles, dead)

RMW = [0x0, 0x3, 0x4, 0x6, 0x7, 0x8, 0x9, 0xA, 0xC, 0xF]        # NEG COM LSR ROR ASR ASL ROL DEC INC CLR
#
#       Page 0
#
for base, mode, cycles, dead in ((0x00, DIR, 6, 1), (0x60, IDX, 6, 0), (0x70, EXT, 7, 1)):
    op(0, [base + n for n in RMW], mode, cycles, dead + 1)
    op(0, base + 0x0D, mode, cycles, dead + 2)                  # TST
    op(0, base + 0x0E, mode, cycles - 3, dead)                  # JMP
op(0, 0x12, INH, 2, 0)                                          # NOP
op(0, 0x13, INH, 2, 0)                                          # SYNC (+2 when it ends)
op(0, 0x16, IMM16, 5, 2)                                        # LBRA
op(0, 0x17, IMM16, 9, 3)                                        # LBSR
op(0, [0x19, 0x1D], INH, 2, 0)                                  # DAA SEX
op(0, [0x1A, 0x1C], IMM8, 3, 0)                                 # ORCC ANDCC
op(0, 0x1E, IMM8, 8, 6)                                         # EXG
op(0, 0x1F, IMM8, 6, 4)                                         # TFR
op(0, range(0x20, 0x30), IMM8, 3, 1)                            # Bcc
op(0, range(0x30, 0x34), IDX, 4, 1)                             # LEAX LEAY LEAS LEAU
op(0, range(0x34, 0x38), IMM8, 5, 2)                            # PSHS PULS PSHU PULU (+1 a byte)
op(0, 0x39, INH, 5, 1)                                          # RTS
op(0, 0x3A, INH, 3, 1)                                          # ABX
op(0, 0x3B, INH, 6, 0)                                          # RTI (+9 if E is set)
op(0, 0x3C, IMM8, 16, 1)                                        # CWAI (+4 when it ends)
op(0, 0x3D, INH, 11, 9)                                         # MUL
op(0, 0x3F, INH, 19, 3)                                         # SWI
for base in (0x40, 0x50):                                       # The same, and TST, on A and B
    op(0, [base + n for n in RMW + [0xD]], INH, 2, 0)

for base in (0x80, 0xC0):                                       # SUB CMP SBC AND BIT LD ST EOR ADC OR ADD, A and B
    for offset, mode, cycles, dead in ((0x00, IMM8, 2, 0), (0x10, DIR, 4, 1), (0x20, IDX, 4, 0), (0x30, EXT, 5, 1)):
        ops = [0, 1, 2, 4, 5, 6, 8, 9, 10, 11] + ([7] if mode != IMM8 else [])
        op(0, [base + offset + n for n in ops], mode, cycles, dead)
for offset, mode, cycles, dead in ((0x00, IMM16, 2, 0), (0x10, DIR, 4, 1), (0x20, IDX, 4, 0), (0x30, EXT, 5, 1)):
    op(0, [0x83 + offset, 0x8C + offset, 0xC3 + offset], mode, cycles + 2, dead + 1)     # SUBD CMPX ADDD
    op(0, [0x8E + offset, 0xCC + offset, 0xCE + offset], mode, cycles + 1, dead)         # LDX LDD LDU
    op(1, [0x83 + offset, 0x8C + offset], mode, cycles + 3, dead + 1)                    # CMPD CMPY
    op(2, [0x83 + offset, 0x8C + offset], mode, cycles + 3, dead + 1)                    # CMPU CMPS
    op(1, [0x8E + offset, 0xCE + offset], mode, cycles + 2, dead)                        # LDY LDS
    if mode != IMM16:
        op(0, [0x8F + offset, 0xCD + offset, 0xCF + offset], mode, cycles + 1, dead)     # STX STD STU
        op(0, 0x8D + offset, mode, cycles + 3, dead + 1)                                 # JSR
        op(1, [0x8F + offset, 0xCF + offset], mode, cycles + 2, dead)                    # STY STS
op(0, 0x8D, IMM8, 7, 2)                                         # BSR
#
#       Pages $10 and $11, the rest
#
op(1, range(0x21, 0x30), IMM16, 5, 1)                           # LBcc (+1, dead, if taken)
op(1, 0x3F, INH, 20, 3)                                         # SWI2
op(2, 0x3F, INH, 20, 3)                                         # SWI3
#
#       More for an indexed post byte
#
extra = {                                                       # Low 4 bits : (cycles, dead)
    0x0: (2, 2), 0x1: (3, 3), 0x2: (2, 2), 0x3: (3, 3),         # ,R+  ,R++  ,-R  ,--R
    0x4: (0, 0), 0x5: (1, 1), 0x6: (1, 1), 0x8: (1, 1),         # ,R  B,R  A,R  n8,R
    0x9: (4, 2), 0xB: (4, 2), 0xC: (1, 1), 0xD: (5, 3),         # n16,R  D,R  n8,PC  n16,PC
    0xF: (2, 0)                                                 # [n] (5 with the 3 below)
}
indexCosts = []
for pb in range(256):
    if pb < 0x80:
        c = (1, 1)                                              # 5 bit offset
    else:
        c = extra.get(pb & 0x0F, (0, 0))
        if pb & 0x10:                                           # Indirect : 2 reads, and a dead one.
            c = (c[0] + 3, c[1] + 1)
    indexCosts.append(c)

def table(values, form):
    lines = []
    for i in range(0, 256, 16):
        lines.append("        " + ",".join(form(v) for v in values[i:i + 16]))
    return ",\n".join(lines)

def cost(c):
    return "0x%04X" % (c[0] | (c[1] << 8))

print("""// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_tables.c
//      Purpose :   6809 addressing mode and cycle tables.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Generated by scripts/cputables.py : do not edit, change the script and run it again.
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"

//
//      These are not const so that they are in RAM on the board, not in flash. A cost is the
//      cycles, and in the high byte how many of them do not use the bus.
//
""")
pages = ["Page 0", "Page $10", "Page $11"]
print("uint8_t cpuModes[3][256] = {")
print(",\n".join("    {   // %s\n%s\n    }" % (pages[p], table(modes[p], lambda v: "%d" % v)) for p in range(3)))
print("};\n")
print("uint16_t cpuCosts[3][256] = {")
print(",\n".join("    {   // %s\n%s\n    }" % (pages[p], table(costs[p], cost)) for p in range(3)))
print("};\n")
print("uint16_t cpuIndexCosts[256] = {")
print(table(indexCosts, cost))
print("};")
