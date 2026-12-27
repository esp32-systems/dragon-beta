// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_machine.c
//      Purpose :   Memory, the two CPUs, and running a frame
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The MMU has 16 tasks, each of 16 pages of 4K, which are any of 256 blocks. Each task's map is kept worked out, so that
//      changing task, which OS-9 does all the time, is changing a pointer. I/O is at $FC00-$FEFF in every one.
//
//      The DMA CPU has the bus first : it runs a few instructions, then the main CPU has the cycles in which they left the bus
//      alone. While it is halted, or waits, the main CPU runs by itself.
//
//      Everything is timed by lines, as long as the 6845 makes them, in pieces that end when the disk has something to do.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "beta_module.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define PAGE            (0x1000)
#define BLOCK_ROM       (0xFC)                                                      // The first of the ROM's,
#define BLOCK_FIXED     (0xF0)                                                      // and of the map without the MMU
#define DMA_CYCLES      (32)                                                        // It runs for this many at a time. Fewer is slower.
#define TURBO_MOST      (24)
#define DISPLAY_ROWS    (720)

BETASTATE beta;
static ROMFILE *roms = NULL;
static int nextMemory = 256;
static uint8_t *nowhere,*bin;                                                       // Reads as $FF ; writes are lost
static int owed = 0,overrun = 0;                                                    // Cycles that the main CPU has to come, and that were run too many
static int64_t pieceStart = 0;                                                      // When this piece of the line began, but for turbo's,
static uint32_t pieceRun = 0;                                                       // and what has been run of it, with them
static int rate = 1,turboRate = 1;
static bool turbo = false;
static int frameCycles = BETA_LINE * BETA_LINES;
static BETALINE job;

// *******************************************************************************************
//
//                                          Memory
//
// *******************************************************************************************

#define IS_IO(address)              ((uint16_t)((address) - 0xFC00) < 0x300)
#define MAP(cpu)                    ((BETAMAP *)(cpu)->memory)
#define CPU_FETCH(cpu,address)      (MAP(cpu)->read[(uint16_t)(address) >> 12][(address) & 0xFFF])
#define CPU_READ(cpu,address)       (IS_IO(address) ? IORead(cpu,address) : CPU_FETCH(cpu,address))
#define CPU_WRITE(cpu,address,data) { if (IS_IO(address)) IOWrite(cpu,address,data); \
                                      else MAP(cpu)->write[(uint16_t)(address) >> 12][(address) & 0xFFF] = (data); }
#include "cpu_execute.h"

static void _MapPage(BETAMAP *map,int page,uint8_t block) {
    if (block < beta.blocks) map->read[page] = map->write[page] = beta.ram + block * PAGE;
    else {
        map->read[page] = (block >= BLOCK_ROM) ? beta.rom + (block - BLOCK_ROM) * PAGE : nowhere;
        map->write[page] = bin;
    }
}

void IOWritePage(int task,int page,uint8_t block) {
    beta.page[task][page] = block;
    _MapPage(&beta.maps[task],page,block);
}

void IOSelectMaps(void) {
    beta.main.memory = beta.isMapped ? &beta.maps[beta.task] : &beta.fixedMap;
    beta.dma.memory = beta.isMapped ? &beta.maps[0] : &beta.fixedMap;               // The DMA CPU always has task 0's.
}

uint8_t BTAPeek(uint16_t address) { return IS_IO(address) ? 0xFF : CPU_FETCH(&beta.main,address); }
void BTAPoke(uint16_t address,uint8_t data) { if (!IS_IO(address)) MAP(&beta.main)->write[address >> 12][address & 0xFFF] = data; }

// *******************************************************************************************
//
//                                         Both CPUs
//
// *******************************************************************************************

int64_t BTAClock(void) { return pieceStart; }
int64_t KEEPINRAM(BTANow)(void) { return pieceStart + ((rate == 1) ? pieceRun : pieceRun / rate); }

static inline bool _IsDMAAsleep(void) {
    if (beta.dma.lines & CPU_LINE_HALT) return true;
    return beta.dma.wait != CPU_WAIT_NONE && (beta.dma.lines & CPU_LINES_INTERRUPT) == 0;
}

/**
 * @return     How many were run : as asked for, unless there was a breakpoint. A few more come off the next.
 */
static int KEEPINRAM(_RunCPUs)(int cycles) {
    int left = cycles - overrun;
    while (left > 0 && !beta.main.breakHit && !beta.dma.breakHit) {
        if (_IsDMAAsleep()) {
            owed -= CPUExecute(&beta.main,owed + left);
            if (owed < 0) {                                                         // Time has passed, for both.
                CPUExecute(&beta.dma,-owed);
                left += owed;pieceRun -= owed;
                owed = 0;
            }
        } else {
            const uint64_t dead = beta.dma.deadCycles;
            const int ran = CPUExecute(&beta.dma,(left > DMA_CYCLES) ? DMA_CYCLES : left);
            left -= ran;pieceRun += ran;
            owed += (int)(beta.dma.deadCycles - dead);
            if (owed > 0 && !beta.dma.breakHit) owed -= CPUExecute(&beta.main,owed);
        }
    }
    overrun = (left < 0) ? -left : 0;
    return cycles - ((left > 0) ? left : 0);
}

