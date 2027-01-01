// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_io.c
//      Purpose :   What is at $FC00-$FEFF, and what the PIAs are connected to
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//          FC20    PIA 0 : A is the printer. B is the keyboard, and a drive's ready
//          FC24    PIA 1 : A is the drives, and halts the DMA CPU. B is the beeper and mouse, and halts the main CPU
//          FC40    6551 : the serial port (beta_serial.c)
//          FC80    6845 : address, and data
//          FCA0    The colour map
//          FCC0    PIA 2 : A is the task, and the DMA CPU's NMI. B is the graphics
//          FCE0    WD2797
//          FE00    The MMU's registers, which can't be read
//

#include <string.h>
#include "beta_module.h"
#include "storage_module.h"
#include "hid_module.h"

#define TASK_NMI        (0x80)                                                      // PIA 2, port A
#define TASK_FIXED      (0x40)
#define HALT_DMA        (0x80)                                                      // PIA 1, port A
#define RUN_MAIN        (0x02)                                                      // and B
#define MOUSE_LINES     (4)                                                         // Lines between its pulses
#define MOUSE_MOST      (200)                                                       // That can be waiting
#ifdef RUNTIME
#define PRINT_IN        "/"
#define PRINT_FILE      "/printer.txt"
#else
#define PRINT_IN        "/software/dragon-beta"
#define PRINT_FILE      "/software/dragon-beta/printer.txt"
#endif
#define PRINT_BUFFER    (256)

static uint8_t lastTask = 0xFF;
static int mouseX = 0,mouseY = 0;                                                   // Pulses to come
static uint8_t mouseWay = 0;                                                        // Bits 4 and 5 of port B
static uint8_t printed[PRINT_BUFFER];
static int printCount = 0,printQuiet = 0,acknowledge = 0;

/**
 * @brief      What a PIA asks for may have changed.
 */
static void _Interrupts(PIA6821STATE *pia) {
    const PIA6821STATE *p = &beta.pia[PIA_PRINTER],*m = &beta.pia[PIA_MOUSE],*t = &beta.pia[PIA_TASK];
    CPUSetIRQ(&beta.main,PIAIRQ(p,PIA_A) || PIAIRQ(m,PIA_A) || PIAIRQ(m,PIA_B) || PIAIRQ(t,PIA_A) || PIAIRQ(t,PIA_B) ||
                          SERInterrupt());
    CPUSetFIRQ(&beta.main,PIAIRQ(p,PIA_B));
}

void IOInterrupts(void) { _Interrupts(NULL); }

// *******************************************************************************************
//
//                              PIA 0 : the keyboard, and the printer
//
// *******************************************************************************************

static uint8_t _PrinterInput(PIA6821STATE *pia,int side) {
    if (side == PIA_A) return 0xFF;
    return KEYPins() | ((beta.fdc.disk[beta.fdc.drive].data == NULL) ? 0x40 : 0);
}

static void _PrinterOutput(PIA6821STATE *pia,int side,uint8_t pins) { if (side == PIA_B) KEYClock(pins); }

static void _Print(void) {
    if (printCount == 0) return;
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory(PRINT_IN); // A new card hasn't got it.
    const int32_t h = STGIsAvailable() ? FSOpenMode(PRINT_FILE,FSMODE_WRITE | FSMODE_APPEND) : -1;
    if (h >= 0) { FSWrite(h,printed,printCount);FSClose(h); } else LOG("Can't write to %s",PRINT_FILE);
    printCount = 0;
}

/**
 * @brief      CB2 loads the keyboard. CA2 going up is a character for the printer.
 */
static void _PrinterC2(PIA6821STATE *pia,int side,bool level) {
    static bool was = true;
    if (side == PIA_B) { KEYLoad(level);return; }
    if (level && !was) {
        const uint8_t c = PIAPins(pia,PIA_A);
        if (c != '\r') printed[printCount++] = c; else printed[printCount++] = '\n';
        if (printCount == PRINT_BUFFER) _Print();
        printQuiet = 0;acknowledge = 2;
    }
    was = level;
}

// *******************************************************************************************
//
//                                 PIA 1 : disks, beeper, mouse
//
// *******************************************************************************************

static uint8_t _MouseInput(PIA6821STATE *pia,int side) {
    if (side == PIA_A) return 0xFF;
    int32_t buttons = 0;
    HIDGetMouseStatus(NULL,NULL,&buttons);
    return mouseWay | ((buttons & 3) << 2);
}

static void _MouseOutput(PIA6821STATE *pia,int side,uint8_t pins) {
    if (side == PIA_A) {
        const bool isHalted = (pins & HALT_DMA) != 0;
        if (isHalted != ((beta.dma.lines & CPU_LINE_HALT) != 0)) {
            CPUSetHalt(&beta.dma,isHalted);
            CPUBreak(&beta.main);                                                   // How they share the bus changes now.
        }
        DSKSelect(pins);
        return;
    }
    CPUSetHalt(&beta.main,(pins & RUN_MAIN) == 0);
    AUDSetLevel((pins & pia->side[PIA_B].direction & 1) ? 255 : 0,BTANow());       // (Nothing drives it until it is an output.)
}

/**
 * @brief      The mouse gives a pulse for each step, across and down in turn, as OS-9 only takes one at a time.
 */
