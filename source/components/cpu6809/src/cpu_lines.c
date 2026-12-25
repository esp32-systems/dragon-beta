// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_lines.c
//      Purpose :   The 6809's interrupt and halt lines.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu_module.h"
#include "cpu_module_local.h"

/**
 * @brief      Set the IRQ line. It is level sensitive : it stays asserted until cleared.
 *
 * @param      cpu       The CPU
 * @param[in]  asserted  true to assert it.
 */
void CPUSetIRQ(CPU6809STATE *cpu,bool asserted) {
    if (asserted) cpu->lines |= CPU_LINE_IRQ; else cpu->lines &= ~CPU_LINE_IRQ;
}

/**
 * @brief      Set the FIRQ line. It is level sensitive : it stays asserted until cleared.
 *
 * @param      cpu       The CPU
 * @param[in]  asserted  true to assert it.
 */
void CPUSetFIRQ(CPU6809STATE *cpu,bool asserted) {
    if (asserted) cpu->lines |= CPU_LINE_FIRQ; else cpu->lines &= ~CPU_LINE_FIRQ;
}

/**
 * @brief      Pulse the NMI line. NMI is edge triggered, so it is taken once, at the next
 *             instruction. It is lost if S has not been loaded since the reset.
 *
 * @param      cpu  The CPU
 */
void CPUNMI(CPU6809STATE *cpu) {
    if (cpu->nmiArmed) cpu->lines |= CPU_LINE_NMI;
}

/**
 * @brief      Set the HALT line. The CPU stops after the instruction it is in, and is off the
 *             bus until it is released. An NMI meanwhile is remembered. If it is an instruction
 *             of its own that halts it, one more is run first : the line is looked at before the end of each.
 *
 * @param      cpu     The CPU
 * @param[in]  halted  true to halt it.
 */
void CPUSetHalt(CPU6809STATE *cpu,bool halted) {
    if (halted && !(cpu->lines & CPU_LINE_HALT)) cpu->oneMore = cpu->isInside;
    if (halted) cpu->lines |= CPU_LINE_HALT; else cpu->lines &= ~CPU_LINE_HALT;
}

/**
 * @brief      Make CPUExecute() return after the instruction it is in (or, if it isn't
 *             running, straight away the next time). For a memory macro, when something has
 *             happened that the rest of the machine must see at once.
 *
 * @param      cpu  The CPU
 */
void CPUBreak(CPU6809STATE *cpu) {
    cpu->lines |= CPU_LINE_BREAK;
}
