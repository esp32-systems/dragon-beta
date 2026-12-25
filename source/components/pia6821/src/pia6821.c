// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      pia6821.c
//      Purpose :   6821 PIA emulation.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      Registers : 0 port A (or its direction), 1 control A, 2 and 3 the same for B.
//
//      Control register : bit 0 C1 interrupts, 1 C1's edge (1 rising), 2 selects the port (1) or
//      its direction (0), 3-5 what C2 does, 6 C2's flag, 7 C1's flag. C2, by bits 5 4 3 :
//
//          0 e i   Input : e its edge (1 rising), i its interrupts
//          1 0 0   Output : low when A is read or B is written, high again at C1's edge
//          1 0 1   The same, but high again after a cycle
//          1 1 l   Output, at level l
//
#include <stddef.h>
#include "pia6821_module.h"

#define CR_C1ENABLE     (0x01)
#define CR_C1RISING     (0x02)
#define CR_PORT         (0x04)
#define CR_C2BIT3       (0x08)
#define CR_C2BIT4       (0x10)
#define CR_C2OUTPUT     (0x20)
#define CR_C2FLAG       (0x40)
#define CR_C1FLAG       (0x80)

/**
 * @brief      Tell the machine that an interrupt output may have changed.
 */
static void _Interrupt(PIA6821STATE *pia) {
    if (pia->interrupt != NULL) (*pia->interrupt)(pia);
}

/**
 * @brief      Set C2, as an output.
 */
static void _DriveC2(PIA6821STATE *pia,int side,bool level) {
    if (pia->side[side].c2 == level) return;
    pia->side[side].c2 = level;
    if (pia->c2Output != NULL) (*pia->c2Output)(pia,side,level);
}

/**
 * @brief      C2's strobe, if it is set to give one : A was read, or B written.
 */
static void _Strobe(PIA6821STATE *pia,int side) {
    uint8_t control = pia->side[side].control;
    if ((control & (CR_C2OUTPUT | CR_C2BIT4)) != CR_C2OUTPUT) return;
    _DriveC2(pia,side,false);
    if (control & CR_C2BIT3) _DriveC2(pia,side,true);                               // A cycle later, so now.
}

/**
 * @brief      The levels of a port's pins, those that are inputs as high.
 */
uint8_t PIAPins(const PIA6821STATE *pia,int side) {
    const PIA6821SIDE *s = &pia->side[side];
    return (s->output & s->direction) | (uint8_t)~s->direction;
}

/**
 * @brief      Is IRQA or IRQB asserted ?
 */
bool PIAIRQ(const PIA6821STATE *pia,int side) {
    uint8_t control = pia->side[side].control;
    if ((control & CR_C1FLAG) && (control & CR_C1ENABLE)) return true;
    return (control & CR_C2FLAG) && (control & CR_C2BIT3) && !(control & CR_C2OUTPUT);
}

/**
 * @brief      Reset : every register 0, so every pin an input. C1's and C2's levels, which are
 *             from outside, stay (an output C2 goes high).
 */
void PIAReset(PIA6821STATE *pia) {
    for (int side = 0;side < 2;side++) {
        PIA6821SIDE *s = &pia->side[side];
        if (s->control & CR_C2OUTPUT) _DriveC2(pia,side,true);
        s->output = s->direction = s->control = 0;
        if (pia->output != NULL) (*pia->output)(pia,side,0xFF);
    }
    _Interrupt(pia);
}

/**
 * @brief      Read a register.
 *
 * @param      pia  The PIA
 * @param[in]  reg  0-3
 */
uint8_t PIARead(PIA6821STATE *pia,int reg) {
    int side = (reg >> 1) & 1;
    PIA6821SIDE *s = &pia->side[side];
    if (reg & 1) return s->control;
    if ((s->control & CR_PORT) == 0) return s->direction;
    uint8_t pins = (pia->input != NULL) ? (*pia->input)(pia,side) : 0xFF;
    uint8_t value = (pins & ~s->direction) | (s->output & s->direction);
    if (s->control & (CR_C1FLAG | CR_C2FLAG)) {                                     // Reading the port clears the flags.
        s->control &= ~(CR_C1FLAG | CR_C2FLAG);
        _Interrupt(pia);
    }
    if (side == PIA_A) _Strobe(pia,side);
    return value;
}

/**
 * @brief      Write a register.
 *
 * @param      pia   The PIA
 * @param[in]  reg   0-3
 * @param[in]  data  The byte
 */
void PIAWrite(PIA6821STATE *pia,int reg,uint8_t data) {
    int side = (reg >> 1) & 1;
    PIA6821SIDE *s = &pia->side[side];
    if (reg & 1) {                                                                  // Control : the flags can't be written,
        s->control = (s->control & (CR_C1FLAG | CR_C2FLAG)) | (data & 0x3F);        // and C2 as an output has none.
        if (data & CR_C2OUTPUT) {
            s->control &= ~CR_C2FLAG;
            _DriveC2(pia,side,(data & CR_C2BIT4) == 0 || (data & CR_C2BIT3) != 0);
        }
        _Interrupt(pia);
        return;
    }
    bool port = (s->control & CR_PORT) != 0;
    if (port) s->output = data; else s->direction = data;
    if (pia->output != NULL) (*pia->output)(pia,side,PIAPins(pia,side));
    if (port && side == PIA_B) _Strobe(pia,side);
}

/**
 * @brief      Set the level of CA1 or CB1. The edge the control register asks for sets its
 *             flag (whether or not it is to interrupt), and ends a C2 handshake.
 */
void PIASetC1(PIA6821STATE *pia,int side,bool level) {
    PIA6821SIDE *s = &pia->side[side];
    if (s->c1 == level) return;
    s->c1 = level;
    if (((s->control & CR_C1RISING) != 0) != level) return;
    s->control |= CR_C1FLAG;
    if ((s->control & (CR_C2OUTPUT | CR_C2BIT4 | CR_C2BIT3)) == CR_C2OUTPUT) _DriveC2(pia,side,true);
    _Interrupt(pia);
}

/**
 * @brief      Set the level of CA2 or CB2 from outside. Nothing happens if it is an output.
 */
void PIASetC2(PIA6821STATE *pia,int side,bool level) {
    PIA6821SIDE *s = &pia->side[side];
    if ((s->control & CR_C2OUTPUT) || s->c2 == level) return;
    s->c2 = level;
    if (((s->control & CR_C2BIT4) != 0) != level) return;
    s->control |= CR_C2FLAG;
    _Interrupt(pia);
}
