// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_execute.h
//      Purpose :   6809 CPU emulation core.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This is the emulator itself. It is included by ONE C file of the application, after
//      defining how memory is read and written, so the accesses are compiled inline :
//
//          #define CPU_READ(cpu,address)       ...     (address is uint16_t, gives uint8_t)
//          #define CPU_WRITE(cpu,address,data) ...     (address is uint16_t, data is uint8_t)
//          #include "cpu_execute.h"
//
//      cpu is the CPU6809STATE of the CPU that is running : cpu->memory is the application's,
//      to say which memory this CPU sees. The registers in it are out of date while
//      CPUExecute() runs (they are in locals), so the macros must not use those. They may
//      call CPUSetIRQ() etc., for either CPU. They are compiled among CPUExecute()'s locals,
//      so a variable they use must not have a short name such as a, x, m or op.
//
//      Optionally, CPU_FETCH(cpu,address) reads the bytes of the instructions themselves (the
//      opcodes and operands). It defaults to CPU_READ. If code never runs from I/O, it can
//      be a plain read of memory, which saves the I/O test on every instruction byte.
//
//      This defines CPUReset() and CPUExecute(), declared in cpu_module.h, which any file
//      can call.
//
//      Each instruction is done at once, then its cycles counted. cpu->deadCycles counts
//      those in which it does not use the bus (AVMA is low), which another CPU can have.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "cpu_module.h"
#include "cpu_module_local.h"

#ifndef CPU_READ
#error "Define CPU_READ(cpu,address) before including cpu_execute.h"
#endif
#ifndef CPU_WRITE
#error "Define CPU_WRITE(cpu,address,data) before including cpu_execute.h"
#endif
#ifndef CPU_FETCH
#define CPU_FETCH(cpu,address)  CPU_READ(cpu,address)
#endif
#ifndef CPU_READ_AT
#define CPU_READ_AT(cpu,address,next) CPU_READ(cpu,address)                          // An operand, and where the next instruction is
#endif

//
//      16 bit accesses, high byte first (as functions so the order of access is defined)
//
static inline __attribute__((always_inline)) uint32_t _CPURead16(CPU6809STATE *cpu,uint16_t addr) {
    uint32_t high = CPU_READ(cpu,addr);
    return (high << 8) | CPU_READ(cpu,(uint16_t)(addr+1));
}

static inline __attribute__((always_inline)) uint32_t _CPUFetch16(CPU6809STATE *cpu,uint16_t addr) {
    uint32_t high = CPU_FETCH(cpu,addr);
    return (high << 8) | CPU_FETCH(cpu,(uint16_t)(addr+1));
}

static inline __attribute__((always_inline)) void _CPUWrite16(CPU6809STATE *cpu,uint16_t addr,uint32_t data) {
    CPU_WRITE(cpu,addr,(uint8_t)(data >> 8));
    CPU_WRITE(cpu,(uint16_t)(addr+1),(uint8_t)data);
}

/**
 * @brief      Reset the CPU : DP zero, interrupts masked, NMI disarmed, the PC from the vector
 *             at $FFFE. The other registers, and the lines from outside, are unchanged.
 *
 * @param      cpu  The CPU
 */
void CPUReset(CPU6809STATE *cpu) {
    cpu->dp = 0;
    cpu->cc = CPU_CC_I | CPU_CC_F;
    cpu->wait = CPU_WAIT_NONE;
    cpu->nmiArmed = false;
    cpu->lines &= ~(CPU_LINE_NMI | CPU_LINE_BREAK);
    cpu->totalCycles = 0;
    cpu->deadCycles = 0;
    cpu->idleCycles = 0;
    cpu->undefinedCount = 0;
    cpu->pc = _CPURead16(cpu,0xFFFE);
}

//
//      Memory
//
#define RD(ad)          ((uint32_t)CPU_READ_AT(cpu,(uint16_t)(ad),pc))
#define WR(ad,d)        CPU_WRITE(cpu,(uint16_t)(ad),(uint8_t)(d))
#define RD16(ad)        _CPURead16(cpu,(uint16_t)(ad))
#define WR16(ad,d)      _CPUWrite16(cpu,(uint16_t)(ad),(d))
#define FETCH(ad)       ((uint32_t)CPU_FETCH(cpu,(uint16_t)(ad)))                  // Instruction bytes
#define FETCH16(ad)     _CPUFetch16(cpu,(uint16_t)(ad))

