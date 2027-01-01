// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beta_disk.c
//      Purpose :   Disks : the WD2797, and the files
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      PIA 1's port A chooses the drive (bits 0 and 1, the other way up), and the density (bit 6 for single). The side is in the
//      controller's commands. Each byte is the DMA CPU's FIRQ.
//
//      OS-9's disks are double density, with 16 sectors of 256 bytes numbered from 0, but for the first track, which is single,
//      with 10. The files :
//
//          DMK         A header of 16 bytes, then all that is on each track, after a table of 128 bytes. A single density byte is
//                      there twice, unless the header says not
//          HFE         "HXCPICFE" : what a real disk's head had. Each side's cells in turn, 256 bytes of them at a time, the lowest
//                      bit first. MFM's are as they are ; FM's are twice as far apart. Only read
//          Others      Only the sectors, 10 for the first track and 16 for each of the others. OS-9 says in the first of them how
//                      many sides there are ; if it is all zeros, there are two
//

#include <stdlib.h>
#include <string.h>
#include "beta_module.h"
#include "storage_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define SECTOR_SIZE     (256)
#define SECTORS         (16)
#define FIRST_SECTORS   (10)                                                        // On a single density track
#define TRACK_DATA      (SECTORS * SECTOR_SIZE)
#define TRACK_SIZE      (6272)
#define TABLE           (128)                                                       // DMK's, on each track
#define DMK_HEADER      (16)
#define HFE_BLOCK       (512)                                                       // Half of it for each side
#define HFE_RATE        (250)                                                       // Thousands of bits a second, about
#define DMK_ONE_SIDE    (0x10)
#define DMK_ONCE        (0x40)                                                      // Its single density bytes are there once.
#define DMK_DOUBLE      (0x8000)                                                    // In its table : the sector is double density
#define MOST_DATA       (2 * 1024 * 1024)
#define SAVE_FRAMES     (60)

#define SELECT_DRIVE    (0x03)
#define SELECT_SINGLE   (0x40)

static char where[BETA_DRIVES][FS_MAXFILENAMESIZE+1];
static struct { bool isDMK,isOnce,hasShortFirst,isReadOnly; } kind[BETA_DRIVES];

const char *DSKWhere(int drive) { return where[drive]; }
bool DSKIsBusy(void) { return FDCIsBusy(&beta.fdc); }

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

// *******************************************************************************************
//
//                                          Tracks
//
// *******************************************************************************************

static uint8_t *_Fill(uint8_t *p,uint8_t d,int count) { memset(p,d,count);return p + count; }

static uint8_t *_EndBlock(const uint8_t *from,uint8_t *p) {                         // Its CRC, from its mark
    uint16_t crc = 0xFFFF;
    for (;from < p;from++) {
        crc ^= *from << 8;
        for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
    }
    *p++ = crc >> 8;*p++ = crc;
    return p;
}

static void _MakeTrack(uint8_t *to,const uint8_t *sectors,int track,int side,bool isSingle) {
    const uint8_t gap = isSingle ? 0xFF : 0x4E;
    const int size = isSingle ? TRACK_SIZE / 2 : TRACK_SIZE;
    uint8_t *p = _Fill(to,gap,isSingle ? 30 : 60),*from;
    for (int s = 0;s < (isSingle ? FIRST_SECTORS : SECTORS);s++) {
        p = _Fill(p,0,isSingle ? 6 : 12);from = p;
        if (!isSingle) p = _Fill(p,0xA1,3);
        *p++ = 0xFE;*p++ = track;*p++ = side;*p++ = s;*p++ = 1;
        p = _EndBlock(from,p);
        p = _Fill(p,gap,isSingle ? 11 : 22);p = _Fill(p,0,isSingle ? 6 : 12);from = p;
        if (!isSingle) p = _Fill(p,0xA1,3);
        *p++ = 0xFB;memcpy(p,sectors + s * SECTOR_SIZE,SECTOR_SIZE);
        p = _EndBlock(from,p + SECTOR_SIZE);
        p = _Fill(p,gap,isSingle ? 10 : 50);
    }
    _Fill(p,gap,to + size - p);
}

