// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_sound.c
//      Purpose :   The sound : a level that the CPU changes, played by core 1
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each change of the level is queued with its time, on core 0. Core 1 makes each sample the average of the level over its
//      time, a little behind. (From coco-dragon's coco_sound.c.)
//
//      The sound's clock and the machine's are not quite the same, so the cycles in each sample are changed a little to stay
//      the same time behind.
//

#include <stdlib.h>
#include "common_module.h"
#include "beta_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define EVENTS          (8192)                                                      // A power of 2
#define CLOCK           (BETA_CLOCK)
#define PLAY_BEHIND     (CLOCK / 1000 * 36)                                         // Cycles. More than a frame and a block
#define PLAY_MOST       (CLOCK / 1000 * 120)                                        // Any more, and miss some out
#define LEVEL           (100.0f)                                                    // Of 255

typedef struct { uint32_t time;int level; } EVENT;

static EVENT *events;
static uint32_t in = 0,out = 0;
static uint32_t machineTime = 0;                                                    // Which core 1 looks at

static int level = 255;                                                             // Core 1's
static uint32_t cyclesPerSample,playTime = 0,playPart = 0;                          // cyclesPerSample is x 65536
static float steady = 255 * LEVEL;                                                  // It is on until something turns it off, so there is no click

#define GET(v)          __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)        __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

bool AUDInitialise(int sampleRate) {
    #ifdef RUNTIME
    events = malloc(sizeof(EVENT) * EVENTS);
    #else
    events = heap_caps_malloc(sizeof(EVENT) * EVENTS,MALLOC_CAP_SPIRAM);
    #endif
    cyclesPerSample = (uint32_t)(65536.0 * CLOCK / sampleRate + 0.5);
    return events != NULL;
}

void KEEPINRAM(AUDSetLevel)(int new,int64_t now) {
    static int was = 255;
    if (new == was || events == NULL || in - GET(out) >= EVENTS) return;            // (Full : it is running flat out.)
    was = new;
    events[in % EVENTS] = (EVENT){ (uint32_t)now,new };
    SET(in,in + 1);
}

void KEEPINRAM(AUDAdvance)(int64_t now) { SET(machineTime,(uint32_t)now); }

/**
 * @brief      The average level from playTime until another time.
 */
static float KEEPINRAM(_Run)(uint32_t until) {
    const uint32_t cycles = until - playTime;
    int64_t total = 0;
    while (out != GET(in)) {
        const EVENT *e = &events[out % EVENTS];
        if ((int32_t)(e->time - until) > 0) break;
        if ((int32_t)(e->time - playTime) > 0) { total += (int64_t)level * (e->time - playTime);playTime = e->time; }
        level = e->level;
        SET(out,out + 1);
    }
    total += (int64_t)level * (until - playTime);
    playTime = until;
    return (cycles == 0) ? (float)level : (float)total / (float)cycles;
}

static void KEEPINRAM(_Make)(int16_t *stereo,int frames,uint32_t step,uint32_t now) {
    for (;frames > 0;frames--) {
        playPart += step;
        const uint32_t cycles = playPart >> 16;
        playPart &= 0xFFFF;
        const bool isRunning = (int32_t)(now - playTime) > (int32_t)cycles;         // (Stopped : the same level goes on.)
        const float y = (isRunning ? _Run(playTime + cycles) : (float)level) * LEVEL;
        steady += (y - steady) * 0.0005f;                                           // Nothing below about 4Hz
        const float x = y - steady;
        const int16_t s = (x > 32767.0f) ? 32767 : (x < -32768.0f) ? -32768 : (int16_t)x;
        *stereo++ = s;*stereo++ = s;
    }
}

void AUDFill(int16_t *stereo,int frames) {
    static float average = PLAY_BEHIND;
    const uint32_t now = GET(machineTime);
    int32_t behind = (int32_t)(now - playTime);
    if (behind > PLAY_MOST || behind < 0) {                                         // Faster than real, or restarted
        _Run(now - PLAY_BEHIND);
        behind = PLAY_BEHIND;average = PLAY_BEHIND;
    }
    average += ((float)behind - average) * 0.02f;
    float change = (average - PLAY_BEHIND) * (0.015f / (PLAY_BEHIND / 2));
    change = (change > 0.015f) ? 0.015f : (change < -0.015f) ? -0.015f : change;
    _Make(stereo,frames,(uint32_t)((float)cyclesPerSample * (1.0f + change)),now);
}
