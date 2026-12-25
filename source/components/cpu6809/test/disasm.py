# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      disasm.py
#       Purpose :   Checks the disassembler against lwasm : for every instruction in an lwasm
#                   listing, the length and the mnemonic must match.
#                       python3 disasm.py <disasm tool> <file.hex> <file.lst>
#       Date :      16th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

import re, subprocess, sys

tool, hexFile, listFile = sys.argv[1:4]
directives = {"fcb", "fdb", "fcc", "fcn", "fcs", "fqb", "rmb", "zmb", "fill", "equ", "org", "setdp",
              "pragma", "end", "macro", "endm", "include", "includebin", "align"}
aliases = {"BHS": "BCC", "BLO": "BCS", "LBHS": "LBCC", "LBLO": "LBCS",
           "LSL": "ASL", "LSLA": "ASLA", "LSLB": "ASLB"}

lines = []
for line in open(listFile):
    m = re.match(r"([0-9A-F]{4}) ([0-9A-F]+)\s+\(.*?\):\d+", line)
    if not m:
        continue
    address, data = m.group(1), m.group(2)
    source = line.rstrip("\n")[m.end() + 9:]                  # After a space and the 8 character cycles column.
    source = source.split(";")[0]
    words = source.split()
    if not words:
        continue
    if not source[:1].isspace():                                # A label first.
        words = words[1:]
    if not words or words[0].lower() in directives:
        continue
    lines.append((address, len(data) // 2, words[0].upper(), source.strip()))

out = subprocess.run([tool, hexFile], input="\n".join(a for a, _, _, _ in lines), capture_output=True,
                     text=True, check=True).stdout.splitlines()
errors = 0
for (address, size, mnemonic, source), result in zip(lines, out):
    _, length, text = result.split(" ", 2)
    got = text.split()[0].upper()
    if int(length) != size or aliases.get(mnemonic, mnemonic) != got:
        errors += 1
        if errors <= 20:
            print(f"{address}: {source!r} ({size} bytes) -> {text!r} ({length} bytes)")
print(f"{listFile} : {len(lines)} instructions, {errors} wrong")
sys.exit(1 if errors or len(out) != len(lines) else 0)