/**
 * @brief      Where the next mark is, or -1. A single density one is a byte like any other, so must follow a 0, and an ID's
 *             must have its CRC.
 */
static int _NextMark(const uint8_t *b,int at,int size,bool isSingle) {
    for (;at + 7 < size;at++) {
        if (!isSingle) { if (b[at] == 0xA1 && b[at + 1] == 0xA1 && b[at + 2] == 0xA1 && b[at + 3] != 0xA1) return at + 3; }
        else if (at > 0 && b[at - 1] == 0 && b[at] == 0xFE) {
            uint8_t id[8];
            memcpy(id,b + at,5);_EndBlock(id,id + 5);
            if (memcmp(id + 5,b + at + 5,2) == 0) return at;
        } else if (at > 0 && b[at - 1] == 0 && (b[at] == 0xFB || b[at] == 0xF8)) return at;
    }
    return -1;
}

static void _TakeTrack(uint8_t *sectors,const uint8_t *b,int size,bool isSingle) {  // Get the sectors back
    int sector = -1;
    for (int at = 0;(at = _NextMark(b,at,size,isSingle)) >= 0;) {
        if (b[at] == 0xFE) { sector = b[at + 3];at += 7; }
        else if (sector >= 0 && sector < SECTORS && at + 1 + SECTOR_SIZE <= size) {
            memcpy(sectors + sector * SECTOR_SIZE,b + at + 1,SECTOR_SIZE);
            at += 1 + SECTOR_SIZE;sector = -1;
        } else at++;
    }
}

// *******************************************************************************************
//
//                                         The files
//
// *******************************************************************************************

static uint8_t *_Track(const FDCDISK *d,int n) {                                    // The nth in the file
    return d->data + ((n % d->sides) * d->tracks + n / d->sides) * d->trackSize;
}
static bool *_Single(FDCDISK *d,int n) { return &d->singles[n % d->sides][n / d->sides]; }
static int _Start(int n,bool hasShortFirst) { return (n * SECTORS - ((hasShortFirst && n > 0) ? SECTORS - FIRST_SECTORS : 0)) * SECTOR_SIZE; }

/**
 * @brief      A track, as DMK has it : the table of where the IDs are, then everything.
 */
static void _MakeDMK(uint8_t *to,const uint8_t *b,int size,bool isSingle,bool isOnce) {
    int n = 0;
    memset(to,0,TABLE);
    const int each = (isSingle && !isOnce) ? 2 : 1,used = isSingle ? size / 2 : size;
    for (int at = 0;(at = _NextMark(b,at,used,isSingle)) >= 0 && n < TABLE / 2;at++) if (b[at] == 0xFE) {
        const int place = (at * each + TABLE) | (isSingle ? 0 : DMK_DOUBLE);
        to[n * 2] = place;to[n * 2 + 1] = place >> 8;
        n++;
    }
    to += TABLE;
    memset(to,isSingle ? 0xFF : 0x4E,size);
    for (int i = 0;i < used;i++) for (int k = 0;k < each;k++) *to++ = b[i];
}

/**
 * @brief      And from it. If most of its sectors are single density, all of the track is.
 */
static bool _FromDMK(uint8_t *to,const uint8_t *from,int size,bool isOnce) {
    int singles = 0,doubles = 0;
    for (int i = 0;i < TABLE;i += 2) {
        const int place = from[i] | (from[i + 1] << 8);
        if (place == 0) break;
        const int at = place & 0x3FFF;                                              // (Junk from before is ignored.)
        if (at < TABLE || at >= size + TABLE || from[at] != 0xFE) continue;
        if (place & DMK_DOUBLE) doubles++; else singles++;
    }
    from += TABLE;
    if (singles <= doubles) { memcpy(to,from,size);return false; }
    memset(to,0xFF,size);
    for (int i = 0;i < size / 2;i++) to[i] = from[isOnce ? i : i * 2];
    return true;
}

