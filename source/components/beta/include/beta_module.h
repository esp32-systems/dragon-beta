// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_module.h
//      Purpose :   The Dragon Beta : two 6809s, an MMU, a 6845, three PIAs and a WD2797
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"
#include "cpu_module.h"
#include "pia6821_module.h"
#include "wd1793_module.h"
#include "roms_module.h"

#define BETA_CLOCK      (1750000)                                                   // Both CPUs', Hz
#define BETA_LINE       (112)                                                       // Cycles in a line, and lines in a frame, until the 6845
#define BETA_LINES      (312)                                                       // is told otherwise
#define BETA_FRAME_US   (19968)                                                     // Then
#define BETA_ROM_SIZE   (0x4000)
#define BETA_MOST_RAM   (768)                                                       // K
#define BETA_DRIVES     (4)
#define BETA_MAX_SPEED  (16)
#define BETA_COLOURS    (16)

typedef enum { ROM_BOOT,ROM_CHARACTERS,BETA_ROMS } BETAROM;                         // In the order that BTASetROMs() has them
enum { PIA_PRINTER,PIA_MOUSE,PIA_TASK };                                            // $FC20 : printer and keyboard, $FC24 : disk select, beeper and mouse, $FCC0 : MMU and graphics

typedef struct { uint8_t *read[16],*write[16]; } BETAMAP;                           // What a CPU sees : where each 4K page is

typedef struct {
    CPU6809STATE main,dma;
    uint8_t *ram,*rom;                                                              // 768K, and a copy of the ROM
    const uint8_t *characters;
    int blocks;                                                                     // RAM that it has, in 4K blocks
    uint8_t page[16][16];                                                           // The MMU's registers : [task][page] is a block
    BETAMAP maps[16],fixedMap;                                                      // What they give, and the map with it off
    uint8_t task;                                                                   // The main CPU's
    bool isMapped;                                                                  // The MMU is on.
    PIA6821STATE pia[3];
    uint8_t crtcSelect,crtc[18];                                                    // The 6845
    uint8_t colourMap[4];
    uint8_t graphics;                                                               // PIA 2's port B : GRAPHICS_xxx
    FDC fdc;
} BETASTATE;

extern BETASTATE beta;

#define GRAPHICS_BRIGHT     (0x01)                                                  // Every colour of the text
#define GRAPHICS_SET_2      (0x02)                                                  // Of characters
#define GRAPHICS_HIGH       (0x04)                                                  // 16 pixels from each word
#define GRAPHICS_TEXT       (0x08)
#define GRAPHICS_MAPPED     (0x10)                                                  // By the colour map. Or 16 colours
#define GRAPHICS_FAST       (0x20)                                                  // The 6845 has every cycle, not every other

//
//      A line to be drawn : up to 128 words of memory, and what they mean.
//
#define BETA_WORDS      (80)
typedef struct {
    uint16_t row;                                                                   // Of the display
    uint8_t rows;                                                                   // It is this many, 1 to 3. 0 : the start of a frame
    uint8_t graphics,words,raster,isBottom,isFlashing;                              // isBottom : of characters twice as high
    uint8_t cursor;                                                                 // The word that it is on, or $FF
    int16_t left;                                                                   // Where it starts, of 640
    uint8_t map[4];
    uint8_t data[BETA_WORDS * 2];
} __attribute__((aligned(4))) BETALINE;

typedef struct {
    uint64_t cycles,busy;                                                           // The main CPU's, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
} BETASTATISTICS;