#ifdef CPU_DEBUGGER
static uint8_t *_Pointer(int cpu,uint16_t address) {
    if (IS_IO(address)) return NULL;
    uint8_t *page = MAP(cpu ? &beta.dma : &beta.main)->read[address >> 12];
    return (page == nowhere) ? NULL : page + (address & 0xFFF);
}
static uint8_t *_Physical(uint32_t address) {
    const uint32_t block = (address >> 12) & 0xFF;
    if (block < (uint32_t)beta.blocks) return beta.ram + (address & 0xFFFFF);
    return (block >= BLOCK_ROM) ? beta.rom + (address & (BETA_ROM_SIZE - 1)) : NULL;
}
static void _Describe(int line,char *buffer,int size) {
    const int task = (line == 0) ? beta.task : 0;
    int n = snprintf(buffer,size,"%s \t%2d%s",line ? "DMA  task" : "Main task",task,beta.isMapped ? " " : "*");
    for (int page = 0;page < 16 && n < size;page++) n += snprintf(buffer + n,size - n," %02X",beta.page[task][page]);
}
static DBGMACHINE debugged = {
    .cpu = { &beta.main,&beta.dma },.name = { "Main CPU","DMA CPU" },
    .pointer = _Pointer,.physical = _Physical,.describe = _Describe,.run = _RunCPUs,.reset = BTAPressReset
};
void BTASetIdle(void (*idle)(void)) { debugged.idle = idle;DBGSetMachine(&debugged); }
#define EXECUTE(n)      DBGExecute(n)
#else
#define EXECUTE(n)      _RunCPUs(n)
#endif

// *******************************************************************************************
//
//                                           Reset
//
// *******************************************************************************************

static uint8_t *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

bool BTAInitialise(void) {
    beta.ram = _Allocate(BETA_MOST_RAM * 1024);
    beta.rom = _Allocate(BETA_ROM_SIZE);
    nowhere = _Allocate(PAGE);bin = _Allocate(PAGE);
    if (beta.ram == NULL || beta.rom == NULL || nowhere == NULL || bin == NULL) return false;
    memset(nowhere,0xFF,PAGE);
    beta.blocks = nextMemory / 4;
    IOSelectMaps();
    return VIDInitialise();
}

void BTASetROMs(ROMFILE *files) { roms = files; }
const char *BTAMissingROMs(void) {
    for (int i = 0;i < BETA_ROMS;i++) if (roms[i].data == NULL) return roms[i].name;
    return "";
}
int BTAGetMemory(void) { return nextMemory; }
void BTASetMemory(int k) { nextMemory = (k <= 128) ? 128 : (k <= 256) ? 256 : (k <= 512) ? 512 : BETA_MOST_RAM; }

void BTAPressReset(void) {
    DSKReset();
    KEYReset();
    IOReset();
    owed = overrun = 0;
    CPUReset(&beta.main);
    CPUReset(&beta.dma);
}

void BTAReset(void) {
    beta.blocks = nextMemory / 4;
    memcpy(beta.rom,roms[ROM_BOOT].data,BETA_ROM_SIZE);
    beta.characters = roms[ROM_CHARACTERS].data;
    for (int i = 0;i < BETA_MOST_RAM * 1024;i++) beta.ram[i] = (i & 0x80) ? 0xFF : 0x00; // Not all 0, as real RAM isn't.
    memset(beta.crtc,0,sizeof(beta.crtc));
    for (int i = 0;i < 4;i++) beta.colourMap[i] = i;
    for (int page = 0;page < 16;page++) {
        _MapPage(&beta.fixedMap,page,BLOCK_FIXED + page);
        for (int task = 0;task < 16;task++) IOWritePage(task,page,0);
    }
    BTAPressReset();
    VIDRedraw();
}

void BTASetTurbo(bool on) { turbo = on;turboRate = 1; }
bool BTAGetTurbo(void) { return turbo; }

/**
 * @brief      After a frame : change turbo's speed for what is left of the time.
 */
void BTAAdjustTurbo(int taken,int most) {
    if (!turbo || taken <= 0) return;
    int better = turboRate * most / taken;
    if (better > turboRate + 1) better = turboRate + 1;                             // Slowly up, but straight down.
    turboRate = (better < 1) ? 1 : (better > TURBO_MOST) ? TURBO_MOST : better;
}

// *******************************************************************************************
//
//                                          A frame
//
// *******************************************************************************************

static inline bool _IsInterlaced(void) { return (beta.crtc[8] & 3) == 3; }
static inline int _RowLines(void) { return _IsInterlaced() ? beta.crtc[9] + 2 : beta.crtc[9] + 1; } // Of both fields

/**
 * @brief      The line's words, as the 6845 reads them.
 *
 * @param[in]  y      The line, from the picture's first
 * @param[in]  start  The address of that
 */
