// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger_local.h
//      Purpose :   6809 debugger internals.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "cpu_debugger.h"

typedef struct _DebuggerState {
    const DBGMACHINE *machine;
    bool running;                                                                   // Running, not stopped
    bool showing;                                                                   // The debugger screen is shown
    int cpu;                                                                        // The CPU looked at, 0 or 1
    uint16_t codeAddress;                                                           // Top of the disassembly
    uint32_t dataAddress;                                                           // Start of the memory dump,
    bool physical;                                                                  // which may be a physical address.
    uint8_t *breakpoint;                                                            // The breakpoint (F9), NULL none : the byte
    uint16_t breakpointAddress;                                                     // itself, and where it was seen.
    uint8_t *stepBreakpoint;                                                        // Where step over stops, NULL none
} DEBUGGERSTATE;

extern DEBUGGERSTATE dbg;

//
//      The screen : a grid of characters, drawn by screen.c, shown by platform.c.
//
#define GRID_WIDTH      (74)                                                        // 72, and a blank column each side.
#define GRID_HEIGHT     (36)                                                        // 34, and a blank row above and below.
#define CELL_WIDTH      (6)                                                         // Character cell, in font pixels (5 x 7 font)
#define CELL_HEIGHT     (8)

#define DBG_BACKGROUND  (0)                                                         // Colours (indices into dbgColours[])
#define DBG_ADDRESS     (1)
#define DBG_DATA        (2)
#define DBG_HIGHLIGHT   (3)
#define DBG_BREAKPOINT  (4)
#define DBG_COLOURS     (5)

typedef struct _DebuggerCell {
    uint8_t character;                                                              // $20-$7F
    uint8_t colours;                                                                // Foreground << 4 | background
} DBGCELL;

extern DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];
extern const uint16_t dbgColours[DBG_COLOURS];                                      // 0xRGB, 4 bits each.
extern uint8_t debuggerFont[];                                                      // 5 x 7, $20-$7F

void DBGDrawScreen(void);                                                           // Fill the grid.
uint8_t DBGPeek(uint16_t address);                                                  // A byte the CPU looked at sees : no I/O.
//
//      The platform (platform.c).
//
void DBGPlatformStart(void);                                                        // First call of DBGExecute()
void DBGPlatformSound(bool on);                                                     // Sound on or off (stopped)
void DBGPlatformShow(void);                                                         // Show the grid, or take it off.
