// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      screen.c
//      Purpose :   6809 debugger : what is on its screen.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      A grid of GRID_WIDTH x GRID_HEIGHT characters (the Neo6502 emulator's 5 x 7 font in
//      6 x 8 cells), which platform.c shows. The rows and columns below are from 0, inside a
//      blank row and column at each edge :
//
//          Rows 0-19, columns 0-35     Disassembly from the code address, for the CPU looked
//                                      at : address, bytes, instruction
//          Rows 0-14, columns 40-71    Registers of both, side by side. The one looked at is
//                                      highlighted.
//          Rows 16-18, columns 40-71   The breakpoint
//          Rows 21-22                  The machine's description (the memory map)
//          Rows 24-31                  Memory from the data address, 16 bytes a row
//          Row 33                      The keys
//
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "cpu_disassembler.h"
#include "debugger_local.h"

#define CODE_LINES      (20)
#define MEMORY_LINES    (8)

DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];
const uint16_t dbgColours[DBG_COLOURS] = { 0x004,0x0F0,0x0FF,0xFF0,0xF00 };         // As the Neo6502's.

/**
 * @brief      Put text in the grid. (Not inlined : GCC's array bounds check, -O2, then
 *             wrongly thinks it runs past the end of the strings.)
 *
 * @param[in]  col         Column
 * @param[in]  row         Row
 * @param[in]  text        Text
 * @param[in]  colour      Colour
 * @param[in]  background  Background colour
 */
static __attribute__((noinline)) void _Text(int col,int row,const char *text,int colour,int background) {
    for (col++,row++;*text != '\0' && col < GRID_WIDTH - 1;text++,col++) {
        int c = (uint8_t)*text;
        dbgGrid[row][col].character = (c < 0x20 || c > 0x7F) ? '?' : c;
        dbgGrid[row][col].colours = (colour << 4) | background;
    }
}

/**
 * @brief      Put a hex number in the grid
 */
static void _Hex(int col,int row,uint32_t value,int digits,int colour) {
    char buffer[12];
    snprintf(buffer,sizeof(buffer),"%0*X",digits,(unsigned)value);
    _Text(col,row,buffer,colour,DBG_BACKGROUND);
}

/**
 * @brief      Lower case, but for hex numbers : after $ or &, or ending in h, or a segment before a colon.
 */
static void _LowerCase(char *p) {
    while (*p != '\0') {
        if (!isalnum((unsigned char)*p)) {
            const bool isHex = *p == '$' || *p == '&';
            p++;
            while (isHex && isxdigit((unsigned char)*p)) p++;
            continue;
        }
        char *end = p,*digits = p;
        while (isalnum((unsigned char)*end)) end++;
        while (isxdigit((unsigned char)*digits)) digits++;
        const bool isHex = (digits == end - 1 && *digits == 'h' && end - p > 2) || (digits == end && end - p == 4 && *end == ':');
        for (;p < end;p++) if (!isHex) *p = tolower((unsigned char)*p);
    }
}

/**
 * @brief      The disassembly.
 */
static void _Code(void) {
    const CPU6809STATE *cpu = dbg.machine->cpu[dbg.cpu];
    uint16_t a = dbg.codeAddress;
    for (int row = 0;row < CODE_LINES;row++) {
        char buffer[64],text[8];
        bool isPC = (a == cpu->pc);
        bool isBreak = dbg.breakpoint != NULL && (*dbg.machine->pointer)(dbg.cpu,a) == dbg.breakpoint;
        snprintf(text,sizeof(text),"%04X",a);
        _Text(0,row,text,isPC ? DBG_HIGHLIGHT : DBG_ADDRESS,isBreak ? DBG_BREAKPOINT : DBG_BACKGROUND);
        int size = CPUDisassemble(a,buffer,DBGPeek);
        _LowerCase(buffer);
        for (int i = 0;i < size;i++) _Hex(5 + i * 2,row,DBGPeek(a + i),2,DBG_ADDRESS);
        buffer[20] = '\0';                                                          // Longer than any there is.
        _Text(16,row,buffer,isPC ? DBG_HIGHLIGHT : DBG_DATA,DBG_BACKGROUND);
        a += size;
    }
}

static uint64_t frameStart[2] = { 0,0 };                                            // Their cycle counts when this frame began

/**
 * @brief      The machine calls this when each frame begins.
 */
void DBGNewFrame(void) {
    for (int n = 0;n < 2 && dbg.machine != NULL;n++) if (dbg.machine->cpu[n] != NULL) frameStart[n] = dbg.machine->cpu[n]->totalCycles;
}

/**
 * @brief      A CPU's registers.
 *
 * @param[in]  n    Which
 * @param[in]  col  Where
 */