static void KEEPINRAM(_Draw)(int y,int start,uint32_t frames) {
    const uint8_t *r = beta.crtc;
    const int each = _RowLines(),row = y / each,raster = y % each;
    const int part = (r[6] * each > 300) ? 4 : 2,words = (r[1] > BETA_WORDS) ? BETA_WORDS : r[1]; // Five rows are this many lines.
    const int top = (DISPLAY_ROWS - r[6] * each * 5 / part) / 2,at = top + y * 5 / part,rows = top + (y + 1) * 5 / part - at;
    if (row >= r[6] || words == 0 || at < 0 || at + rows > DISPLAY_ROWS) return;
    const bool isText = (beta.graphics & GRAPHICS_TEXT) != 0;
    job.row = at;job.rows = rows;job.graphics = beta.graphics;job.words = words;job.raster = raster;
    job.isBottom = isText && (row & 1);
    job.cursor = 0xFF;job.isFlashing = false;job.left = 0;
    int address = (start + row * r[1]) & 0x3FFF;
    if (isText) {
        const int blink = (r[10] >> 5) & 3,cursor = (((r[14] << 8) | r[15]) - address) & 0x3FFF;
        const bool isOn = blink == 0 || (blink == 2 && (frames & 8)) || (blink == 3 && (frames & 16));
        if (isOn && cursor < words && raster >= (r[10] & 31) && raster <= (r[11] & 31)) job.cursor = cursor;
        job.isFlashing = (frames >> 5) & 1;
        const int top = (beta.graphics & 0xC0) << 9;                                // Which 32K
        for (int i = 0;i < words * 2;) {
            const int from = top | ((address * 2 + i) & 0x7FFF),here = 0x8000 - (from & 0x7FFF),n = (words * 2 - i < here) ? words * 2 - i : here;
            memcpy(job.data + i,beta.ram + from,n);
            i += n;
        }
    } else {
        memcpy(job.map,beta.colourMap,4);
        uint16_t *to = (uint16_t *)job.data;
        const uint16_t *ram = (const uint16_t *)beta.ram;
        for (int i = 0;i < words;i++) to[i] = ram[(((address + i) & 0x1FFF) << 3) | (raster & 7)];
        const bool isFast = (beta.graphics & GRAPHICS_FAST) != 0;
        const int width = isFast ? 8 : 16,border = (r[0] + 1 - r[2] - (r[3] & 15)) * width - 104; // (gfxpack's modes fill it all.)
        const int spare = 640 - words * width;
        job.left = (border < 0) ? 0 : (border > spare) ? ((spare < 0) ? 0 : spare) : border;
    }
    VIDLine(&job);
}

/**
 * @brief      A line's time, in pieces that end when the disk has something to do.
 */
static void KEEPINRAM(_RunFor)(int cycles) {
    while (cycles > 0) {
        const int disk = DSKRun(pieceStart),n = (disk < cycles) ? disk : cycles;
        pieceRun = 0;
        EXECUTE(n * rate);
        pieceStart += n;pieceRun = 0;
        cycles -= n;
    }
}

int BTAFrameTime(void) { return (int)((int64_t)frameCycles * 1000000 / BETA_CLOCK); }

void KEEPINRAM(BTARunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    static uint32_t frames = 0;
    const uint8_t *r = beta.crtc;
    const int64_t before = pieceStart;
    rate = turbo ? turboRate : 1;
    KEYUpdate();DSKUpdate();
    const int start = ((r[12] << 8) | r[13]) & 0x3FFF;                              // It is kept from here.
    static uint32_t shape = 0;                                                      // Where the lines go, and are from
    const uint32_t now = (r[6] << 16) | (r[9] << 8) | (r[8] << 6) | (r[1] ^ (beta.graphics & (GRAPHICS_TEXT | GRAPHICS_FAST)) << 24);
    if (draw) { VIDBegin(now != shape);shape = now; }
    for (int line = 0,sync = -1;;line++) {
        const int each = _RowLines(),halves = _IsInterlaced() ? 1 : 0;
        int lines = (((r[4] + 1) * each) >> halves) + r[5];
        if (r[0] < 16 || lines < 64 || lines > 1000) lines = BETA_LINES;            // (Not set up yet)
        if (line >= lines) break;
        if (line == ((r[7] * each) >> halves) % lines) { IOSync(true);sync = line;frames++; }
        if (sync >= 0 && line == sync + 4) IOSync(false);
        IOLine(line);
        const int length = (r[0] < 16) ? BETA_LINE : (r[0] + 1) * ((beta.graphics & GRAPHICS_FAST) ? 1 : 2);
        if (draw && r[0] >= 16) {
            _Draw(halves ? line * 2 : line,start,frames);
            if (halves) _Draw(line * 2 + 1,start,frames);                           // Both fields, so that the picture doesn't shake
        }
        _RunFor(length);
        #ifdef CPU_DEBUGGER
        if (!COMAppRunning()) break;
        #endif
        AUDAdvance(pieceStart);
    }
    IOSync(false);
    if (draw) VIDEnd();
    frameCycles = (int)(pieceStart - before);
    BTAGetStatistics()->cycles += (int64_t)frameCycles * rate;
}
