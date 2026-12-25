// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   6809 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      From the c65-emulator's, which is modelled on the Neo6502 emulator's. Running, the
//      machine runs at full speed : the breakpoint and the step over address have $1B written
//      over them (the bytes are put back when it stops), on which a CPU stops. F6 is checked
//      between calls of DBGExecute().
//
//      A breakpoint is kept as the byte of memory it is on, found through the map of the CPU
//      looked at when it was set. So it stays on that code whatever task is running, and
//      stops whichever CPU gets there, which is then the one looked at.
//
//      While stopped, DBGExecute() waits here (keeping the display, USB and keys going) until
//      it is told to step or run.
//
#include <stddef.h>
#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "cpu_disassembler.h"
#include "debugger_local.h"

DEBUGGERSTATE dbg = { .running = true };

static bool startStopped = false,started = false;
static bool enabled = false;                                                        // The function keys work.
static bool stepRequest = false,resetRequest = false,runRequest = false;
static uint32_t lastKeyCheck,lastDraw;

/**
 * @brief      Set what is debugged.
 */
void DBGSetMachine(const DBGMACHINE *machine) {
    dbg.machine = machine;
}

/**
 * @brief      Start stopped, in the debugger, rather than running.
 */
void DBGStartStopped(void) {
    startStopped = true;
    enabled = true;
}

/**
 * @brief      Turn the debugger on : F6 stops the program, and the other keys work.
 */
void DBGEnable(void) {
    if (!enabled) {
        LOG("Debugger on : F6 stops the program.");
        SNDBeep(220,150);                                                           // A short beep to say so.
    }
    enabled = true;
}

/**
 * @brief      The CPU being looked at.
 */
static CPU6809STATE *_CPU(void) {
    return dbg.machine->cpu[dbg.cpu];
}

/**
 * @brief      A byte the CPU being looked at sees. I/O is not read : it is given as $FF.
 */
uint8_t DBGPeek(uint16_t address) {
    uint8_t *p = (*dbg.machine->pointer)(dbg.cpu,address);
    return (p != NULL) ? *p : 0xFF;
}

// *******************************************************************************************
//
//                                  Breakpoints in memory
//
// *******************************************************************************************

static struct { uint8_t *where;uint8_t original; } patches[2];
static int patchCount = 0;

/**
 * @brief      Write the break opcode over a byte, keeping what was there.
 */
static void _Patch(uint8_t *where) {
    if (where == NULL || (patchCount == 1 && patches[0].where == where)) return;
    patches[patchCount].where = where;
    patches[patchCount].original = *where;
    patchCount++;
    *where = CPU_BREAK_OPCODE;
    for (int i = 0;i < 2;i++) if (dbg.machine->cpu[i] != NULL) dbg.machine->cpu[i]->breakEnabled = true;
}

/**
 * @brief      Put back what the patches replaced.
 */
static void _Unpatch(void) {
    while (patchCount > 0) {
        patchCount--;
        *patches[patchCount].where = patches[patchCount].original;
    }
    for (int i = 0;i < 2;i++) if (dbg.machine->cpu[i] != NULL) dbg.machine->cpu[i]->breakEnabled = dbg.machine->cpu[i]->breakHit = false;
}

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

/**
 * @brief      Draw the screen, now, and show it (or take it off).
 */
static void _Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

/**
 * @return     true if the debugger's screen is on the display : the application should
 *             not draw.
 */
bool DBGIsShowing(void) {
    return dbg.showing;
}

/**
 * @brief      Stop : the breakpoints out of memory, sound off, the screen showing the PC.
 */
static void _Stop(void) {
    if (dbg.machine->cpu[0]->breakHit) dbg.cpu = 0;                                 // Look at the one that stopped.
    if (dbg.machine->cpu[1] != NULL && dbg.machine->cpu[1]->breakHit) dbg.cpu = 1;
    _Unpatch();
    dbg.running = false;
    dbg.stepBreakpoint = NULL;
    dbg.codeAddress = _CPU()->pc;
    DBGPlatformSound(false);
    dbg.showing = true;
    _Redraw();
}

/**
 * @brief      Run until the CPU looked at has done one instruction (or for a few display lines,
 *             if it is halted or waiting). The other runs too, as it would.
 *
 * @return     Cycles
 */
static int _StepOne(void) {
    const CPU6809STATE *cpu = _CPU();
    uint64_t busy = cpu->totalCycles - cpu->idleCycles;
    int cycles = 0;
    while (cycles < 500 && cpu->totalCycles - cpu->idleCycles == busy) cycles += (*dbg.machine->run)(1);
    return cycles;
}

/**
 * @brief      Start running (F5, or stepping over a call). An instruction is run first, in case
 *             the PC is on a breakpoint, then the breakpoints are patched in.
 *
 * @return     Cycles run
 */
static int _Run(void) {
    int cycles = _StepOne();
    _Patch(dbg.breakpoint);
    _Patch(dbg.stepBreakpoint);
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();                                                              // The display back.
    DBGPlatformSound(true);
    return cycles;
}

/**
 * @brief      Where step over should stop : after a JSR, BSR or LBSR, or an OS-9 system call
 *             (SWI2 and a byte).
 *
 * @return     The byte there, or NULL to just single step.
 */
static uint8_t *_StepOverAddress(void) {
    uint16_t address = _CPU()->pc;
    uint8_t op = DBGPeek(address);
    char buffer[64];
    if (op == 0x8D || op == 0x17 || op == 0x9D || op == 0xAD || op == 0xBD) {
        return (*dbg.machine->pointer)(dbg.cpu,address + CPUDisassemble(address,buffer,DBGPeek));
    }
    if (op == 0x10 && DBGPeek(address + 1) == 0x3F) return (*dbg.machine->pointer)(dbg.cpu,address + 3);
    return NULL;
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};
static bool wasDown[256];

