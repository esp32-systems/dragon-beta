// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Host tests for the 6809 core :
//                      run <hex>           a self checking program (func.asm)
//                      cycles <hex> <lst>  each instruction's cycles against lwasm's listing,
//                                          and that it uses the bus no more than it says
//                      lines               halt, SYNC, NMI, CPUBreak(), and two CPUs at once
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "cpu_module.h"

static uint8_t memory[2][0x10000];                                                  // Each CPU's memory.
static CPU6809STATE cpus[2];
static int accesses;                                                                // Bytes read and written.

/**
 * @brief      Writes to page $FF : the interrupt lines of the CPU that wrote.
 */
static void _IOWrite(CPU6809STATE *cpu,uint16_t address,uint8_t data) {
    ((uint8_t *)cpu->memory)[address] = data;
    if (address == 0xFF10) CPUSetIRQ(cpu,data != 0);
    if (address == 0xFF11) CPUSetFIRQ(cpu,data != 0);
    if (address == 0xFF12) CPUNMI(cpu);
    if (address == 0xFF13) CPUSetHalt(cpu,data != 0);
    if (address == 0xFF14) CPUBreak(cpu);
}

#define CPU_READ(cpu,a)     (accesses++,((uint8_t *)(cpu)->memory)[a])
#define CPU_WRITE(cpu,a,d)  { accesses++;if (((a) & 0xFF00) == 0xFF00) _IOWrite(cpu,a,d); else ((uint8_t *)(cpu)->memory)[a] = (d); }
#include "cpu_execute.h"

/**
 * @brief      n hex digits at p.
 */
static int _Hex(const char *p,int n) {
    char b[9];
    memcpy(b,p,n);b[n] = 0;
    return (int)strtol(b,NULL,16);
}

/**
 * @brief      Load an Intel hex file into the first CPU's memory.
 */
static void _LoadHex(const char *fileName) {
    FILE *f = fopen(fileName,"r");
    char line[600];
    if (f == NULL) { perror(fileName);exit(2); }
    while (fgets(line,sizeof line,f)) {
        if (line[0] != ':' || _Hex(line+7,2) != 0) continue;
        int n = _Hex(line+1,2),address = _Hex(line+3,4);
        for (int i = 0;i < n;i++) memory[0][(address+i) & 0xFFFF] = _Hex(line+9+i*2,2);
    }
    fclose(f);
}

/**
 * @brief      Run a self checking program until it says it has passed or failed.
 */
static int _Run(const char *hexFile) {
    CPU6809STATE *cpu = &cpus[0];
    _LoadHex(hexFile);
    CPUReset(cpu);
    long total = 0;
    while (memory[0][0xFF01] == 0 && total < 100000000) total += CPUExecute(cpu,100);
    bool ok = memory[0][0xFF01] == 1;
    printf("%s  test %d, %ld cycles, pc=%04x a=%02x b=%02x x=%04x y=%04x u=%04x s=%04x cc=%02x\n",ok ? "PASS" : "FAIL",
           memory[0][0xFF02],total,cpu->pc,cpu->a,cpu->b,cpu->x,cpu->y,cpu->u,cpu->s,cpu->cc);
    return ok ? 0 : 1;
}

/**
 * @brief      Check each instruction in a listing : its cycles, and its accesses.
 */
static int _Cycles(const char *hexFile,const char *listFile) {
    static uint8_t image[0x10000];
    CPU6809STATE *cpu = &cpus[0];
    _LoadHex(hexFile);
    memcpy(image,memory[0],sizeof image);
    int checked = 0,bad = 0;
    FILE *f = fopen(listFile,"r");
    char line[600];
    if (f == NULL) { perror(listFile);return 2; }
    while (fgets(line,sizeof line,f)) {
        unsigned address;
        char *p = strstr(line,"):");
        if (p == NULL || sscanf(line,"%4x",&address) != 1 || line[4] != ' ') continue;
        if ((p = strchr(p,'[')) == NULL || strchr(line,'?') != NULL) continue;      // (? : it depends.)
        int expect = atoi(p+1);
        memcpy(memory[0],image,sizeof image);
        memset(memory[0]+0x7000,0x01,0x3000);
        memset(cpu,0,sizeof *cpu);
        cpu->memory = memory[0];
        cpu->x = cpu->y = 0x8000;cpu->u = 0x9000;cpu->s = 0xA000;cpu->b = 2;
        cpu->pc = address;cpu->cc = 0xD0;
        accesses = 0;
        int got = CPUExecute(cpu,1),bus = got - (int)cpu->deadCycles;
        checked++;
        if (got != expect || accesses > bus || cpu->undefinedCount != 0) {
            bad++;
            printf("%d (not %d), %d not dead, %d accesses : %s",got,expect,bus,accesses,line);
        }
    }
    fclose(f);
    printf("cycles : %d checked, %d wrong\n",checked,bad);
    return (bad != 0 || checked == 0) ? 1 : 0;
}

static int failures;

#define CHECK(x) { if (!(x)) { failures++;printf("line %d : %s\n",__LINE__,#x); } }