static void _Save(int drive) {
    FDCDISK *d = &beta.fdc.disk[drive];
    if (d->data == NULL || kind[drive].isReadOnly) return;
    const int all = d->tracks * d->sides;
    bool isChanged = false,ok = true;
    for (int i = 0;i < all;i++) isChanged |= d->isChanged[i % d->sides][i / d->sides];
    if (!isChanged) return;
    uint8_t *data = _Allocate(d->trackSize + TABLE);
    const int32_t h = (data == NULL) ? -1 : FSOpenMode(where[drive],FSMODE_READ | FSMODE_WRITE);
    for (int i = 0;i < all && h >= 0 && ok;i++) {
        if (!d->isChanged[i % d->sides][i / d->sides]) continue;
        const bool isSingle = *_Single(d,i),isShort = kind[drive].hasShortFirst && i == 0;
        int size = d->trackSize + TABLE,at = DMK_HEADER + i * size;
        if (kind[drive].isDMK) _MakeDMK(data,_Track(d,i),d->trackSize,isSingle,kind[drive].isOnce);
        else {
            size = isShort ? FIRST_SECTORS * SECTOR_SIZE : TRACK_DATA;at = _Start(i,kind[drive].hasShortFirst);
            memset(data,0,TRACK_DATA);
            _TakeTrack(data,_Track(d,i),isSingle ? d->trackSize / 2 : d->trackSize,isSingle);
        }
        ok = FSSeek(h,at) >= 0 && FSWrite(h,data,size) == size;
    }
    if (h >= 0) FSClose(h);
    free(data);
    if (h < 0 || !ok) { LOG("Can't write to %s",where[drive]);d->isProtected = true; }
    memset(d->isChanged,0,sizeof(d->isChanged));
}

static inline int _Cell(const uint8_t *b,int side,int at) {                         // One of a side's, in an .hfe
    const int n = at >> 3;
    return (b[(n / (HFE_BLOCK / 2)) * HFE_BLOCK + side * (HFE_BLOCK / 2) + n % (HFE_BLOCK / 2)] >> (at & 7)) & 1;
}

/**
 * @brief      Look for a mark, from here on. Each has a clock missing, so nothing else is like it.
 *
 * @return     The cell after it, or -1
 */
static int _HFEMark(const uint8_t *b,int side,int count,int from,bool isSingle,uint8_t *mark) {
    uint32_t last = 0;
    for (int i = from;i < count;i++) {
        last = (last << 1) | _Cell(b,side,i);
        if (!isSingle) { if ((last & 0xFFFF) == 0x4489) { *mark = 0xA1;return i + 1; } continue; }
        if (last == 0xAA222AA8 || last == 0xAA2228AA || last == 0xAA222888) {        // $FE, $FB and $F8, with the clock $C7
            *mark = (last == 0xAA222AA8) ? 0xFE : (last == 0xAA2228AA) ? 0xFB : 0xF8;
            return i + 1;
        }
    }
    return -1;
}

/**
 * @brief      A track of an .hfe, as bytes. It starts just before an ID, so that no sector is in two halves.
 *
 * @return     It is single density
 */
