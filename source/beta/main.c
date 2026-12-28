// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Dragon Beta emulator
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Options, on the PC :
//
//          -load <file>        A disk (from the PC, not the storage), and start it
//          -0 -1 -2 -3 <path>  A disk on the storage, in that drive
//          -memory <k>         128, 256, 512 or 768
//          -turbo              The CPUs as fast as they will go
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the RAM when it closes
//          -samples <file>     Save the sound : 16 bits, two channels, 48000Hz
//          -debug              Start stopped, in the debugger (Scroll Lock)
//          -type <text>        Type this once it has started. \n is ENTER
//

#include "dragonbeta.h"
#include "beta_module.h"
#include "control_module.h"
#include "network_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define FLAT_OUT_US     (14000)
#define REPORT_FRAMES   (500)
#define MOST_LOADED     (4 * 1024 * 1024)

static ROMFILE roms[BETA_ROMS + 1] = { { "beta_boot.rom",BETA_ROM_SIZE },{ "beta_char.rom",0x2000 },{ NULL } }; // In BETAROM's order

static int speed = -1;
static FILE *samples = NULL;                                                        // -samples
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL;
static const char *typeText = NULL,*loadFile = NULL;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-turbo") == 0) BTASetTurbo(true);
        if (value == NULL) continue;
        if (strcmp(option,"-memory") == 0) BTASetMemory(atoi(value));
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (option[0] == '-' && option[1] >= '0' && option[1] < '0' + BETA_DRIVES && option[2] == '\0' && !DSKInsert(option[1] - '0',value)) LOG("%s can't be used as a disk",value);
        if (strcmp(option,"-samples") == 0) samples = fopen(value,"wb");
    }
}

/**
 * @brief      -load : a disk, from the PC.
 */
static bool _Load(void) {
    FILE *f = fopen(loadFile,"rb");
    uint8_t *data = (f == NULL) ? NULL : malloc(MOST_LOADED);
    const int size = (data == NULL) ? 0 : (int)fread(data,1,MOST_LOADED,f);
    if (f != NULL) fclose(f);
    if (size == 0) { free(data);LOG("%s can't be loaded",loadFile);return false; }
    const char *name = strrchr(loadFile,'/');
    char where[FS_MAXFILENAMESIZE+1];
    snprintf(where,sizeof(where),"/%s",(name == NULL) ? loadFile : name + 1);
    const bool isIn = DSKInsertData(0,where,data,size);
    free(data);
    if (!isIn) LOG("%s can't be used as a disk",loadFile);
    return isIn;
}

static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    VIDRedraw();BTARunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    fwrite(beta.ram,1,BTAGetMemory() * 1024,f);
    return fclose(f) == 0;
}

/**
 * @brief      -samples : a frame's.
 */
static void _SaveSamples(void) {
    static int16_t buffer[2 * 1000];
    static uint32_t part = 0;
    part += (uint32_t)SNDGetSampleFrequency() * (BETA_FRAME_US / 8);
    const int count = part / 125000;
    part %= 125000;
    AUDFill(buffer,count);
    fwrite(buffer,4,count,samples);
}

int MAINPROGRAM(void) {
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!BTAInitialise()) { LOG("Not enough memory");return 1; }
    if (!ROMLoad("dragon-beta",roms,CTLUpdate)) return 1;
    BTASetROMs(roms);
    const bool hasSound = AUDInitialise(SNDGetSampleFrequency());
    INPInitialise();
    #ifdef CPU_DEBUGGER
    BTASetIdle(CTLUpdate);
    #endif
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (hasSound && samples == NULL) SNDSetSource(AUDFill);
    if (loadFile != NULL && !_Load()) return 1;
    INPRestart();
    if (typeText != NULL) INPTypeWhenReady(typeText);
    if (speed >= 0) BTASetSpeed(speed);
    LOG("Beta started");
    BETASTATISTICS *s = BTAGetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (BTAUpdate()) {
            INPFrame();
            if (samples != NULL) _SaveSamples();
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (s->frames % REPORT_FRAMES == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of %d drawn, %dus out of step",
                    (int)((s->busy - last.busy) * 100 / ((uint64_t)REPORT_FRAMES * BTAFrameTime())),
                    (int)(s->drawn - last.drawn),REPORT_FRAMES,s->outOfStep);
                last = *s;
            }
            if (enough || BTAGetSpeed() != 0 || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    DSKSave();
    if (samples != NULL) fclose(samples);
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
