// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      test.c
//      Purpose :   Host tests for the 6821 : "make" in this directory.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "pia6821_module.h"

static PIA6821STATE pia;
static int failures,c2Changes,interrupts;
static uint8_t inputs = 0x5A,lastPins;

static uint8_t _Input(PIA6821STATE *p,int side) { return inputs; }
static void _Output(PIA6821STATE *p,int side,uint8_t pins) { lastPins = pins; }
static void _C2(PIA6821STATE *p,int side,bool level) { c2Changes++; }
static void _Int(PIA6821STATE *p) { interrupts++; }

#define CHECK(x) { if (!(x)) { failures++;printf("line %d : %s\n",__LINE__,#x); } }

int main(void) {
    for (int side = 0;side < 2;side++) {
        int port = side * 2,control = port + 1;
        memset(&pia,0,sizeof pia);
        pia.input = _Input;pia.output = _Output;pia.c2Output = _C2;pia.interrupt = _Int;
        PIAReset(&pia);
        CHECK(lastPins == 0xFF && PIARead(&pia,control) == 0);
        PIAWrite(&pia,port,0x0F);                                                   // Direction : the low half out.
        CHECK(PIARead(&pia,port) == 0x0F);
        PIAWrite(&pia,control,0x04);
        PIAWrite(&pia,port,0x33);
        CHECK(lastPins == 0xF3 && PIARead(&pia,port) == 0x53);

        PIASetC1(&pia,side,true);                                                   // Falling edge wanted, so nothing.
        CHECK(PIARead(&pia,control) == 0x04);
        PIASetC1(&pia,side,false);                                                  // The flag, but no interrupt
        CHECK(PIARead(&pia,control) == 0x84 && !PIAIRQ(&pia,side));
        PIAWrite(&pia,control,0x05);                                                // until it is allowed.
        CHECK(PIAIRQ(&pia,side) && !PIAIRQ(&pia,side ^ 1));
        PIARead(&pia,port);                                                         // Reading the port clears it.
        CHECK(!PIAIRQ(&pia,side) && PIARead(&pia,control) == 0x05);
        PIAWrite(&pia,control,0x07);                                                // Rising.
        PIASetC1(&pia,side,true);
        CHECK(PIAIRQ(&pia,side));
        PIARead(&pia,port);

        PIAWrite(&pia,control,0x1C);                                                // C2 in, rising, interrupts.
        PIASetC2(&pia,side,true);
        CHECK(PIAIRQ(&pia,side) && PIARead(&pia,control) == 0x5C);
        PIASetC2(&pia,side,false);
        CHECK(PIARead(&pia,control) == 0x5C);
        PIAWrite(&pia,control,0x34);                                                // C2 out, low : its flag goes.
        CHECK(!PIAIRQ(&pia,side) && PIARead(&pia,control) == 0x34 && !pia.side[side].c2);
        PIAWrite(&pia,control,0x3C);                                                // High.
        CHECK(pia.side[side].c2);

        c2Changes = 0;
        PIAWrite(&pia,control,0x2C);                                                // A pulse : for A on a read, B on a write.
        PIARead(&pia,port);
        CHECK(c2Changes == (side == PIA_A ? 2 : 0));
        PIAWrite(&pia,port,0);
        CHECK(c2Changes == 2);
        PIAWrite(&pia,control,0x24);                                                // Handshake : low until C1's edge.
        if (side == PIA_A) PIARead(&pia,port); else PIAWrite(&pia,port,0);
        CHECK(!pia.side[side].c2);
        PIASetC1(&pia,side,false);
        CHECK(pia.side[side].c2);
    }
    CHECK(interrupts > 0);
    printf("pia6821 : %s\n",failures ? "FAIL" : "PASS");
    return failures != 0;
}