static bool _FromHFE(uint8_t *to,const uint8_t *b,int side,int count,int size) {
    uint8_t mark;
    int marks[2] = { 0,0 };
    for (int s = 0;s < 2;s++) for (int at = 0;(at = _HFEMark(b,side,count,at,s != 0,&mark)) >= 0;) marks[s]++;
    const bool isSingle = marks[1] * 3 > marks[0];                                  // (Double density has three together.)
    const int each = isSingle ? 32 : 16,step = isSingle ? 4 : 2,most = isSingle ? size / 2 : size;
    memset(to,isSingle ? 0xFF : 0x4E,size);
    if (marks[0] + marks[1] == 0) return false;
    int start = -1;
    for (int at = 0;start < 0 && (at = _HFEMark(b,side,count,at,isSingle,&mark)) >= 0;) {
        if (isSingle) { if (mark == 0xFE) start = at - each;continue; }
        int d = 0;
        for (int i = 0;i < 8 && at + i * 2 + 1 < count;i++) d = (d << 1) | _Cell(b,side,at + i * 2 + 1);
        if (d == 0xFE) start = at - each * 3;
    }
    if (start < 0) return isSingle;
    int n = 0;
    uint32_t last = 0;
    uint8_t *begin = to;
    memset(to,0,isSingle ? 6 : 12);to += isSingle ? 6 : 12;
    for (int i = 0,left = each,d = 0;i < count && to < begin + most;i++) {
        const int bit = _Cell(b,side,(start + i) % count);
        last = (last << 1) | bit;
        left--;
        if (left % step == (isSingle ? 1 : 0)) d = (d << 1) | bit;
        bool isMark = false;
        if (!isSingle && (last & 0xFFFF) == 0x4489) { d = 0xA1;isMark = true; }
        if (isSingle && (last == 0xAA222AA8 || last == 0xAA2228AA || last == 0xAA222888)) {
            d = (last == 0xAA222AA8) ? 0xFE : (last == 0xAA2228AA) ? 0xFB : 0xF8;isMark = true;
            if (n >= 3) to[-1] = to[-2] = to[-3] = 0;                               // There were, but not in step.
        }
        if (left == 0 || isMark) { *to++ = d;left = each;d = 0;n++; }
    }
    return isSingle;
}

static void _Put(uint8_t *p,uint32_t v,int bytes) { while (bytes-- > 0) { p[bytes] = v;v >>= 8; } }

/**
 * @brief      Make an empty disk's file, as OS-9 formats one : what it is, a map of what is used, and the directory.
 */
bool DSKCreate(const char *name) {
    enum { TRACKS = 80,SIDES = 2,TOTAL = TRACKS * SIDES * SECTORS - (SECTORS - FIRST_SECTORS),MAP = 1,MAP_SIZE = (TOTAL + 7) / 8 };
    enum { ROOT = MAP + (MAP_SIZE + SECTOR_SIZE - 1) / SECTOR_SIZE,ROOT_SECTORS = 7,USED = ROOT + 1 + ROOT_SECTORS,ENTRY = 32 };
    static const uint8_t made[5] = { 86,1,1,0,0 };                                  // A date : it must have one.
    static uint8_t sector[SECTOR_SIZE];
    const int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_CREATE | FSMODE_WRITE) : -1;
    bool ok = h >= 0;
    for (int s = 0;s < TOTAL && ok;s++) {
        memset(sector,0,sizeof(sector));
        if (s == 0) {
            _Put(sector,TOTAL,3);sector[3] = SECTORS;_Put(sector + 4,MAP_SIZE,2);_Put(sector + 6,1,2);_Put(sector + 8,ROOT,3);
            sector[13] = 0xFF;_Put(sector + 14,0x4E45,2);sector[16] = 7;_Put(sector + 17,SECTORS,2); // Who can use it, a number, both sides of 96 tracks an inch
            memcpy(sector + 26,made,sizeof(made));memcpy(sector + 31,"Ne\xF7",3);
        }
        if (s >= MAP && s < ROOT) for (int i = 0;i < SECTOR_SIZE * 8;i++) {         // A bit for each, 1 if it's used or isn't there
            const int which = (s - MAP) * SECTOR_SIZE * 8 + i;
            if (which < USED || which >= TOTAL) sector[i >> 3] |= 0x80 >> (i & 7);
        }
        if (s == ROOT) {
            sector[0] = 0xBF;memcpy(sector + 3,made,sizeof(made));sector[8] = 2;_Put(sector + 9,ENTRY * 2,4);
            memcpy(sector + 13,made,3);_Put(sector + 16,ROOT + 1,3);_Put(sector + 19,ROOT_SECTORS,2);
        }
        if (s == ROOT + 1) {
            sector[0] = '.';sector[1] = '.' | 0x80;_Put(sector + 29,ROOT,3);sector[ENTRY] = '.' | 0x80;_Put(sector + ENTRY + 29,ROOT,3);
        }
        ok = FSWrite(h,sector,SECTOR_SIZE) == SECTOR_SIZE;
    }
    if (h >= 0) ok = FSClose(h) >= 0 && ok;
    return ok;
}

