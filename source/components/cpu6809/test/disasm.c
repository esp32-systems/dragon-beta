// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disasm.c
//      Purpose :   Host tool for checking the disassembler : loads a hex file, then for each
//                  hex address on stdin prints "address length text". Used by disasm.py.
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
#include "cpu_disassembler.h"

static uint8_t mem[65536];
static int hex(const char *p,int n) { char b[9]; memcpy(b,p,n); b[n] = 0; return (int)strtol(b,NULL,16); }

static uint8_t _Peek(uint16_t address) { return mem[address]; }

static void loadHex(const char *fn) {
    FILE *f = fopen(fn,"r"); char line[600];
    if (!f) { perror(fn); exit(2); }
    while (fgets(line,sizeof line,f)) {
        if (line[0] != ':') continue;
        int n = hex(line+1,2),addr = hex(line+3,4),type = hex(line+7,2);
        if (type != 0) continue;
        for (int i = 0;i < n;i++) mem[(addr+i) & 0xFFFF] = hex(line+9+i*2,2);
    }
    fclose(f);
}

int main(int argc,char *argv[]) {
    if (argc != 2) { fprintf(stderr,"disasm <file.hex> < addresses\n"); return 2; }
    loadHex(argv[1]);
    unsigned address;
    char buffer[64];
    while (scanf("%x",&address) == 1) {
        int size = CPUDisassemble((uint16_t)address,buffer,_Peek);
        printf("%04X %d %s\n",address,size,buffer);
    }
    return 0;
}
