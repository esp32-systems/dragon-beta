// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_disassembler.c
//      Purpose :   6809 disassembler.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      The addressing modes and lengths come from the emulator's own table (cpuModes[]), so
//      the disassembly decodes each instruction the way the emulator runs it. Mnemonics are
//      in lower case. 8 bit values and addresses have 2 hex digits, 16 bit ones 4, so direct
//      ($12) and extended ($0012) look different without < or >. PC relative addresses are
//      shown as the address they reach, 4 digits.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "cpu_module.h"
#include "cpu_module_local.h"
#include "cpu_disassembler.h"

//
//      Mnemonics, [page][opcode]. NULL is not used (cpuModes[] has it as CPU_AM_ILL).
//
#define ROW(a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p) a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p
#define UNARY(s) ROW("NEG"s,0,0,"COM"s,"LSR"s,0,"ROR"s,"ASR"s,"ASL"s,"ROL"s,"DEC"s,0,"INC"s,"TST"s,0,"CLR"s)
#define MEMORY   ROW("NEG",0,0,"COM","LSR",0,"ROR","ASR","ASL","ROL","DEC",0,"INC","TST","JMP","CLR")
#define ALU_A(x) ROW("SUBA","CMPA","SBCA","SUBD","ANDA","BITA","LDA",x?"STA":0,"EORA","ADCA","ORA","ADDA","CMPX",x?"JSR":"BSR","LDX",x?"STX":0)
#define ALU_B(x) ROW("SUBB","CMPB","SBCB","ADDD","ANDB","BITB","LDB",x?"STB":0,"EORB","ADCB","ORB","ADDB","LDD",x?"STD":0,"LDU",x?"STU":0)
#define EMPTY    ROW(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0)

static const char *page0[256] = {
    MEMORY,
    ROW(0,0,"NOP","SYNC",0,0,"LBRA","LBSR",0,"DAA","ORCC",0,"ANDCC","SEX","EXG","TFR"),
    ROW("BRA","BRN","BHI","BLS","BCC","BCS","BNE","BEQ","BVC","BVS","BPL","BMI","BGE","BLT","BGT","BLE"),
    ROW("LEAX","LEAY","LEAS","LEAU","PSHS","PULS","PSHU","PULU",0,"RTS","ABX","RTI","CWAI","MUL",0,"SWI"),
    UNARY("A"),UNARY("B"),MEMORY,MEMORY,
    ALU_A(0),ALU_A(1),ALU_A(1),ALU_A(1),
    ALU_B(0),ALU_B(1),ALU_B(1),ALU_B(1)
};

#define P10_Y(x) ROW(0,0,0,"CMPD",0,0,0,0,0,0,0,0,"CMPY",0,"LDY",x?"STY":0)
#define P10_S(x) ROW(0,0,0,0,0,0,0,0,0,0,0,0,0,0,"LDS",x?"STS":0)

static const char *page10[256] = {
    EMPTY,EMPTY,
    ROW(0,"LBRN","LBHI","LBLS","LBCC","LBCS","LBNE","LBEQ","LBVC","LBVS","LBPL","LBMI","LBGE","LBLT","LBGT","LBLE"),
    ROW(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,"SWI2"),
    EMPTY,EMPTY,EMPTY,EMPTY,
    P10_Y(0),P10_Y(1),P10_Y(1),P10_Y(1),
    P10_S(0),P10_S(1),P10_S(1),P10_S(1)
};

#define P11 ROW(0,0,0,"CMPU",0,0,0,0,0,0,0,0,"CMPS",0,0,0)

static const char *page11[256] = {
    EMPTY,EMPTY,EMPTY,
    ROW(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,"SWI3"),
    EMPTY,EMPTY,EMPTY,EMPTY,
    P11,P11,P11,P11,
    EMPTY,EMPTY,EMPTY,EMPTY
};

static const char **mnemonics[3] = { page0,page10,page11 };

static const char *interRegister[16] = {                                            // TFR, EXG
    "D","X","Y","U","S","PC","?","?","A","B","CC","DP","?","?","?","?"
};
static const char *indexRegister[4] = { "X","Y","U","S" };

static uint16_t pointer;                                                            // Next byte to read,
static CPUPEEKFUNCTION peek;                                                        // and what reads it.

/**
 * @brief      The next byte of the instruction.
 */
static uint8_t _Byte(void) {
    return (*peek)(pointer++);
}

/**
 * @brief      The next two bytes, high first.
 */
static uint16_t _Word(void) {
    uint16_t high = _Byte();
    return (high << 8) | _Byte();
}

/**
 * @brief      Decode an indexed post byte (and its offset bytes), as the emulator does.
 *
 * @param      out   Where to write the operand
 */