//
//      The D register
//
#define REGD            (((uint32_t)a << 8) | b)
#define SETD(n)         { uint32_t _n = (n); a = (_n >> 8) & 0xFF; b = _n & 0xFF; }

//
//      Time : a cost is the cycles in the low byte, how many are dead in the high byte.
//
#define COST(c)         { uint32_t _c = (c); cycles -= _c & 0xFF; dead += _c >> 8; }
#define CYCLES(n,d)     { dead += (d); cycles -= (n); }                            // (Either may be cycles itself.)

//
//      Flags are held separately and the CC register made when needed. N is bit 7 of fN,
//      Z is set if fZ is zero, V is bit 7 of fV, C is fC (0 or 1), H is bit 4 of fH.
//      ccEFI holds the E, F and I bits.
//
#define GETCC()         (ccEFI | ((fH & 0x10) << 1) | ((fN & 0x80) >> 4) | ((fZ == 0) << 2) | ((fV & 0x80) >> 6) | fC)
#define SETCC(n)        { uint32_t _c = (n); ccEFI = _c & 0xD0; fH = (_c >> 1) & 0x10; fN = (_c << 4) & 0x80; \
                          fZ = !(_c & 4); fV = (_c << 6) & 0x80; fC = _c & 1; }

#define FLAGN           ((fN >> 7) & 1)
#define FLAGZ           (fZ == 0)
#define FLAGV           ((fV >> 7) & 1)

#define LOGIC8(n)       { fN = fZ = (n) & 0xFF; fV = 0; }
#define LOGIC16(n)      { fZ = (n) & 0xFFFF; fN = fZ >> 8; fV = 0; }
#define ADD8(r,n,cin)   { uint32_t _r = (r),_m = (n),_t = _r+_m+(cin); fH = _r^_m^_t; fN = fZ = _t & 0xFF; \
                          fV = (_r^_t) & (_m^_t); fC = _t >> 8; r = _t & 0xFF; }
#define SUB8(r,n,cin)   { uint32_t _r = (r),_m = (n),_t = _r-_m-(cin); fN = fZ = _t & 0xFF; \
                          fV = (_r^_m) & (_r^_t); fC = (_t >> 8) & 1; r = _t & 0xFF; }
#define CMP8(r,n)       { uint32_t _r = (r),_m = (n),_t = _r-_m; fN = fZ = _t & 0xFF; \
                          fV = (_r^_m) & (_r^_t); fC = (_t >> 8) & 1; }
#define ADD16(r,n,cin)  { uint32_t _r = (r),_m = (n),_t = _r+_m+(cin); fZ = _t & 0xFFFF; fN = _t >> 8; \
                          fV = ((_r^_t) & (_m^_t)) >> 8; fC = _t >> 16; r = _t & 0xFFFF; }
#define SUB16(r,n,cin)  { uint32_t _r = (r),_m = (n),_t = _r-_m-(cin); fZ = _t & 0xFFFF; fN = _t >> 8; \
                          fV = ((_r^_m) & (_r^_t)) >> 8; fC = (_t >> 16) & 1; r = _t & 0xFFFF; }
#define CMP16(r,n)      { uint32_t _r = (r),_m = (n),_t = _r-_m; fZ = _t & 0xFFFF; fN = _t >> 8; \
                          fV = ((_r^_m) & (_r^_t)) >> 8; fC = (_t >> 16) & 1; }