#define PRESSED(k)  (keys[k] && !wasDown[k])

/**
 * @brief      The keys that work while it is stopped.
 *
 * @param[in]  keys  Those down, by USB code
 *
 * @return     true if the screen is to be drawn again.
 */
static bool _StoppedKeys(const bool *keys) {
    bool changed = false;
    for (int i = 0;i < 16;i++) {                                                    // Hex digits into the code address, with
        if (!PRESSED(hexKeys[i])) continue;                                         // SHIFT, CTRL or ALT the data address.
        if (KBDIsKeyDown(KBD_MODIFIER)) dbg.dataAddress = ((dbg.dataAddress << 4) | i) & (dbg.physical ? 0xFFFFF : 0xFFFF);
        else dbg.codeAddress = (uint16_t)((dbg.codeAddress << 4) | i);
        changed = true;
    }
    if (PRESSED(KEY_F2)) { dbg.codeAddress = _CPU()->pc;changed = true; }           // F2 : back to the PC
    if (PRESSED(KEY_F3) && dbg.machine->cpu[1] != NULL) {                                                          // F3 : the other CPU
        dbg.cpu ^= 1;
        dbg.codeAddress = _CPU()->pc;changed = true;
    }
    if (PRESSED(KEY_F4)) {                                                          // F4 : the data address is physical, or
        dbg.physical = !dbg.physical;                                               // what the CPU sees.
        if (!dbg.physical) dbg.dataAddress &= 0xFFFF;
        changed = true;
    }
    if (PRESSED(KEY_F5)) runRequest = true;                                         // F5 : run
    if (PRESSED(KEY_F7)) stepRequest = true;                                        // F7 : step
    if (PRESSED(KEY_F8)) {                                                          // F8 : step over a call
        dbg.stepBreakpoint = _StepOverAddress();
        if (dbg.stepBreakpoint == NULL) stepRequest = true; else runRequest = true;
    }
    if (PRESSED(KEY_F9)) {                                                          // F9 : the breakpoint here, or
        uint8_t *here = (*dbg.machine->pointer)(dbg.cpu,dbg.codeAddress);           // none if it was here.
        dbg.breakpoint = (dbg.breakpoint == here) ? NULL : here;
        dbg.breakpointAddress = dbg.codeAddress;
        changed = true;
    }
    if (PRESSED(KEY_UP) || PRESSED(KEY_DOWN)) {                                     // The memory, a screen up or down.
        dbg.dataAddress += PRESSED(KEY_UP) ? -0x80 : 0x80;
        dbg.dataAddress &= dbg.physical ? 0xFFFFF : 0xFFFF;
        changed = true;
    }
    bool showing = !keys[KEY_TAB];                                                  // TAB held : the display.
    if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    return changed;
}

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down : the keyboard state, as USB key codes, on the board and in the runtime.
 */
static void _Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256],changed = false;                                                 // The keys down, by USB code.
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    if (PRESSED(KEY_SCROLLLOCK)) {                                                  // Scroll Lock : stop, or run
        enabled = true;
        if (dbg.running) _Stop(); else runRequest = true;
    } else if (!enabled) {                                                          // Off : only the Windows key, or
        if (keys[KEY_LEFTMETA] || keys[KEY_RIGHTMETA] ||                            // CTRL SHIFT ALT, which turn it on.
            ((keys[KEY_LEFTCTRL] || keys[KEY_RIGHTCTRL]) &&
             (keys[KEY_LEFTSHIFT] || keys[KEY_RIGHTSHIFT]) &&
             (keys[KEY_LEFTALT] || keys[KEY_RIGHTALT]))) DBGEnable();
    } else {
        if (PRESSED(KEY_F1)) resetRequest = true;                                   // F1 : reset
        if (!dbg.running) changed = _StoppedKeys(keys);
        else if (PRESSED(KEY_F6)) _Stop();                                          // F6 : stop
    }
    for (int i = 0;i < 256;i++) wasDown[i] = keys[i];
    if (changed) _Redraw();
}

// *******************************************************************************************
//
//                                      Running the machine
//
// *******************************************************************************************

/**
 * @brief      Run the machine, under the debugger.
 *
 * @param[in]  cycles  Cycles to run
 *
 * @return     Cycles run. When stopped it waits here, so it can return having run nothing
 *             only if the application has been closed, or when it stops.
 */
int DBGExecute(int cycles) {
    if (!started) {                                                                 // First time : set up, stopping if -debug.
        started = true;
        DBGPlatformStart();
        if (startStopped) _Stop();
    }
    _Keys();
    int done = 0;
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            (*dbg.machine->reset)();
            dbg.codeAddress = _CPU()->pc;
            if (!dbg.running) _Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {                                                           // F5, F8 on a call
            runRequest = false;
            done += _Run();
            break;
        }
        if (stepRequest) {                                                          // F7, F8 not on a call
            stepRequest = false;
            done += _StepOne();
            dbg.codeAddress = _CPU()->pc;
            _Redraw();
            return done;
        }
        if (!COMAppRunning()) return cycles;                                        // Closed : let the application end.
        COMUpdate();                                                                // Display, USB, keys.
        if (dbg.machine->idle != NULL) (*dbg.machine->idle)();                      // (Commands work in it too.)
        _Keys();
        if (COMClock() - lastDraw >= 100) _Redraw();
    }
    if (done < cycles) done += (*dbg.machine->run)(cycles - done);                  // Full speed.
    if (dbg.machine->cpu[0]->breakHit || (dbg.machine->cpu[1] != NULL && dbg.machine->cpu[1]->breakHit)) _Stop();    // Stopped on a breakpoint.
    return done;
}