static void _Registers(int n,int col) {
    const CPU6809STATE *cpu = dbg.machine->cpu[n];
    struct { const char *name;uint32_t value;int digits; } regs[] = {
        { "A",cpu->a,2 },{ "B",cpu->b,2 },{ "DP",cpu->dp,2 },{ "CC",cpu->cc,2 },
        { "X",cpu->x,4 },{ "Y",cpu->y,4 },{ "U",cpu->u,4 },{ "S",cpu->s,4 },{ "PC",cpu->pc,4 }
    };
    _Text(col,0,dbg.machine->name[n],(n == dbg.cpu) ? DBG_HIGHLIGHT : DBG_ADDRESS,DBG_BACKGROUND);
    int count = sizeof(regs)/sizeof(regs[0]);
    for (int i = 0;i < count;i++) {
        _Text(col,2 + i,regs[i].name,DBG_ADDRESS,DBG_BACKGROUND);
        _Hex(col + 3,2 + i,regs[i].value,regs[i].digits,DBG_DATA);
    }
    char buffer[12];                                                                // Since the frame began (a reset can put the
    const uint64_t now = cpu->totalCycles;
    snprintf(buffer,sizeof(buffer),"%u",(unsigned)(now < frameStart[n] ? now : now - frameStart[n]));
    _Text(col,2 + count,"CY",DBG_ADDRESS,DBG_BACKGROUND);                           // count back)
    _Text(col + 3,2 + count,buffer,DBG_DATA,DBG_BACKGROUND);
    count++;
    char flags[9] = "EFHINZVC";                                                     // The flags that are set.
    for (int i = 0;i < 8;i++) if ((cpu->cc & (0x80 >> i)) == 0) flags[i] = '-';
    _Text(col,3 + count,flags,DBG_DATA,DBG_BACKGROUND);
    const char *state = (cpu->lines & CPU_LINE_HALT) ? "halted" : (cpu->wait == CPU_WAIT_SYNC) ? "SYNC" :
                        (cpu->wait == CPU_WAIT_CWAI) ? "CWAI" : "";
    _Text(col,4 + count,state,DBG_HIGHLIGHT,DBG_BACKGROUND);
    if (cpu->lines & CPU_LINE_NMI) _Text(col + 7,4 + count,"N",DBG_HIGHLIGHT,DBG_BACKGROUND);
    if (cpu->lines & CPU_LINE_FIRQ) _Text(col + 8,4 + count,"F",DBG_HIGHLIGHT,DBG_BACKGROUND);
    if (cpu->lines & CPU_LINE_IRQ) _Text(col + 9,4 + count,"I",DBG_HIGHLIGHT,DBG_BACKGROUND);
}

/**
 * @brief      The memory dump.
 */
static void _Memory(int top) {
    for (int row = 0;row < MEMORY_LINES;row++) {
        uint32_t a = dbg.dataAddress + row * 16;
        if (dbg.physical) _Hex(0,top + row,a & 0xFFFFF,5,DBG_HIGHLIGHT); else _Hex(1,top + row,a & 0xFFFF,4,DBG_ADDRESS);
        for (int col = 0;col < 16;col++) {
            uint8_t *p = dbg.physical ? (*dbg.machine->physical)((a + col) & 0xFFFFF) :
                                        (*dbg.machine->pointer)(dbg.cpu,(uint16_t)(a + col));
            if (p != NULL) _Hex(6 + col * 3,top + row,*p,2,DBG_DATA);
            else _Text(6 + col * 3,top + row,"--",DBG_DATA,DBG_BACKGROUND);         // I/O, or nothing there.
            char text[2] = { (char)((p != NULL && *p >= 0x20 && *p < 0x7F) ? *p : '.'),'\0' };
            _Text(55 + col,top + row,text,DBG_DATA,DBG_BACKGROUND);
        }
    }
}

/**
 * @brief      A line about the machine : names and values in turn, with a tab before each change. The spaces between them, that
 *             put them in columns, are in it.
 */
static void _Described(int row,char *text) {
    int col = 0,colour = DBG_ADDRESS;
    while (text != NULL) {
        char *tab = strchr(text,'\t');
        if (tab != NULL) *tab++ = '\0';
        _Text(col,row,text,colour,DBG_BACKGROUND);
        col += strlen(text);text = tab;
        colour = (colour == DBG_ADDRESS) ? DBG_DATA : DBG_ADDRESS;
    }
}

/**
 * @brief      Fill the grid with the debugger screen.
 */
void DBGDrawScreen(void) {
    char buffer[96];
    for (int row = 0;row < GRID_HEIGHT;row++) {
        for (int col = 0;col < GRID_WIDTH;col++) {
            dbgGrid[row][col].character = ' ';
            dbgGrid[row][col].colours = DBG_BACKGROUND;
        }
    }
    _Code();
    _Registers(0,40);
    if (dbg.machine->cpu[1] != NULL) _Registers(1,57);
    _Text(40,18,"Breakpoint",DBG_ADDRESS,DBG_BACKGROUND);
    if (dbg.breakpoint != NULL) _Hex(51,18,dbg.breakpointAddress,4,DBG_DATA); else _Text(51,18,"none",DBG_DATA,DBG_BACKGROUND);
    for (int line = 0;line < 2;line++) {
        (*dbg.machine->describe)(line,buffer,sizeof(buffer));
        _Described(21 + line,buffer);
    }
    _Memory(24);
    _Text(0,33,(dbg.machine->cpu[1] == NULL) ? "F1 reset 2 PC 3 all RAM 5 run 7 step 8 over 9 break" :
                "F1 reset 2 PC 3 physical 5 run 7 step 8 over 9 break 10 CPU",DBG_ADDRESS,DBG_BACKGROUND);
}
