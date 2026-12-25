# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests for the 6809 emulation, run on the host. Needs gcc, Python 3 and
#                   lwasm (lwtools).
#       Date :      16th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
#       make        : the functional tests (func.asm, self checking), the cycles of every
#                     instruction and addressing mode against lwasm's, the interrupt and halt
#                     lines and two CPUs at once, and the disassembler against lwasm.
#
# *******************************************************************************************
# *******************************************************************************************

LIB = ../..
BUILD = build
CPU = $(LIB)/cpu6809
CC = gcc
CFLAGS = -O2 -Wall -Werror -DRUNTIME -I$(CPU)/include -I$(LIB)/common/include
SOURCES = $(CPU)/src/cpu_lines.c $(CPU)/src/cpu_tables.c $(CPU)/src/cpu_disassembler.c
ASM = lwasm --6809 -f ihex

all: $(BUILD)/harness $(BUILD)/disasm
	$(ASM) -o $(BUILD)/func.hex --list=$(BUILD)/func.lst func.asm
	python3 gencyc.py > $(BUILD)/cyc.asm
	$(ASM) -o $(BUILD)/cyc.hex --list=$(BUILD)/cyc.lst $(BUILD)/cyc.asm
	$(BUILD)/harness run $(BUILD)/func.hex
	$(BUILD)/harness cycles $(BUILD)/cyc.hex $(BUILD)/cyc.lst
	$(BUILD)/harness lines
	python3 disasm.py $(BUILD)/disasm $(BUILD)/func.hex $(BUILD)/func.lst
	python3 disasm.py $(BUILD)/disasm $(BUILD)/cyc.hex $(BUILD)/cyc.lst

$(BUILD)/%: %.c $(CPU)/include/*.h $(SOURCES)
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $< $(SOURCES) -o $@

lines: $(BUILD)/harness
	$(BUILD)/harness lines

clean:
	rm -rf $(BUILD)

.PHONY: all clean