bool DSKInsertData(int drive,const char *name,const uint8_t *data,int size) {
    static FDCDISK new;                                                             // (Too big for the stack)
    FDCDISK *d = &beta.fdc.disk[drive];
    bool isDMK = false,isOnce = false,isShort = false,isHFE = false;
    memset(&new,0,sizeof(new));
    if (name[0] != '\0') {
        const int length = (size > DMK_HEADER) ? data[2] | (data[3] << 8) : 0;
        if (size > HFE_BLOCK * 2 && memcmp(data,"HXCPICFE",8) == 0) {
            const int rate = data[12] | (data[13] << 8),list = (data[18] | (data[19] << 8)) * HFE_BLOCK;
            isHFE = true;
            new.tracks = data[9];new.sides = data[10];new.trackSize = TRACK_SIZE;new.isProtected = true;
            if (new.tracks < 1 || new.sides < 1 || new.sides > 2 || rate < HFE_RATE - 25 || rate > HFE_RATE + 25 || list + new.tracks * 4 > size) return false;
        } else if (length > TABLE + 1000 && length <= 0x4000 && data[1] > 0 && data[1] <= FDC_MOST_TRACKS &&
            (data[0] == 0 || data[0] == 0xFF) && size % length == DMK_HEADER && size >= DMK_HEADER + data[1] * length * ((data[4] & DMK_ONE_SIDE) ? 1 : 2)) {
            isDMK = true;isOnce = (data[4] & DMK_ONCE) != 0;
            new.tracks = data[1];new.sides = (data[4] & DMK_ONE_SIDE) ? 1 : 2;new.trackSize = length - TABLE;new.isProtected = data[0] == 0xFF;
        } else {
            if (size < TRACK_DATA || size % SECTOR_SIZE != 0) return false;
            const int sectors = size / SECTOR_SIZE;
            if (data[3] == 18 && data[0x12] == 18) return false;                    // OS-9 says that it has 18, which this can't be.
            const bool isBlank = (data[0] | data[1] | data[2] | data[3]) == 0;       // OS-9 formats disks on both sides.
            new.sides = (isBlank || (data[0x10] & 1) || sectors > FDC_MOST_TRACKS * SECTORS) ? 2 : 1;
            isShort = true;
            new.tracks = (sectors + (isShort ? SECTORS - FIRST_SECTORS : 0) + SECTORS * new.sides - 1) / (SECTORS * new.sides);
            new.trackSize = TRACK_SIZE;
        }
        if (new.tracks > FDC_MOST_TRACKS || size > MOST_DATA) return false;
        new.isMixed = true;
        new.data = _Allocate(new.sides * new.tracks * new.trackSize);
        uint8_t *sectors = _Allocate(TRACK_DATA);
        if (new.data == NULL || sectors == NULL) { free(new.data);free(sectors);return false; }
        for (int i = 0;i < new.tracks * new.sides;i++) {
            if (isHFE) {
                const uint8_t *t = data + (data[18] | (data[19] << 8)) * HFE_BLOCK + i / new.sides * 4;
                const int at = (t[0] | (t[1] << 8)) * HFE_BLOCK,bytes = t[2] | (t[3] << 8);
                if (at + bytes <= size) *_Single(&new,i) = _FromHFE(_Track(&new,i),data + at,i % new.sides,bytes / 2 * 8,TRACK_SIZE);
                continue;
            }
            if (isDMK) {
                *_Single(&new,i) = _FromDMK(_Track(&new,i),data + DMK_HEADER + i * (new.trackSize + TABLE),new.trackSize,isOnce);
                continue;
            }
            const bool isSingle = isShort && i == 0;
            const int at = _Start(i,isShort),left = (at < size) ? size - at : 0;
            memset(sectors,0xE5,TRACK_DATA);
            if (left > 0) memcpy(sectors,data + at,(left > TRACK_DATA) ? TRACK_DATA : left);
            *_Single(&new,i) = isSingle;
            _MakeTrack(_Track(&new,i),sectors,i / new.sides,i % new.sides,isSingle);
        }
        if (isDMK && !new.singles[0][0] && _NextMark(new.data,0,new.trackSize,false) >= 0) { // OS-9's, copied by something that lost
            _TakeTrack(sectors,new.data,new.trackSize,false);                       // that its first track is single density
            if (((sectors[1] << 8) | sectors[2]) % SECTORS == FIRST_SECTORS && sectors[3] == SECTORS) {
                new.singles[0][0] = true;
                _MakeTrack(new.data,sectors,0,0,true);
            }
        }
        free(sectors);
    }
    _Save(drive);
    if (FDCIsBusy(&beta.fdc)) FDCReset(&beta.fdc);                                  // (It has a pointer to the old one.)
    free(d->data);
    *d = new;
    kind[drive].isDMK = isDMK;kind[drive].isOnce = isOnce;kind[drive].hasShortFirst = isShort;kind[drive].isReadOnly = isHFE;
    snprintf(where[drive],sizeof(where[drive]),"%s",name);
    return true;
}