static void _Indexed(char *out) {
    uint8_t pb = _Byte();
    const char *r = indexRegister[(pb >> 5) & 3];
    if ((pb & 0x80) == 0) {                                                         // 5 bit offset
        sprintf(out,"%d,%s",((pb & 0x1F) ^ 0x10) - 0x10,r);
        return;
    }
    char body[24];
    int low = pb & 0x1F;
    bool indirect = (pb & 0x10) != 0;
    switch (low) {
        case 0x00: case 0x10:   sprintf(body,",%s+",r);break;
        case 0x01: case 0x11:   sprintf(body,",%s++",r);break;
        case 0x02: case 0x12:   sprintf(body,",-%s",r);break;
        case 0x03: case 0x13:   sprintf(body,",--%s",r);break;
        case 0x04: case 0x14:   sprintf(body,",%s",r);break;
        case 0x05: case 0x15:   sprintf(body,"B,%s",r);break;
        case 0x06: case 0x16:   sprintf(body,"A,%s",r);break;
        case 0x08: case 0x18: {
            int n = (int8_t)_Byte();
            sprintf(body,"%s$%02X,%s",n < 0 ? "-" : "",n < 0 ? -n : n,r);break;
        }
        case 0x09: case 0x19:   sprintf(body,"$%04X,%s",_Word(),r);break;
        case 0x0B: case 0x1B:   sprintf(body,"D,%s",r);break;
        case 0x0C: case 0x1C: {                                                     // n8,PC : shown as the address
            int n = (int8_t)_Byte();
            sprintf(body,"$%04X,PCR",(uint16_t)(pointer + n));break;
        }
        case 0x0D: case 0x1D: {
            uint16_t n = _Word();
            sprintf(body,"$%04X,PCR",(uint16_t)(pointer + n));break;
        }
        case 0x1F:              sprintf(body,"$%04X",_Word());break;                 // [n16]
        default:                sprintf(body,"?$%02X",pb);indirect = false;break;   // Undefined
    }
    if (indirect) sprintf(out,"[%s]",body); else strcpy(out,body);
}

/**
 * @brief      A register list for PSHS etc. : the other stack is called U or S.
 */
static void _RegisterList(char *out,uint8_t pb,bool userStack) {
    static const char *names[8] = { "CC","A","B","DP","X","Y",NULL,"PC" };
    out[0] = '\0';
    for (int i = 0;i < 8;i++) {
        if (pb & (1 << i)) {
            if (out[0] != '\0') strcat(out,",");
            strcat(out,(i == 6) ? (userStack ? "S" : "U") : names[i]);
        }
    }
}

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param      buffer   Where to write it (at least 32 characters)
 * @param[in]  reader   Reads a byte of the CPU's memory (with no side effects)
 *
 * @return     Its length in bytes.
 */
int CPUDisassemble(uint16_t address,char *buffer,CPUPEEKFUNCTION reader) {
    peek = reader;
    pointer = address;
    int op = _Byte(),page = 0;
    if ((op & 0xFE) == 0x10) {                                                      // Prefix
        page = op - 0x0F;
        op = _Byte();
    }
    int mode = cpuModes[page][op];
    const char *name = mnemonics[page][op];
    if (mode == CPU_AM_ILL || name == NULL) {
        if (page == 0) sprintf(buffer,"fcb   $%02X",op);
        else sprintf(buffer,"fcb   $%02X,$%02X",page + 0x0F,op);
        return (uint16_t)(pointer - address);
    }

    char operand[40];
    operand[0] = '\0';
    bool done = true;
    if (page == 0 && ((op >= 0x20 && op < 0x30) || op == 0x8D)) {                   // Short branches
        int n = (int8_t)_Byte();
        sprintf(operand,"$%04X",(uint16_t)(pointer + n));
    } else if ((page == 0 && (op == 0x16 || op == 0x17)) || (page == 1 && op >= 0x21 && op < 0x30)) {
        uint16_t n = _Word();                                                        // Long branches
        sprintf(operand,"$%04X",(uint16_t)(pointer + n));
    } else if (page == 0 && (op == 0x1E || op == 0x1F)) {
        uint8_t pb = _Byte();                                                        // Register pairs
        sprintf(operand,"%s,%s",interRegister[pb >> 4],interRegister[pb & 15]);
    } else if (page == 0 && op >= 0x34 && op < 0x38) {                              // PSHS PULS PSHU PULU
        _RegisterList(operand,_Byte(),op >= 0x36);
    } else {
        done = false;
    }

    if (!done) {
        char *p = operand;
        switch (mode) {
            case CPU_AM_IMM8:   sprintf(p,"#$%02X",_Byte());break;
            case CPU_AM_IMM16:  sprintf(p,"#$%04X",_Word());break;
            case CPU_AM_DIR:    sprintf(p,"$%02X",_Byte());break;
            case CPU_AM_EXT:    sprintf(p,"$%04X",_Word());break;
            case CPU_AM_IDX:    _Indexed(p);break;
            default:            break;
        }
    }
    char lower[8];                                                                  // Mnemonic in lower case.
    int i = 0;
    for (;name[i] != '\0';i++) lower[i] = tolower((unsigned char)name[i]);
    lower[i] = '\0';
    if (operand[0] == '\0') strcpy(buffer,lower);
    else sprintf(buffer,"%-6s%s",lower,operand);
    return (uint16_t)(pointer - address);
}
