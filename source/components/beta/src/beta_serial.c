// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_serial.c
//      Purpose :   The serial port : a 6551, which is OS-9's /t1
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//          FC40    Data
//          FC41    Status. Written : a reset
//          FC42    Command     7-5 parity, 3-2 sending, and its interrupt, 1 no interrupt when one comes, 0 on
//          FC43    Control     7 stop bits, 6-5 how many bits, 3-0 the speed
//
//      On the board it is the UEXT connector, and on the PC a TCP port (-uart). A byte takes the time that it would on
//      the wire, counted in lines. The other end is always there and ready, as neither has the wires that say so.
//

#include "beta_module.h"

#define ST_FULL         (0x08)
#define ST_OVERRUN      (0x04)
#define ST_EMPTY        (0x10)
#define ST_IRQ          (0x80)
#define CMD_ON          (0x01)
#define CMD_NORECEIVE   (0x02)                                                      // No interrupt for one received
#define CMD_ECHO        (0x10)
#define LINE_HZ         (BETA_CLOCK / BETA_LINE)

static uint8_t command = 0,control = 0,status = ST_EMPTY,received = 0,toSend = 0;
static int sending = 0,receiving = 0,waiting = 0,line = 0;                          // Sixteenths of a line to go, and lines that it hasn't gone

static int _Baud(void) {
    static const uint16_t rates[16] = { 9600,50,75,110,135,150,300,600,1200,1800,2400,3600,4800,7200,9600,19200 };
    return rates[control & 15];
}

/**
 * @brief      How long a byte takes, in sixteenths of a line.
 */
static int _ByteTime(void) {
    const int bits = 1 + 8 - ((control >> 5) & 3) + ((command & 0x20) ? 1 : 0) + ((control & 0x80) ? 2 : 1);
    return bits * LINE_HZ * 16 / _Baud();
}

static void _Setup(void) {
    COMUartSetup(_Baud(),8 - ((control >> 5) & 3),(command & 0x20) ? ((command & 0x40) ? 2 : 1) : 0);
}

static void _Interrupt(void) { status |= ST_IRQ;IOInterrupts(); }

bool SERInterrupt(void) { return (status & ST_IRQ) != 0; }

void SERReset(void) {
    command = CMD_NORECEIVE;control = 0;status = ST_EMPTY;sending = receiving = waiting = 0;
}

uint8_t SERRead(int reg) {
    uint8_t s;
    switch (reg) {
        case 0:     status &= ~(ST_FULL | ST_OVERRUN);return received;
        case 1:     s = status;status &= ~ST_IRQ;if (s & ST_IRQ) IOInterrupts();return s;
        case 2:     return command;
        default:    return control;
    }
}

void SERWrite(int reg,uint8_t data) {
    switch (reg) {
        case 0:
            toSend = data;status &= ~ST_EMPTY;
            break;
        case 1:                                                                     // The speed is kept.
            command = (command & 0xE0) | CMD_NORECEIVE;status &= ~(ST_OVERRUN | ST_IRQ);
            IOInterrupts();
            break;
        case 2:
            command = data;_Setup();
            if ((data & 0x0D) == 0x05 && (status & ST_EMPTY)) _Interrupt();         // There is room now.
            break;
        case 3:
            control = data;_Setup();
            break;
    }
}

static void _Sent(void) {
    status |= ST_EMPTY;
    if ((command & 0x0D) == 0x05) _Interrupt();
}

static void _Received(uint8_t byte) {
    if (status & ST_FULL) status |= ST_OVERRUN; else { received = byte;status |= ST_FULL; }
    if ((command & 0x1C) == CMD_ECHO && (status & ST_EMPTY)) { toSend = byte;status &= ~ST_EMPTY; }
    if (!(command & CMD_NORECEIVE)) _Interrupt();
}

/**
 * @brief      Every line. One that is received is looked for every few lines, as that isn't quick.
 */
void KEEPINRAM(SERLine)(void) {
    if (sending > 0) sending -= 16;
    if (receiving > 0) receiving -= 16;
    if (sending <= 0 && !(status & ST_EMPTY)) {                                     // Nobody there : it is lost.
        if (COMUartWrite(toSend) || ++waiting > LINE_HZ / 100) {
            sending += _ByteTime();waiting = 0;_Sent();
        }
    } else if (sending <= 0 && (command & 0x0D) == 0x05) {                          // With nothing to send it asks again at each byte's time.
        sending += _ByteTime();_Interrupt();                                        // OS-9 needs that : it can miss one as a byte comes.
    }
    if (sending < 0) sending = 0;
    if ((++line & 7) == 0 && (command & CMD_ON) && receiving <= 0) {
        const int byte = COMUartRead();
        receiving = 0;
        if (byte >= 0) { receiving = _ByteTime() - 64;_Received(byte); }            // (Then up to 8 lines more, or 4 as a rule.)
    }
}
