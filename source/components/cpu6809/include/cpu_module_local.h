// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_module_local.h
//      Purpose :   6809 emulation, internal : the tables made by scripts/cputables.py.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#define CPU_AM_INH      (0)                                                         // Nothing more
#define CPU_AM_IMM8     (1)                                                         // Operand at the PC, 1 byte
#define CPU_AM_IMM16    (2)                                                         // 2 bytes
#define CPU_AM_DIR      (3)                                                         // Direct page
#define CPU_AM_IDX      (4)                                                         // Indexed
#define CPU_AM_EXT      (5)                                                         // Extended
#define CPU_AM_ILL      (6)                                                         // Undefined

extern uint8_t cpuModes[3][256];                                                    // [page][opcode]
extern uint16_t cpuCosts[3][256];                                                   // [page][opcode]  Cycles, and in the high
extern uint16_t cpuIndexCosts[256];                                                 // [postbyte]      byte how many are dead.