//
//      The single operand instructions, selected by the low 4 bits of the opcode : NEG COM
//      LSR ROR ASR ASL ROL DEC INC TST CLR. n is a uint32_t variable.
//
#define UNARY8(n) switch (op & 0x0F) {                                                                  \
    case 0x0:   tmp = 0-n; fV = n & tmp; fC = (tmp >> 8) & 1; n = tmp & 0xFF; fN = fZ = n; break;       \
    case 0x3:   n = ~n & 0xFF; fN = fZ = n; fV = 0; fC = 1; break;                                      \
    case 0x4:   fC = n & 1; n = n >> 1; fN = 0; fZ = n; break;                                          \
    case 0x6:   tmp = fC; fC = n & 1; n = (n >> 1) | (tmp << 7); fN = fZ = n; break;                    \
    case 0x7:   fC = n & 1; n = (n >> 1) | (n & 0x80); fN = fZ = n; break;                              \
    case 0x8:   fC = n >> 7; tmp = (n << 1) & 0xFF; fV = n ^ tmp; n = tmp; fN = fZ = n; break;          \
    case 0x9:   tmp = ((n << 1) | fC) & 0xFF; fC = n >> 7; fV = n ^ tmp; n = tmp; fN = fZ = n; break;   \
    case 0xA:   fV = (n == 0x80) ? 0x80 : 0; n = (n-1) & 0xFF; fN = fZ = n; break;                      \
    case 0xC:   fV = (n == 0x7F) ? 0x80 : 0; n = (n+1) & 0xFF; fN = fZ = n; break;                      \
    case 0xD:   fN = fZ = n; fV = 0; break;                                                             \
    case 0xF:   n = 0; fN = fZ = fV = fC = 0; break;                                                    \
}

//
//      Stacks
//
#define PUSH8(sp,n)     { sp = (sp - 1) & 0xFFFF; WR(sp,(n)); }
#define PUSH16(sp,n)    { sp = (sp - 2) & 0xFFFF; WR16(sp,(n)); }
#define PULL8(sp,r)     { r = RD(sp); sp = (sp + 1) & 0xFFFF; }
#define PULL16(sp,r)    { r = RD16(sp); sp = (sp + 2) & 0xFFFF; }

#define PUSHALL()       { PUSH16(s,pc); PUSH16(s,u); PUSH16(s,y); PUSH16(s,x); PUSH8(s,dp);                 \
                          PUSH8(s,b); PUSH8(s,a); PUSH8(s,GETCC()); }

#define PUSHREGS(sp,other) {                                                                            \
    uint32_t _pb = FETCH(ea);                                                                           \
    if (_pb & 0x80) { PUSH16(sp,pc); cycles -= 2; }                                                     \
    if (_pb & 0x40) { PUSH16(sp,other); cycles -= 2; }                                                  \
    if (_pb & 0x20) { PUSH16(sp,y); cycles -= 2; }                                                      \
    if (_pb & 0x10) { PUSH16(sp,x); cycles -= 2; }                                                      \
    if (_pb & 0x08) { PUSH8(sp,dp); cycles--; }                                                         \
    if (_pb & 0x04) { PUSH8(sp,b); cycles--; }                                                          \
    if (_pb & 0x02) { PUSH8(sp,a); cycles--; }                                                          \
    if (_pb & 0x01) { PUSH8(sp,GETCC()); cycles--; }                                                    \
}

#define PULLREGS(sp,other) {                                                                            \
    uint32_t _pb = FETCH(ea);                                                                           \
    if (_pb & 0x01) { PULL8(sp,tmp); SETCC(tmp); cycles--; }                                            \
    if (_pb & 0x02) { PULL8(sp,a); cycles--; }                                                          \
    if (_pb & 0x04) { PULL8(sp,b); cycles--; }                                                          \
    if (_pb & 0x08) { PULL8(sp,dp); cycles--; }                                                         \
    if (_pb & 0x10) { PULL16(sp,x); cycles -= 2; }                                                      \
    if (_pb & 0x20) { PULL16(sp,y); cycles -= 2; }                                                      \
    if (_pb & 0x40) { PULL16(sp,other); cycles -= 2; }                                                  \
    if (_pb & 0x80) { PULL16(sp,pc); cycles -= 2; }                                                     \
}

//
//      Register access for TFR and EXG, always 16 bits. A and B are read with $FF above them,
//      CC and DP with themselves (but with $FF in an EXG which has a 16 bit register first). A
//      8 bit register takes the low byte. Codes with no register read as $FFFF. (As MAME
//      has them.)
//
#define XGETREG(r,code,high) switch (code) {                                                            \
    case 0:     r = REGD; break;                                                                        \
    case 1:     r = x; break;                                                                           \
    case 2:     r = y; break;                                                                           \
    case 3:     r = u; break;                                                                           \
    case 4:     r = s; break;                                                                           \
    case 5:     r = pc & 0xFFFF; break;                                                                 \
    case 8:     r = 0xFF00 | a; break;                                                                  \
    case 9:     r = 0xFF00 | b; break;                                                                  \
    case 10:    r = GETCC(); r |= (high) ? 0xFF00 : r << 8; break;                                      \
    case 11:    r = dp | ((high) ? 0xFF00 : dp << 8); break;                                            \
    default:    r = 0xFFFF; break;                                                                      \
}

