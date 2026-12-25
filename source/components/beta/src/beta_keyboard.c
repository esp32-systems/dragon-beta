// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_keyboard.c
//      Purpose :   The keyboard, and typing by itself
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is 10 rows of 7 keys, read a bit at a time by PIA 0's port B. CB2 going up puts the chosen row in a shift register, and
//      moves the choice on, as bit 4 says. Bit 4 going up shifts out the next key, which is read in bit 5. Bit 2 is on if any
//      key in the row is down, or in any row if they are all chosen.
//
//      Letters, digits and most others are where the PC has them, and give the same character. Gamepads are the number pad.
//
//          Alt ALT         Home CLEAR      Cursor keys, and the number pad, the number pad
//

#include <string.h>
#include "beta_module.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"

#define ROWS            (10)
#define S               (0x80)                                                      // With SHIFT
#define SAME            (0xFF)                                                      // Shifted, it is the same key with SHIFT
#define K(row,bit)      ((row) * 7 + (bit))
#define K_SHIFT         K(0,0)
#define K_CTRL          K(0,4)
#define K_ENTER         K(6,1)
#define PAD0            K(8,0)
#define PAD1            K(7,3)
#define PAD2            K(8,3)
#define PAD3            K(9,3)
#define PAD4            K(7,2)
#define PAD5            K(8,2)
#define PAD6            K(9,2)
#define PAD7            K(7,1)
#define PAD8            K(8,1)
#define PAD9            K(9,1)

static const uint8_t letters[26] = {                                                // A to Z
    K(8,5),K(1,0),K(6,4),K(4,5),K(7,4),K(3,5),K(2,5),K(1,5),K(1,2),K(1,1),K(2,1),K(3,1),K(3,0),
    K(2,0),K(2,2),K(3,2),K(9,4),K(5,4),K(5,5),K(3,4),K(1,4),K(4,4),K(8,4),K(6,5),K(2,4),K(7,5)
};
static const uint8_t digits[10] = { K(2,3),K(8,6),K(7,6),K(5,6),K(4,6),K(3,6),K(2,6),K(1,6),K(0,3),K(1,3) };

static const struct { char c;uint8_t code; } others[] = {
    { '\n',K_ENTER },{ ' ',K(6,6) },{ '-',K(3,3) },{ '=',K(3,3)|S },{ ',',K(4,0) },{ '<',K(4,0)|S },{ ';',K(4,1) },{ '+',K(4,1)|S },
    { '@',K(4,2) },{ '`',K(4,2)|S },{ '^',K(4,3) },{ '~',K(4,3)|S },{ '.',K(5,0) },{ '>',K(5,0)|S },{ ':',K(5,1) },{ '*',K(5,1)|S },
    { '\\',K(5,2) },{ '|',K(5,2)|S },{ '[',K(5,3) },{ '{',K(5,3)|S },{ '/',K(6,0) },{ '?',K(6,0)|S },{ ']',K(6,3) },{ '}',K(6,3)|S },
    { '!',K(8,6)|S },{ '"',K(7,6)|S },{ '#',K(5,6)|S },{ '$',K(4,6)|S },{ '%',K(3,6)|S },{ '&',K(2,6)|S },{ '\'',K(1,6)|S },
    { '(',K(0,3)|S },{ ')',K(1,3)|S },{ '_',K(2,3)|S }
};

static const struct { uint8_t key;char plain,shifted; } characterKeys[] = {         // Which give characters that are elsewhere on the Beta's
    { KEY_MINUS,'-','_' },{ KEY_EQUAL,'=','+' },{ KEY_COMMA,',','<' },{ KEY_DOT,'.','>' },{ KEY_SLASH,'/','?' },
    { KEY_SEMICOLON,';',':' },{ KEY_APOSTROPHE,'\'','@' },{ KEY_GRAVE,'`','^' },{ KEY_LEFTBRACE,'[','{' },{ KEY_RIGHTBRACE,']','}' },
    { KEY_BACKSLASH,'\\','|' },{ KEY_102ND,'\\','|' },{ KEY_HASHTILDE,'#','~' }
};