static void _MoveMouse(int line) {
    static int32_t wasX = 0,wasY = 0;
    PIA6821STATE *p = &beta.pia[PIA_MOUSE];
    int32_t x,y;
    if (line == 0 && HIDGetMouseMovement(&x,&y)) {
        mouseX += x - wasX;mouseY += y - wasY;wasX = x;wasY = y;
        mouseX = (mouseX > MOUSE_MOST) ? MOUSE_MOST : (mouseX < -MOUSE_MOST) ? -MOUSE_MOST : mouseX;
        mouseY = (mouseY > MOUSE_MOST) ? MOUSE_MOST : (mouseY < -MOUSE_MOST) ? -MOUSE_MOST : mouseY;
    }
    if ((line & (MOUSE_LINES * 2 - 1)) == 0 && mouseX != 0) {
        mouseWay = (mouseWay & ~0x10) | ((mouseX > 0) ? 0x10 : 0);
        mouseX += (mouseX > 0) ? -1 : 1;
        PIASetC1(p,PIA_A,false);PIASetC1(p,PIA_A,true);
    } else if ((line & (MOUSE_LINES * 2 - 1)) == MOUSE_LINES && mouseY != 0) {
        mouseWay = (mouseWay & ~0x20) | ((mouseY > 0) ? 0x20 : 0);
        mouseY += (mouseY > 0) ? -1 : 1;
        PIASetC2(p,PIA_A,false);PIASetC2(p,PIA_A,true);
    }
}

// *******************************************************************************************
//
//                                PIA 2 : the MMU, and graphics
//
// *******************************************************************************************

static void KEEPINRAM(_TaskOutput)(PIA6821STATE *pia,int side,uint8_t pins) {
    if (side == PIA_B) { beta.graphics = pins;return; }
    beta.task = pins & 15;
    beta.isMapped = (pins & TASK_FIXED) == 0;
    IOSelectMaps();
    if ((lastTask & TASK_NMI) && !(pins & TASK_NMI)) { CPUNMI(&beta.dma);CPUBreak(&beta.main); }
    lastTask = pins;
}

void IOSync(bool on) { PIASetC2(&beta.pia[PIA_TASK],PIA_B,on); }

void KEEPINRAM(IOLine)(int line) {
    PIA6821STATE *p = &beta.pia[PIA_PRINTER];
    SERLine();
    PIASetC1(p,PIA_B,false);PIASetC1(p,PIA_B,true);                                 // HSYNC
    if ((line & (MOUSE_LINES - 1)) == 0) _MoveMouse(line);
    if (acknowledge > 0 && --acknowledge == 0) { PIASetC1(p,PIA_A,true);PIASetC1(p,PIA_A,false); }
    if (line == 0 && printCount != 0 && ++printQuiet > 100) { _Print();printQuiet = 0; }
}

/**
 * @brief      The disk controller's DRQ is the DMA CPU's FIRQ, and its INTRQ goes to PIA 2.
 */
void KEEPINRAM(BTADiskLines)(void) {
    static bool wasRequest = false;
    if (beta.fdc.request != wasRequest) {
        wasRequest = beta.fdc.request;
        CPUSetFIRQ(&beta.dma,wasRequest);
        CPUBreak(&beta.main);
    }
    PIASetC1(&beta.pia[PIA_TASK],PIA_A,beta.fdc.interrupt);
}

// *******************************************************************************************
//
//                                         Addresses
//
// *******************************************************************************************

void IOReset(void) {
    beta.pia[PIA_PRINTER].input = _PrinterInput;
    beta.pia[PIA_PRINTER].output = _PrinterOutput;
    beta.pia[PIA_PRINTER].c2Output = _PrinterC2;
    beta.pia[PIA_MOUSE].input = _MouseInput;
    beta.pia[PIA_MOUSE].output = _MouseOutput;
    beta.pia[PIA_TASK].output = _TaskOutput;
    for (int i = 0;i < 3;i++) beta.pia[i].interrupt = _Interrupts;
    SERReset();
    lastTask = 0xFF;mouseX = mouseY = 0;
    for (int i = 0;i < 3;i++) PIAReset(&beta.pia[i]);                               // Their pins go high, so the DMA CPU stops, and the MMU is off.
    BTADiskLines();
}

uint8_t KEEPINRAM(IORead)(CPU6809STATE *cpu,uint16_t address) {
    switch (address >> 5) {
        case 0xFC20 >> 5:   return PIARead(&beta.pia[(address & 4) ? PIA_MOUSE : PIA_PRINTER],address & 3);
        case 0xFC40 >> 5:   return SERRead(address & 3);
        case 0xFC80 >> 5:   return ((address & 1) && beta.crtcSelect >= 14 && beta.crtcSelect <= 15) ? beta.crtc[beta.crtcSelect] : 0; // (16 and 17 : the light pen's)
        case 0xFCC0 >> 5:   return PIARead(&beta.pia[PIA_TASK],address & 3);
        case 0xFCE0 >> 5: {
            const uint8_t d = DSKRead(address & 3,BTANow());
            BTADiskLines();
            return d;
        }
    }
    return 0xFF;
}

void KEEPINRAM(IOWrite)(CPU6809STATE *cpu,uint16_t address,uint8_t data) {
    if (address >= 0xFE00) { IOWritePage((cpu == &beta.dma) ? 0 : beta.task,address & 15,data);return; }
    switch (address >> 5) {
        case 0xFC20 >> 5:   PIAWrite(&beta.pia[(address & 4) ? PIA_MOUSE : PIA_PRINTER],address & 3,data);return;
        case 0xFC40 >> 5:   SERWrite(address & 3,data);return;
        case 0xFC80 >> 5:
            if ((address & 1) == 0) beta.crtcSelect = data & 31; else if (beta.crtcSelect < 16) beta.crtc[beta.crtcSelect] = data;
            return;
        case 0xFCA0 >> 5:   beta.colourMap[address & 3] = data & 15;return;
        case 0xFCC0 >> 5:   PIAWrite(&beta.pia[PIA_TASK],address & 3,data);return;
        case 0xFCE0 >> 5:   DSKWrite(address & 3,data,BTANow());BTADiskLines();return;
    }
}