#define XSETREG(code,n) switch (code) {                                                                 \
    case 0:     SETD(n); break;                                                                         \
    case 1:     x = (n) & 0xFFFF; break;                                                                \
    case 2:     y = (n) & 0xFFFF; break;                                                                \
    case 3:     u = (n) & 0xFFFF; break;                                                                \
    case 4:     s = (n) & 0xFFFF; break;                                                                \
    case 5:     pc = (n); break;                                                                        \
    case 8:     a = (n) & 0xFF; break;                                                                  \
    case 9:     b = (n) & 0xFF; break;                                                                  \
    case 10:    SETCC((n) & 0xFF); break;                                                               \
    case 11:    dp = (n) & 0xFF; break;                                                                 \
    default:    break;                                                                                  \
}

/**
 * @brief      Run a CPU. Instructions are run until at least the given number of cycles have
 *             passed (an instruction is never split), or CPUBreak() is called. The lines are
 *             checked before each instruction.
 *
 * @param      cpu     The CPU
 * @param[in]  cycles  Cycles to run.
 *
 * @return     The cycles actually run, which may be a few more than asked for. All of them
 *             if the CPU is halted, or waiting after CWAI or SYNC.
 */
int KEEPINRAM(CPUExecute)(CPU6809STATE *cpu,int cycles) {
    int requested = cycles;
    uint32_t dead = 0;                                                              // Cycles not using the bus.

    //
    //      The registers are held in 32 bit locals, so the compiler does not have to narrow them
    //      after every operation. The 8 bit ones always hold 0-$FF, the 16 bit ones 0-$FFFF,
    //      except pc and ea, which can have bits above 16 : they are only used as addresses
    //      (which RD() etc. cut to 16 bits) or masked where they are used as values.
    //
    uint32_t a = cpu->a,b = cpu->b,dp = cpu->dp;                                    // Registers into locals.
    uint32_t x = cpu->x,y = cpu->y,u = cpu->u,s = cpu->s,pc = cpu->pc;
    uint32_t ccEFI,fN,fZ,fV,fC,fH;
    SETCC(cpu->cc);
    uint32_t wait = cpu->wait;
    cpu->isInside = true;

    uint32_t op,page,tmp,m;
    uint32_t ea = 0,offset;

    while (cycles > 0) {

        uint32_t lines = cpu->lines;
        if ((lines | wait) != 0) {                                                  // Something to see to.
            if (lines & CPU_LINE_BREAK) {                                           // Asked to return.
                cpu->lines &= ~CPU_LINE_BREAK;
                break;
            }
            if ((lines & CPU_LINE_HALT) && cpu->oneMore) cpu->oneMore = false;
            else if (lines & CPU_LINE_HALT) {                                       // Halted : off the bus for the rest.
                cpu->idleCycles += cycles;
                CYCLES(cycles,cycles);
                break;
            }
            if (wait == CPU_WAIT_SYNC && (lines & CPU_LINES_INTERRUPT)) {           // Any interrupt line ends SYNC,
                wait = CPU_WAIT_NONE;                                               // masked or not.
                CYCLES(2,2);
            }
            uint32_t vector = 0;
            if (lines & CPU_LINE_NMI) {
                cpu->lines &= ~CPU_LINE_NMI;
                vector = 0xFFFC;
            } else if ((lines & CPU_LINE_FIRQ) && !(ccEFI & CPU_CC_F)) {
                vector = 0xFFF6;
            } else if ((lines & CPU_LINE_IRQ) && !(ccEFI & CPU_CC_I)) {
                vector = 0xFFF8;
            }
            if (vector != 0) {
                if (wait == CPU_WAIT_CWAI) {                                        // CWAI has stacked everything already.
                    CYCLES(4,2);
                } else if (vector == 0xFFF6) {                                      // FIRQ : CC and PC only.
                    ccEFI &= ~CPU_CC_E;
                    PUSH16(s,pc);PUSH8(s,GETCC());
                    CYCLES(10,3);
                } else {
                    ccEFI |= CPU_CC_E;PUSHALL();
                    CYCLES(19,3);
                }
                wait = CPU_WAIT_NONE;
                ccEFI |= (vector == 0xFFF8) ? CPU_CC_I : (CPU_CC_I | CPU_CC_F);
                pc = RD16(vector);
            }
            if (wait != CPU_WAIT_NONE) {                                            // Still waiting, so idle for the rest.
                cpu->idleCycles += cycles;
                CYCLES(cycles,cycles);
                break;
            }
        }

        op = FETCH(pc);pc++;                                                        // Opcode, and page.
        page = 0;
        if ((op & 0xFE) == 0x10) {
            page = op - 0x0F;
            op = FETCH(pc);pc++;
        }
        COST(cpuCosts[page][op]);
        cpu->remaining = cycles;                                                    // So a chip can know when it is used.

        switch (cpuModes[page][op]) {                                               // Work out the effective address.
            case CPU_AM_INH:
                break;
            case CPU_AM_IMM8:
                ea = pc;pc += 1;break;
            case CPU_AM_IMM16:
                ea = pc;pc += 2;break;
            case CPU_AM_DIR:
                ea = (dp << 8) | FETCH(pc);pc++;break;
            case CPU_AM_EXT:
                ea = FETCH16(pc);pc += 2;break;

            case CPU_AM_IDX: {
                uint32_t pb = FETCH(pc);pc++;
                COST(cpuIndexCosts[pb]);
                uint32_t rr = (pb >> 5) & 3;
                uint16_t r = (rr == 0) ? x : (rr == 1) ? y : (rr == 2) ? u : s;
                if ((pb & 0x80) == 0) {                                             // 5 bit offset
                    ea = r + ((pb & 0x1F) ^ 0x10) - 0x10;
                } else {
                    bool update = false;
                    switch (pb & 0x1F) {
                        case 0x00: case 0x10:   ea = r;r += 1;update = true;break;  // ,R+
                        case 0x01: case 0x11:   ea = r;r += 2;update = true;break;  // ,R++
                        case 0x02: case 0x12:   r -= 1;ea = r;update = true;break;  // ,-R
                        case 0x03: case 0x13:   r -= 2;ea = r;update = true;break;  // ,--R
                        case 0x04: case 0x14:   ea = r;break;                       // ,R
                        case 0x05: case 0x15:   ea = r + (int8_t)b;break;           // B,R
                        case 0x06: case 0x16:   ea = r + (int8_t)a;break;           // A,R
                        case 0x08: case 0x18:   ea = r + (int8_t)FETCH(pc);pc++;break; // n8,R
                        case 0x09: case 0x19:   ea = r + FETCH16(pc);pc += 2;break;    // n16,R
                        case 0x0B: case 0x1B:   ea = r + REGD;break;                // D,R
                        case 0x0C: case 0x1C:                                       // n8,PC
                            offset = (int8_t)FETCH(pc);pc++;ea = pc + offset;break;
                        case 0x0D: case 0x1D:                                       // n16,PC
                            offset = FETCH16(pc);pc += 2;ea = pc + offset;break;
                        case 0x1F:              ea = FETCH16(pc);pc += 2;break;     // [n]
                        default:                ea = 0;break;                       // Undefined
                    }
                    if (update) {
                        switch (rr) {
                            case 0: x = r;break;
                            case 1: y = r;break;
                            case 2: u = r;break;
                            case 3: s = r;break;
                        }
                    }
                    if (pb & 0x10) ea = RD16(ea);                                   // Indirect.
                }
                break;
            }

            default:
                goto undefined;
        }

        // *******************************************************************************************
        //
        //                                          Page 0
        //
        // *******************************************************************************************

        if (page == 0) {
            switch (op) {

                case 0x00 ... 0x0D: case 0x0F:                                      // Memory : single operand.
                case 0x60 ... 0x6D: case 0x6F:                                      // (CLR reads it first too.)
                case 0x70 ... 0x7D: case 0x7F:
                    m = RD(ea);UNARY8(m);
                    if ((op & 0x0F) != 0x0D) WR(ea,m);                              // TST does not write.
                    break;

                case 0x0E: case 0x6E: case 0x7E:                                    // JMP
                    pc = ea;break;

                case 0x12:                                                          // NOP
                    break;
                case 0x13:                                                          // SYNC
                    wait = CPU_WAIT_SYNC;break;
                case 0x16:                                                          // LBRA
                    pc += FETCH16(ea);break;
                case 0x17:                                                          // LBSR
                    offset = FETCH16(ea);PUSH16(s,pc);pc += offset;break;
                case 0x19: {                                                        // DAA
                    uint32_t correct = 0,lsn = a & 0x0F,msn = a & 0xF0;
                    if ((fH & 0x10) || lsn > 9) correct |= 0x06;
                    if (fC || msn > 0x90 || (msn > 0x80 && lsn > 9)) correct |= 0x60;
                    tmp = a + correct;fC |= (tmp >> 8) & 1;
                    a = tmp & 0xFF;fN = fZ = a;fV = ((fC << 7) ^ a) & 0x80;         // V is C xor bit 7 (measured).
                    break;
                }
                case 0x1A:                                                          // ORCC
                    tmp = GETCC() | FETCH(ea);SETCC(tmp);break;
                case 0x1C:                                                          // ANDCC
                    tmp = GETCC() & FETCH(ea);SETCC(tmp);break;
                case 0x1D:                                                          // SEX
                    a = (b & 0x80) ? 0xFF : 0;fZ = REGD;fN = a;break;
                case 0x1E: {                                                        // EXG
                    uint32_t pb = FETCH(ea),source,dest;
                    XGETREG(source,pb >> 4,(pb & 0x80) == 0);
                    XGETREG(dest,pb & 15,(pb & 0x80) == 0);
                    XSETREG(pb & 15,source);
                    XSETREG(pb >> 4,dest);
                    break;
                }
                case 0x1F: {                                                        // TFR
                    uint32_t pb = FETCH(ea),source;
                    XGETREG(source,pb >> 4,false);
                    XSETREG(pb & 15,source);
                    if ((pb & 15) == 4) cpu->nmiArmed = true;
                    break;
                }

                case 0x20 ... 0x2F:                                                 // Bcc
                    offset = (int8_t)FETCH(ea);goto branch;

                case 0x30:  x = ea & 0xFFFF;fZ = x;break;                           // LEAX
                case 0x31:  y = ea & 0xFFFF;fZ = y;break;                           // LEAY
                case 0x32:  s = ea & 0xFFFF;cpu->nmiArmed = true;break;             // LEAS
                case 0x33:  u = ea & 0xFFFF;break;                                  // LEAU
                case 0x34:  PUSHREGS(s,u);break;                                    // PSHS
                case 0x35:  PULLREGS(s,u);break;                                    // PULS
                case 0x36:  PUSHREGS(u,s);break;                                    // PSHU
                case 0x37:  PULLREGS(u,s);break;                                    // PULU
                case 0x39:  PULL16(s,pc);break;                                     // RTS
                case 0x3A:  x = (x + b) & 0xFFFF;break;                             // ABX

                case 0x3B:                                                          // RTI
                    PULL8(s,tmp);SETCC(tmp);
                    if (ccEFI & CPU_CC_E) {
                        CYCLES(9,0);PULL8(s,a);PULL8(s,b);
                        PULL8(s,dp);PULL16(s,x);PULL16(s,y);PULL16(s,u);
                    }
                    PULL16(s,pc);
                    break;

                case 0x3C:                                                          // CWAI
                    tmp = GETCC() & FETCH(ea);SETCC(tmp);
                    ccEFI |= CPU_CC_E;PUSHALL();
                    wait = CPU_WAIT_CWAI;
                    break;

                case 0x3D:                                                          // MUL
                    tmp = a * b;SETD(tmp);fZ = tmp;fC = (tmp >> 7) & 1;break;

                case 0x3F:                                                          // SWI
                    ccEFI |= CPU_CC_E;PUSHALL();
                    ccEFI |= CPU_CC_I | CPU_CC_F;
                    pc = RD16(0xFFFA);
                    break;

                case 0x40 ... 0x4F:                                                 // A
                    m = a;UNARY8(m);a = m;break;
                case 0x50 ... 0x5F:                                                 // B
                    m = b;UNARY8(m);b = m;break;

                case 0x80 ... 0xFF:                                                 // Accumulators and memory.
                    switch (op & 0x4F) {
                        case 0x00:  SUB8(a,RD(ea),0);break;                         // SUBA
                        case 0x01:  CMP8(a,RD(ea));break;                           // CMPA
                        case 0x02:  SUB8(a,RD(ea),fC);break;                        // SBCA
                        case 0x03:  tmp = REGD;SUB16(tmp,RD16(ea),0);SETD(tmp);break;// SUBD
                        case 0x04:  a &= RD(ea);LOGIC8(a);break;                    // ANDA
                        case 0x05:  tmp = a & RD(ea);LOGIC8(tmp);break;             // BITA
                        case 0x06:  a = RD(ea);LOGIC8(a);break;                     // LDA
                        case 0x07:  WR(ea,a);LOGIC8(a);break;                       // STA
                        case 0x08:  a ^= RD(ea);LOGIC8(a);break;                    // EORA
                        case 0x09:  ADD8(a,RD(ea),fC);break;                        // ADCA
                        case 0x0A:  a |= RD(ea);LOGIC8(a);break;                    // ORA
                        case 0x0B:  ADD8(a,RD(ea),0);break;                         // ADDA
                        case 0x0C:  CMP16(x,RD16(ea));break;                        // CMPX
                        case 0x0D:                                                  // BSR / JSR
                            if (op == 0x8D) {
                                offset = (int8_t)FETCH(ea);PUSH16(s,pc);pc += offset;
                            } else {
                                PUSH16(s,pc);pc = ea;
                            }
                            break;
                        case 0x0E:  x = RD16(ea);LOGIC16(x);break;                  // LDX
                        case 0x0F:  WR16(ea,x);LOGIC16(x);break;                    // STX

                        case 0x40:  SUB8(b,RD(ea),0);break;                         // SUBB
                        case 0x41:  CMP8(b,RD(ea));break;                           // CMPB
                        case 0x42:  SUB8(b,RD(ea),fC);break;                        // SBCB
                        case 0x43:  tmp = REGD;ADD16(tmp,RD16(ea),0);SETD(tmp);break;// ADDD
                        case 0x44:  b &= RD(ea);LOGIC8(b);break;                    // ANDB
                        case 0x45:  tmp = b & RD(ea);LOGIC8(tmp);break;             // BITB
                        case 0x46:  b = RD(ea);LOGIC8(b);break;                     // LDB
                        case 0x47:  WR(ea,b);LOGIC8(b);break;                       // STB
                        case 0x48:  b ^= RD(ea);LOGIC8(b);break;                    // EORB
                        case 0x49:  ADD8(b,RD(ea),fC);break;                        // ADCB
                        case 0x4A:  b |= RD(ea);LOGIC8(b);break;                    // ORB
                        case 0x4B:  ADD8(b,RD(ea),0);break;                         // ADDB
                        case 0x4C:  tmp = RD16(ea);SETD(tmp);LOGIC16(tmp);break;    // LDD
                        case 0x4D:  tmp = REGD;WR16(ea,tmp);LOGIC16(tmp);break;     // STD
                        case 0x4E:  u = RD16(ea);LOGIC16(u);break;                  // LDU
                        case 0x4F:  WR16(ea,u);LOGIC16(u);break;                    // STU
                    }
                    break;

                default:
                    goto undefined;
            }
            continue;
        }

        // *******************************************************************************************
        //
        //                                          Page $10
        //
        // *******************************************************************************************

        if (page == 1) {
            switch (op) {
                case 0x21 ... 0x2F:                                                 // LBcc
                    offset = FETCH16(ea);goto branch;

                case 0x3F:                                                          // SWI2
                    ccEFI |= CPU_CC_E;PUSHALL();
                    pc = RD16(0xFFF4);
                    break;

                case 0x80 ... 0xFF:
                    switch (op & 0x4F) {
                        case 0x03:  CMP16(REGD,RD16(ea));break;                         // CMPD
                        case 0x0C:  CMP16(y,RD16(ea));break;                            // CMPY
                        case 0x0E:  y = RD16(ea);LOGIC16(y);break;                      // LDY
                        case 0x0F:  WR16(ea,y);LOGIC16(y);break;                        // STY
                        case 0x4E:  s = RD16(ea);LOGIC16(s);cpu->nmiArmed = true;break; // LDS
                        case 0x4F:  WR16(ea,s);LOGIC16(s);break;                        // STS
                        default:    goto undefined;
                    }
                    break;

                default:
                    goto undefined;
            }
            continue;
        }

        // *******************************************************************************************
        //
        //                                          Page $11
        //
        // *******************************************************************************************

        switch (op) {
            case 0x3F:                                                              // SWI3
                ccEFI |= CPU_CC_E;PUSHALL();
                pc = RD16(0xFFF2);
                break;

            case 0x83: case 0x93: case 0xA3: case 0xB3:                             // CMPU
                CMP16(u,RD16(ea));break;
            case 0x8C: case 0x9C: case 0xAC: case 0xBC:                             // CMPS
                CMP16(s,RD16(ea));break;

            default:
                goto undefined;
        }
        continue;

        // *******************************************************************************************
        //
        //                                  Shared instruction code
        //
        // *******************************************************************************************

        branch: {                                                                   // Bcc and LBcc : offset set.
            bool take;
            switch (op & 0x0F) {
                case 0x0:   take = true;break;                                      // BRA
                case 0x1:   take = false;break;                                     // BRN
                case 0x2:   take = !(fC | FLAGZ);break;                             // BHI
                case 0x3:   take = (fC | FLAGZ);break;                              // BLS
                case 0x4:   take = !fC;break;                                       // BCC
                case 0x5:   take = fC;break;                                        // BCS
                case 0x6:   take = !FLAGZ;break;                                     // BNE
                case 0x7:   take = FLAGZ;break;                                     // BEQ
                case 0x8:   take = !FLAGV;break;                                    // BVC
                case 0x9:   take = FLAGV;break;                                     // BVS
                case 0xA:   take = !FLAGN;break;                                    // BPL
                case 0xB:   take = FLAGN;break;                                     // BMI
                case 0xC:   take = (FLAGN == FLAGV);break;                          // BGE
                case 0xD:   take = (FLAGN != FLAGV);break;                          // BLT
                case 0xE:   take = !FLAGZ && (FLAGN == FLAGV);break;                // BGT
                default:    take = FLAGZ || (FLAGN != FLAGV);break;                 // BLE
            }
            if (take) {
                pc += offset;
                if (page != 0) CYCLES(1,1);                                         // Long branch taken.
            }
            continue;
        }

        undefined:                                                                  // Undefined opcode : does nothing here.
            if (page == 0 && op == CPU_BREAK_OPCODE && cpu->breakEnabled) {         // The debugger's break : stop on it.
                pc--;cycles += 2;
                cpu->breakHit = true;
                break;
            }
            cpu->undefinedCount++;
            cpu->undefinedPC = pc - ((page != 0) ? 2 : 1);
    }

    cpu->a = a;cpu->b = b;cpu->dp = dp;cpu->cc = GETCC();                           // Locals back to the state.
    cpu->x = x;cpu->y = y;cpu->u = u;cpu->s = s;cpu->pc = pc;
    cpu->isInside = false;
    cpu->wait = wait;
    cpu->totalCycles += requested - cycles;
    cpu->deadCycles += dead;
    return requested - cycles;
}

#undef RD
#undef WR
#undef RD16
#undef WR16
#undef FETCH
#undef FETCH16
#undef REGD
#undef SETD
#undef COST
#undef CYCLES
#undef GETCC
#undef SETCC
#undef FLAGN
#undef FLAGZ
#undef FLAGV
#undef LOGIC8
#undef LOGIC16
#undef ADD8
#undef SUB8
#undef CMP8
#undef ADD16
#undef SUB16
#undef CMP16
#undef UNARY8
#undef PUSH8
#undef PUSH16
#undef PULL8
#undef PULL16
#undef PUSHALL
#undef PUSHREGS
#undef PULLREGS
#undef XGETREG
#undef XSETREG
