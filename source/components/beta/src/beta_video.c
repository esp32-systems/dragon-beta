// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_video.c
//      Purpose :   Turning the 6845's lines into the picture, on core 1
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine queues the words of each line, and what they mean. A task on core 1 makes them the display's. The PC does it
//      at once. A line the same as it was isn't drawn again.
//
//      The picture is 640 across, and two of its pixels are three of the display's. Two lines are five, or four when it is
//      interlaced, so 640 x 256 or 512 is 960 x 640. (From bbc-master's bbc_video.c and sam-coupe's sam_video.c.)
//
//      Text : a character, then its attribute, which has the paper in bits 0-2, the ink in 3-5, underline or double height in 6,
//      and flashing in 7. A word of graphics is four pixels of 16 colours, eight of four, or 16 of two.
//

#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "display_module.h"
#include "beta_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define PIXELS          (640)
#define WIDTH           (PIXELS * 3 / 2)
#define LEFT            ((DSP_WIDTH - WIDTH) / 2 * DSP_BYTES_PER_PIXEL)
#define USED(l)         (offsetof(BETALINE,data) + (l)->words * 2)

static volatile bool redraw = true;                                                 // The next frame, all of it
static BETALINE *seen;                                                              // What is on the display, by its first row
static uint32_t colours[BETA_COLOURS];

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

/**
 * @brief      Bit 0 is red, 1 green, 2 blue. Bright lifts those that are off to a third or so.
 */
static void _MakeColours(void) {
    for (int i = 0;i < BETA_COLOURS;i++) {
        const uint32_t off = (i & 8) ? 90 : 0;
        colours[i] = (((i & 1) ? 255 : off) << 16) | (((i & 2) ? 255 : off) << 8) | ((i & 4) ? 255 : off);
    }
}

static void KEEPINRAM(_Text)(const BETALINE *l,uint8_t *to) {
    const uint8_t *set = beta.characters + ((l->graphics & GRAPHICS_SET_2) ? 0x1000 : 0);
    const bool isSet2 = (l->graphics & GRAPHICS_SET_2) != 0,isWide = l->words <= 40;
    const uint8_t bright = (l->graphics & GRAPHICS_BRIGHT) ? 8 : 0;
    for (int i = 0;i < l->words;i++) {
        const uint8_t c = l->data[i * 2],a = l->data[i * 2 + 1];
        const uint8_t ink = ((a >> 3) & 7) | bright,paper = (a & 7) | bright;
        const int row = (isSet2 && (a & 0x40)) ? (l->raster >> 1) + (l->isBottom ? 5 : 0) : l->raster;
        uint8_t bits = set[c * 16 + (row & 15)];
        if ((a & 0x80) && l->isFlashing) bits ^= 0xFF;
        if ((a & 0x40) && !isSet2 && l->raster == 9) bits ^= 0xFF;                  // Underlined
        if (i == l->cursor) bits ^= 0xFF;
        for (int b = 0x80;b != 0;b >>= 1) { const uint8_t p = (bits & b) ? ink : paper;*to++ = p;if (isWide) *to++ = p; }
    }
}

static void KEEPINRAM(_Graphics)(const BETALINE *l,uint8_t *to) {
    const bool isDirect = (l->graphics & GRAPHICS_MAPPED) == 0,isTwo = !isDirect && (l->graphics & (GRAPHICS_HIGH | GRAPHICS_FAST)) == GRAPHICS_HIGH;
    const int each = isDirect ? 4 : isTwo ? 16 : 8;
    const int wide = (PIXELS / (l->words * each) < 1) ? 1 : PIXELS / (l->words * each);
    const uint8_t *end = to + PIXELS;
    to += l->left;
    for (int i = 0;i < l->words && to + each * wide <= end;i++) {
        const uint8_t e = l->data[i * 2],o = l->data[i * 2 + 1];
        for (int p = 0;p < each;p++) {
            uint8_t c;
            if (isDirect) c = ((e >> (3 - p)) & 1) | (((e >> (7 - p)) & 1) << 1) | (((o >> (3 - p)) & 1) << 2) | (((o >> (7 - p)) & 1) << 3);
            else if (isTwo) c = l->map[(((e << 8) | o) >> (15 - p)) & 1];
            else c = l->map[(((o >> (7 - p)) & 1) << 1) | ((e >> (7 - p)) & 1)];
            for (int w = 0;w < wide;w++) *to++ = c;
        }
    }
}

/**
 * @brief      Draw a line, if it isn't what is there already. Four pixels of the display are three words.
 */
static void KEEPINRAM(_Do)(const BETALINE *l) {
    static bool all = false;
    static uint8_t pixels[PIXELS + 16];
    if (l->rows == 0) {                                                             // A new frame. words : clear everything
        all = redraw || l->words != 0;redraw = false;
        if (l->words != 0) { DSPFillRect((DSP_WIDTH - WIDTH) / 2,0,WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); }
        return;
    }
    BETALINE *was = &seen[l->row];
    if (!all && memcmp(was,l,USED(l)) == 0) return;
    memcpy(was,l,USED(l));
    memset(pixels,0,PIXELS);
    if (l->graphics & GRAPHICS_TEXT) _Text(l,pixels); else _Graphics(l,pixels);
    uint8_t *buffer = DSPRowBuffer();
    uint32_t *to = (uint32_t *)(buffer + LEFT);
    for (const uint8_t *p = pixels;p < pixels + PIXELS;p += 8,to += 9) {
        uint32_t o[12];
        for (int i = 0;i < 4;i++) {
            const uint32_t a = colours[p[i * 2]],b = colours[p[i * 2 + 1]];
            o[i * 3] = a;o[i * 3 + 1] = ((a & 0xFEFEFE) + (b & 0xFEFEFE)) >> 1;o[i * 3 + 2] = b;
        }
        for (int i = 0;i < 3;i++) {
            const uint32_t *d = o + i * 4;
            to[i * 3] = d[0] | (d[1] << 24);to[i * 3 + 1] = (d[1] >> 8) | (d[2] << 16);to[i * 3 + 2] = (d[2] >> 16) | (d[3] << 8);
        }
    }
    DSPRowOutput(buffer,LEFT,WIDTH * DSP_BYTES_PER_PIXEL,l->row,l->rows);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
void VIDLine(const BETALINE *l) { _Do(l); }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }
void VIDEnd(void) { }

#else

#define JOBS            (1024)                                                      // More than a frame, and a power of 2
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static BETALINE *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

void KEEPINRAM(VIDLine)(const BETALINE *l) {
    if (added - GET(taken) >= JOBS) { _Wake();while (added - GET(taken) >= JOBS) { } }
    memcpy(&jobs[added % JOBS],l,USED(l));                                          // Only what is used is copied.
    SET(added,added + 1);
    if (added - GET(taken) >= WAKE_AT) _Wake();
}

void VIDEnd(void) { _Wake(); }
bool KEEPINRAM(VIDReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (!VIDReady()) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = _Allocate(JOBS * sizeof(BETALINE));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

/**
 * @brief      Before a frame's lines.
 *
 * @param[in]  isNew  They aren't where the last frame's were, so clear it all
 */
void KEEPINRAM(VIDBegin)(bool isNew) {
    static BETALINE start;
    start.rows = 0;start.words = isNew ? 1 : 0;
    VIDLine(&start);
}

bool VIDInitialise(void) {
    seen = _Allocate(DSP_HEIGHT * sizeof(BETALINE));
    _MakeColours();
    return seen != NULL && _QueueInitialise();
}

void VIDRedraw(void) { redraw = true; }