bool DSKInsert(int drive,const char *name) {
    if (name[0] == '\0') return DSKInsertData(drive,"",NULL,0);
    const int32_t h = STGIsAvailable() ? FSOpenMode((char *)name,FSMODE_READ) : -1;
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    uint8_t *data = (size > 0 && size <= MOST_DATA) ? _Allocate(size) : NULL;
    const bool ok = data != NULL && FSRead(h,data,size) == size;
    FSClose(h);
    const bool isIn = ok && DSKInsertData(drive,name,data,size);
    free(data);
    FSOBJECTINFO info;
    if (isIn && FSStatus((char *)name,&info) == 0 && info.isProtected) beta.fdc.disk[drive].isProtected = true;
    return isIn;
}

void DSKUpdate(void) {
    static int quiet = 0;
    quiet = FDCIsBusy(&beta.fdc) ? 0 : quiet + 1;
    if (quiet == SAVE_FRAMES) DSKSave();
}
void DSKSave(void) { for (int i = 0;i < BETA_DRIVES;i++) _Save(i); }

// *******************************************************************************************
//
//                                       The controller
//
// *******************************************************************************************

static inline int64_t _Time(int64_t cycles) { return cycles * 4 / 7; }              // Microseconds, at 1.75MHz

void DSKReset(void) {
    DSKSave();
    beta.fdc.is2797 = beta.fdc.isFM = true;
    FDCReset(&beta.fdc);
}

void KEEPINRAM(DSKSelect)(uint8_t pins) {
    FDC *f = &beta.fdc;
    const int drive = ~pins & SELECT_DRIVE;
    const bool isSingle = (pins & SELECT_SINGLE) != 0;
    if (drive == f->drive && isSingle == f->isSingle) return;
    FDCRun(f,_Time(BTANow()));
    f->drive = drive;f->isSingle = isSingle;
}

/**
 * @brief      Do what it has to by now.
 *
 * @return     Cycles until it next has something to do
 */
int KEEPINRAM(DSKRun)(int64_t now) {
    FDC *f = &beta.fdc;
    if (!FDCIsBusy(f)) return BETA_LINE * 2;
    const int64_t us = _Time(now);
    FDCRun(f,us);
    BTADiskLines();
    const int64_t left = FDCNext(f) - us;
    return (left > 100) ? BETA_LINE * 2 : (left <= 0) ? 1 : (int)left * 7 / 4 + 1;
}

uint8_t KEEPINRAM(DSKRead)(int reg,int64_t now) { return FDCRead(&beta.fdc,reg,_Time(now)); }
void KEEPINRAM(DSKWrite)(int reg,uint8_t data,int64_t now) { FDCWrite(&beta.fdc,reg,data,_Time(now)); }
