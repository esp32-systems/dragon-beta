// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module.h
//      Purpose :   6809 CPU emulation. There can be any number of CPUs, each with its own
//                  CPU6809STATE. (From eloise6309's 6309, stripped back to a 6809.)
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <common_module.h>

typedef struct _CPU6809State {
    uint8_t a,b,dp,cc;                                                              // 8 bit registers : D is A:B
    uint16_t x,y,u,s,pc;                                                            // 16 bit registers
    uint8_t wait;                                                                   // CPU_WAIT_xxx : waiting after CWAI or SYNC
    bool nmiArmed;                                                                  // NMI is ignored until S is loaded after a reset.
    volatile uint8_t lines;                                                         // CPU_LINE_xxx
    void *memory;                                                                   // For the application's memory macros : its map, say.
    uint64_t totalCycles;                                                           // Cycles run since the reset,
    uint64_t deadCycles;                                                            // of which it left the bus alone for these,
    uint64_t idleCycles;                                                            // and (also in those) was halted or waiting.
    uint32_t undefinedCount;                                                        // Undefined opcodes met (they do nothing),
    uint16_t undefinedPC;                                                           // and where the last was.
    bool isInside;                                                                  // CPUExecute() is running it.
    bool oneMore;                                                                   // HALT is seen too late to stop the next instruction.
    int remaining;                                                                  // Of the cycles CPUExecute() was asked for, for CPU_READ and CPU_WRITE.
    bool breakEnabled;                                                              // Debugger : CPU_BREAK_OPCODE stops it,
    bool breakHit;                                                                  // and sets this, the PC on the opcode.
} CPU6809STATE;

#define CPU_LINE_IRQ        (0x01)                                                  // IRQ line asserted
#define CPU_LINE_FIRQ       (0x02)                                                  // FIRQ line asserted
#define CPU_LINE_NMI        (0x04)                                                  // NMI edge seen, not yet taken
#define CPU_LINE_HALT       (0x08)                                                  // Halted
#define CPU_LINE_BREAK      (0x10)                                                  // CPUExecute() is to return now.
#define CPU_LINES_INTERRUPT (CPU_LINE_IRQ | CPU_LINE_FIRQ | CPU_LINE_NMI)

#define CPU_BREAK_OPCODE    (0x1B)                                                  // (Undefined on a 6809.)

#define CPU_WAIT_NONE       (0)
#define CPU_WAIT_CWAI       (1)                                                     // State stacked, waiting for an interrupt.
#define CPU_WAIT_SYNC       (2)                                                     // Waiting for any interrupt line.

#define CPU_CC_E            (0x80)                                                  // Condition code bits.
#define CPU_CC_F            (0x40)
#define CPU_CC_H            (0x20)
#define CPU_CC_I            (0x10)
#define CPU_CC_N            (0x08)
#define CPU_CC_Z            (0x04)
#define CPU_CC_V            (0x02)
#define CPU_CC_C            (0x01)

void CPUSetIRQ(CPU6809STATE *cpu,bool asserted);                                    // Set the IRQ line (level)
void CPUSetFIRQ(CPU6809STATE *cpu,bool asserted);                                   // Set the FIRQ line (level)
void CPUNMI(CPU6809STATE *cpu);                                                     // Pulse NMI (edge)
void CPUSetHalt(CPU6809STATE *cpu,bool halted);                                     // Set the HALT line (level)
void CPUBreak(CPU6809STATE *cpu);                                                   // End the call of CPUExecute() early.
//
//      Defined by cpu_execute.h, in the C file of the application that includes it.
//
void CPUReset(CPU6809STATE *cpu);                                                   // Reset : the PC is loaded from $FFFE.
int CPUExecute(CPU6809STATE *cpu,int cycles);                                       // Run for at least that many cycles, returns cycles run.