/**
 * @brief      A CPU with a program at $1000, ready to run it.
 */
static CPU6809STATE *_Start(int n,const uint8_t *program,int size) {
    CPU6809STATE *cpu = &cpus[n];
    memset(memory[n],0,0x10000);
    memset(cpu,0,sizeof *cpu);
    cpu->memory = memory[n];
    memcpy(memory[n]+0x1000,program,size);
    memory[n][0xFFFC] = 0x20;                                                       // NMI goes to $2000,
    memory[n][0xFFF6] = 0x30;                                                       // FIRQ to $3000,
    memory[n][0xFFFE] = 0x10;                                                       // and reset to $1000.
    CPUReset(cpu);
    return cpu;
}

#define START(n,...) _Start(n,(const uint8_t[]){ __VA_ARGS__ },sizeof((const uint8_t[]){ __VA_ARGS__ }))

/**
 * @brief      The lines from outside, and two CPUs.
 */
static int _Lines(void) {
    CPU6809STATE *cpu = START(0,0x5C,0x20,0xFD);                                    // INCB ; BRA back : 5 cycles, 1 dead.
    CHECK(CPUExecute(cpu,50) == 50);
    CHECK(cpu->b == 10 && cpu->deadCycles == 10 && cpu->totalCycles == 50);
    CPUSetHalt(cpu,true);                                                           // Halted : time passes, nothing is done,
    accesses = 0;
    CHECK(CPUExecute(cpu,50) == 50);
    CHECK(cpu->b == 10 && accesses == 0 && cpu->deadCycles == 60 && cpu->idleCycles == 50);
    CPUNMI(cpu);                                                                    // and an NMI before S is loaded is lost.
    CPUSetHalt(cpu,false);
    CHECK(CPUExecute(cpu,50) == 50 && cpu->b == 20);

    cpu = START(0,0x10,0xCE,0x80,0x00,0x20,0xFE);                                   // LDS #$8000 ; BRA itself.
    CPUExecute(cpu,4);
    CPUSetHalt(cpu,true);
    CPUNMI(cpu);                                                                    // An NMI while halted is kept :
    CPUExecute(cpu,50);
    CHECK(cpu->pc == 0x1004 && cpu->s == 0x8000);
    CPUSetHalt(cpu,false);
    CPUExecute(cpu,1);                                                              // it is taken on release.
    CHECK(cpu->s == 0x8000-12 && (cpu->pc & 0xF000) == 0x2000);

    cpu = START(0,0x13,0x5C,0x20,0xFC);                                             // SYNC ; INCB ; BRA back, interrupts masked.
    CHECK(CPUExecute(cpu,100) == 100);
    CHECK(cpu->wait == CPU_WAIT_SYNC && cpu->b == 0 && cpu->idleCycles == 98);
    for (int i = 1;i <= 5;i++) {                                                    // Each FIRQ lets it round once.
        CPUSetFIRQ(cpu,true);
        CPUExecute(cpu,1);
        CPUSetFIRQ(cpu,false);
        CPUExecute(cpu,56);
        CHECK(cpu->b == i && cpu->wait == CPU_WAIT_SYNC);
    }

    cpu = START(0,0x7C,0xFF,0x14,0x5C,0x20,0xFE);                                   // INC $FF14 (CPUBreak) ; INCB ; BRA itself.
    CHECK(CPUExecute(cpu,1000) == 7 && cpu->b == 0);
    CHECK(CPUExecute(cpu,2) == 2 && cpu->b == 1);

    cpu = START(0,0x7C,0xFF,0x13,0x5C,0x20,0xFE);                                   // INC $FF13 : a CPU halts itself,
    CHECK(CPUExecute(cpu,100) == 100 && cpu->b == 1 && cpu->idleCycles == 91);       // after one more instruction.

    cpu = START(0,0x8E,0x40,0x00,0xA7,0x80,0x4C,0x20,0xFB);                         // LDX #$4000 ; STA ,X+ ; INCA ; BRA back,
    CPU6809STATE *other = START(1,0xCE,0x50,0x00,0xE7,0xC0,0x5A,0x20,0xFB);         // and the same for U, B, DECB.
    for (int i = 0;i < 1000;i++) { CPUExecute(cpu,1);CPUExecute(other,1); }         // An instruction each.
    CHECK(cpu->x - 0x4000 == 333 && other->u - 0x5000 == 333);
    for (int i = 0;i < 333;i++) CHECK(memory[0][0x4000+i] == (uint8_t)i && memory[1][0x5000+i] == (uint8_t)-i);
    CHECK(cpu->u == 0 && other->x == 0);
    printf("lines : %s\n",failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}

int main(int argc,char *argv[]) {
    cpus[0].memory = memory[0];cpus[1].memory = memory[1];
    if (argc == 3 && strcmp(argv[1],"run") == 0) return _Run(argv[2]);
    if (argc == 4 && strcmp(argv[1],"cycles") == 0) return _Cycles(argv[2],argv[3]);
    if (argc == 2 && strcmp(argv[1],"lines") == 0) return _Lines();
    return 2;
}