//      beta_machine.c
bool BTAInitialise(void);                                                           // false if there isn't enough memory
void BTASetROMs(ROMFILE *roms);                                                     // In BETAROM's order, before BTAReset()
const char *BTAMissingROMs(void);                                                   // What it can't start without, or ""
void BTASetMemory(int k);                                                           // 128, 256, 512 or 768, from the next reset
int BTAGetMemory(void);
void BTAReset(void);                                                                // Turn it off, and on
void BTAPressReset(void);                                                           // The button : memory is kept
void BTASetTurbo(bool on);                                                          // The CPUs have all the time there is
bool BTAGetTurbo(void);
void BTAAdjustTurbo(int taken,int most);                                            // After a frame, microseconds
void BTARunFrame(bool draw);
int BTAFrameTime(void);                                                             // Of the last, microseconds
int64_t BTAClock(void);                                                             // Cycles since the start, but for turbo's
int64_t BTANow(void);                                                               // and in the middle of a line
uint8_t BTAPeek(uint16_t address);                                                  // As the main CPU sees it, but not the chips
void BTAPoke(uint16_t address,uint8_t data);
#ifdef CPU_DEBUGGER
void BTASetIdle(void (*idle)(void));                                                // Tell the debugger about it, and what to call while it is stopped
#endif
void BTADiskLines(void);                                                            // The disk controller's have changed.
//      beta_io.c
void IOReset(void);
uint8_t IORead(CPU6809STATE *cpu,uint16_t address);                                 // $FC00-$FEFF
void IOWrite(CPU6809STATE *cpu,uint16_t address,uint8_t data);
void IOWritePage(int task,int page,uint8_t block);                                  // One of the MMU's registers
void IOSelectMaps(void);
void IOLine(int line);                                                              // A line has begun : HSYNC, the mouse and the printer
void IOSync(bool on);                                                               // VSYNC
void IOInterrupts(void);                                                            // The serial port's may have changed.
//      beta_serial.c
void SERReset(void);
uint8_t SERRead(int reg);
void SERWrite(int reg,uint8_t data);
void SERLine(void);
bool SERInterrupt(void);
//      beta_run.c
bool BTAUpdate(void);                                                               // Run a frame, if it is time for one
void BTASetSpeed(int times);                                                        // 0 is flat out
int BTAGetSpeed(void);
void BTAPause(bool on);
bool BTAIsPaused(void);
void BTARunFrames(uint32_t frames);                                                 // Then pause
uint32_t BTAFramesLeft(void);
void BTADrawNextFrame(void);
BETASTATISTICS *BTAGetStatistics(void);
//      beta_video.c
bool VIDInitialise(void);
bool VIDReady(void);                                                                // The last frame has all been drawn
void VIDFlush(void);                                                                // Wait until it has
void VIDRedraw(void);                                                               // All of the next
void VIDBegin(bool isNew);                                                          // Before a frame's lines : isNew if they have moved
void VIDLine(const BETALINE *l);
void VIDEnd(void);
//      beta_sound.c
bool AUDInitialise(int sampleRate);
void AUDSetLevel(int level,int64_t now);                                            // 0 to 255
void AUDAdvance(int64_t now);
void AUDFill(int16_t *stereo,int frames);
//      beta_disk.c
bool DSKInsert(int drive,const char *name);                                         // On the storage, or "" for none
bool DSKInsertData(int drive,const char *name,const uint8_t *data,int size);        // Or one that has been read
bool DSKCreate(const char *name);                                                   // Make an empty one's file, that OS-9 can use
const char *DSKWhere(int drive);
bool DSKIsBusy(void);
void DSKReset(void);
void DSKSave(void);                                                                 // What was written
void DSKUpdate(void);                                                               // Each frame : saves it, when it is quiet
int DSKRun(int64_t now);                                                            // Gives the cycles until it has something to do
void DSKSelect(uint8_t pins);                                                       // PIA 1's port A
uint8_t DSKRead(int reg,int64_t now);
void DSKWrite(int reg,uint8_t data,int64_t now);
//      beta_keyboard.c
void KEYUpdate(void);                                                               // Once a frame
void KEYType(const char *text);
bool KEYIsTyping(void);
void KEYReset(void);
void KEYClock(uint8_t pins);                                                        // PIA 0's port B
void KEYLoad(bool level);                                                           // and its CB2
uint8_t KEYPins(void);                                                              // Bits 2 and 5 of it, to be read
void KEYHoldJoystick(int n,uint8_t bits);                                           // Gamepads are the number pad : JOY_xxx
void KEYSetJoystick(int n,uint8_t bits);
enum { JOY_LEFT = 1,JOY_RIGHT = 2,JOY_UP = 4,JOY_DOWN = 8,JOY_BUTTON = 16 };
