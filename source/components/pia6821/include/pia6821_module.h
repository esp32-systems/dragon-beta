// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      pia6821_module.h
//      Purpose :   6821 PIA emulation. There can be any number, each with its own PIA6821STATE.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <common_module.h>

#define PIA_A           (0)                                                         // The two sides.
#define PIA_B           (1)

typedef struct _PIA6821State PIA6821STATE;

typedef struct _PIA6821Side {
    uint8_t output;                                                                 // What was written to the port,
    uint8_t direction;                                                              // which pins are outputs (1),
    uint8_t control;                                                                // and the control register, with the flags.
    bool c1,c2;                                                                     // Levels of the control lines (c2 in or out).
} PIA6821SIDE;

struct _PIA6821State {
    PIA6821SIDE side[2];
    //
    //      What it is connected to. Any can be NULL.
    //
    uint8_t (*input)(PIA6821STATE *pia,int side);                                   // Levels on the pins (of inputs) ; if NULL, high.
    void (*output)(PIA6821STATE *pia,int side,uint8_t pins);                        // The pins may have changed : inputs read as high.
    void (*c2Output)(PIA6821STATE *pia,int side,bool level);                        // CA2 or CB2, as an output, has changed.
    void (*interrupt)(PIA6821STATE *pia);                                           // IRQA or IRQB may have changed.
};

void PIAReset(PIA6821STATE *pia);                                                   // Reset : all registers 0, all pins inputs.
uint8_t PIARead(PIA6821STATE *pia,int reg);                                         // Read a register, 0-3
void PIAWrite(PIA6821STATE *pia,int reg,uint8_t data);                              // Write one
bool PIAIRQ(const PIA6821STATE *pia,int side);                                      // Is IRQA or IRQB asserted ?
uint8_t PIAPins(const PIA6821STATE *pia,int side);                                  // The pins, inputs as high.
void PIASetC1(PIA6821STATE *pia,int side,bool level);                               // CA1 or CB1's level
void PIASetC2(PIA6821STATE *pia,int side,bool level);                               // CA2 or CB2's, when it is an input