static const struct { uint8_t key,code; } keyMap[] = {                              // And those that have SHIFT as it is
    { KEY_ENTER,K_ENTER },{ KEY_KPENTER,K_ENTER },{ KEY_SPACE,K(6,6) },{ KEY_ESC,K(0,6) },{ KEY_TAB,K(9,5) },{ KEY_CAPSLOCK,K(0,5) },
    { KEY_BACKSPACE,K(6,2) },{ KEY_DELETE,K(6,2) },{ KEY_HOME,K(0,2) },{ KEY_LEFTALT,K(0,1) },{ KEY_RIGHTALT,K(0,1) },
    { KEY_LEFTCTRL,K_CTRL },{ KEY_RIGHTCTRL,K_CTRL },{ KEY_UP,PAD8 },{ KEY_DOWN,PAD2 },{ KEY_LEFT,PAD4 },{ KEY_RIGHT,PAD6 },
    { KEY_KP0,PAD0 },{ KEY_KP1,PAD1 },{ KEY_KP2,PAD2 },{ KEY_KP3,PAD3 },{ KEY_KP4,PAD4 },{ KEY_KP5,PAD5 },{ KEY_KP6,PAD6 },
    { KEY_KP7,PAD7 },{ KEY_KP8,PAD8 },{ KEY_KP9,PAD9 },{ KEY_KPDOT,K(9,6) },{ KEY_KPMINUS,K(9,0) },{ KEY_KPASTERISK,K(7,0) }
};

static uint8_t rows[ROWS];                                                          // What is down : a bit for each key
static uint8_t pads[2],held[2];
static uint16_t chosen = 0;                                                         // A 0 is a row that is
static uint8_t shifting = 0,lastPins = 0;                                           // What is left of the row
static bool dataIn = false,lastLoad = true;

static int _Code(char c) {
    if (c >= 'a' && c <= 'z') return letters[c - 'a'];
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'] | S;
    if (c >= '0' && c <= '9') return digits[c - '0'];
    for (unsigned i = 0;i < sizeof(others) / sizeof(others[0]);i++) if (others[i].c == c) return others[i].code;
    return -1;
}

// *******************************************************************************************
//
//                                          Typing
//
// *******************************************************************************************

#define DOWN_FRAMES     (4)
#define KEY_FRAMES      (7)
#define LINE_FRAMES     (20)                                                        // After ENTER
#define QUIET           (10)                                                        // After the disk

static char typing[2048];
static int typeAt = -1,typeFrame = 0;                                               // -1 : not typing

void KEYType(const char *text) {
    if (typeAt < 0) { typing[0] = '\0';typeAt = typeFrame = 0; }                    // Or else it goes after what is being typed.
    if (typeAt > 0) { memmove(typing,typing + typeAt,strlen(typing + typeAt) + 1);typeAt = 0; }
    strncat(typing,text,sizeof(typing) - 1 - strlen(typing));
}
bool KEYIsTyping(void) { return typeAt >= 0; }

/**
 * @return     The key that is being typed, or -1
 */
static int _Typed(void) {
    if (typeAt < 0) return -1;
    const char c = typing[typeAt];
    if (c == '\0') { typeAt = -1;return -1; }
    const int code = (typeFrame < DOWN_FRAMES) ? _Code(c) : -1;
    if (++typeFrame >= ((c == '\n') ? LINE_FRAMES : KEY_FRAMES)) { typeFrame = 0;typeAt++; }
    return code;
}

// *******************************************************************************************
//
//                                      What is pressed
//
// *******************************************************************************************

static void _Press(int key) { rows[(key & 0x7F) / 7] |= 1 << ((key & 0x7F) % 7); }

void KEYSetJoystick(int n,uint8_t bits) { pads[n] = bits; }
void KEYHoldJoystick(int n,uint8_t bits) { held[n] = bits; }

/**
 * @brief      The second pad's is WASD, and Q.
 */
static void _Joysticks(void) {
    static const uint8_t keys[2][5] = { { PAD4,PAD6,PAD8,PAD2,K(6,6) },{ K(8,5),K(4,5),K(8,4),K(5,5),K(9,4) } }; // Left, right, up, down, button
    for (int n = 0;n < 2;n++) for (int i = 0;i < 5;i++) if ((pads[n] | held[n]) & (1 << i)) _Press(keys[n][i]);
}

void KEYUpdate(void) {
    const bool wasShift = KBDIsUSBKeyDown(KEY_LEFTSHIFT) || KBDIsUSBKeyDown(KEY_RIGHTSHIFT);
    bool isShift = wasShift;
    memset(rows,0,sizeof(rows));
    for (int i = 0;i < 26;i++) if (KBDIsUSBKeyDown(KEY_A + i)) _Press(letters[i]);
    for (int i = 0;i < 10;i++) if (KBDIsUSBKeyDown(KEY_1 + i)) {
        static const char over[] = "!\"#$%^&*()";                                   // As a British PC has them, but for the pound
        const int code = wasShift ? _Code(over[i]) : digits[(i + 1) % 10];
        _Press(code);isShift = (code & S) != 0;
    }
    for (unsigned i = 0;i < sizeof(characterKeys) / sizeof(characterKeys[0]);i++) if (KBDIsUSBKeyDown(characterKeys[i].key)) {
        const int code = _Code(wasShift ? characterKeys[i].shifted : characterKeys[i].plain);
        _Press(code);isShift = (code & S) != 0;
    }
    if (KBDIsUSBKeyDown(KEY_KPPLUS)) { _Press(K(4,1));isShift = true; }
    if (KBDIsUSBKeyDown(KEY_KPSLASH)) _Press(K(6,0));
    for (unsigned i = 0;i < sizeof(keyMap) / sizeof(keyMap[0]);i++) if (KBDIsUSBKeyDown(keyMap[i].key)) _Press(keyMap[i].code);
    _Joysticks();
    static int quiet = 0;
    quiet = DSKIsBusy() ? 0 : quiet + 1;
    const int typed = (quiet < QUIET && typeFrame == 0) ? -1 : _Typed();            // (Not in the middle of a key.)
    if (typed >= 0) { _Press(typed);isShift |= (typed & S) != 0; }
    if (isShift) _Press(K_SHIFT);
}

// *******************************************************************************************
//
//                                    The shift registers
//
// *******************************************************************************************

void KEYReset(void) { chosen = 0;shifting = 0;dataIn = false;lastPins = 0;lastLoad = true; }

static int _Row(void) {                                                             // Which is chosen, or -1
    for (int i = ROWS - 1;i >= 0;i--) if (!(chosen & (1 << i))) return i;
    return -1;
}

void KEYClock(uint8_t pins) {
    if ((pins & 0x10) && !(lastPins & 0x10)) { dataIn = (shifting & 0x40) != 0;shifting = (shifting << 1) & 0x7F; }
    lastPins = pins;
}

void KEYLoad(bool level) {
    if (level && !lastLoad) {
        const int row = _Row();
        shifting = (row >= 0) ? rows[row] : 0;
        chosen = ((chosen << 1) | ((lastPins >> 4) & 1)) & ((1 << ROWS) - 1);
    }
    lastLoad = level;
}

uint8_t KEYPins(void) {
    uint8_t any = 0;
    if (chosen == 0) for (int i = 0;i < ROWS;i++) any |= rows[i];
    else { const int row = _Row();if (row >= 0) any = rows[row]; }
    return (any ? 0x04 : 0) | (dataIn ? 0x20 : 0);
}
