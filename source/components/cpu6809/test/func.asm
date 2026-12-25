* *******************************************************************************************
*
*       Self checking tests for the 6809 emulation : "make" in this directory runs them.
*       testno ($FF02) is the test it is on, status ($FF01) is 1 if it passed, $FF if not.
*       Writing $FF10 sets the IRQ line, $FF11 FIRQ, and $FF12 pulses NMI.
*
* *******************************************************************************************
status  equ $FF01
testno  equ $FF02
IRQIO   equ $FF10
FIRQIO  equ $FF11
NMIIO   equ $FF12
CC_E equ $80
CC_F equ $40
CC_H equ $20
CC_I equ $10
CC_N equ 8
CC_Z equ 4
CC_V equ 2
CC_C equ 1

TEST    macro
        inc testno
        endm
* check flags : mask, value
ECC     macro
        pshs cc,a
        lda ,s
        anda #\1
        cmpa #\2
        lbne fail
        puls cc,a
        endm
EQA     macro
        cmpa #\1
        lbne fail
        endm
EQB     macro
        cmpb #\1
        lbne fail
        endm
EQD     macro
        cmpd #\1
        lbne fail
        endm
EQX     macro
        cmpx #\1
        lbne fail
        endm
EQY     macro
        cmpy #\1
        lbne fail
        endm
EQU     macro
        cmpu #\1
        lbne fail
        endm
EQM     macro
        pshs a
        lda \1
        cmpa #\2
        lbne fail
        puls a
        endm

        org $1000
start   lds #$7F00
        ldu #$7000
        clr testno
* ---------------- 8 bit arithmetic
        TEST                    ; 1
        lda #$7F
        adda #1
        ECC $2F,CC_H|CC_N|CC_V
        EQA $80
        TEST                    ; 2
        lda #$FF
        adda #1
        ECC $2F,CC_H|CC_Z|CC_C
        TEST                    ; 3
        andcc #0
        lda #$10
        suba #$20
        ECC $0F,CC_N|CC_C
        EQA $F0
        TEST                    ; 4
        lda #$80
        suba #1
        ECC $0F,CC_V
        EQA $7F
        TEST                    ; 5
        orcc #CC_C
        lda #$10
        adca #$10
        EQA $21
        orcc #CC_C
        lda #$10
        sbca #$01
        EQA $0E
        TEST                    ; 6
        ldb #5
        cmpb #5
        ECC $0F,CC_Z
        cmpb #6
        ECC $0F,CC_N|CC_C
* ---------------- unary
        TEST                    ; 7
        lda #$80
        nega
        ECC $0F,CC_N|CC_V|CC_C
        EQA $80
        clra
        nega
        ECC $0F,CC_Z
        TEST                    ; 8
        lda #$55
        coma
        ECC $0F,CC_N|CC_C
        EQA $AA
        TEST                    ; 9
        lda #$81
        lsra
        ECC $0F,CC_C
        EQA $40
        lda #$81
        asra
        ECC $0F,CC_N|CC_C
        EQA $C0
        TEST                    ; 10
        andcc #0
        lda #$81
        rora
        ECC $0F,CC_C
        EQA $40
        orcc #CC_C
        lda #$40
        rola
        ECC $0F,CC_N|CC_V
        EQA $81
        TEST                    ; 11
        lda #$C0
        asla
        ECC $0F,CC_N|CC_C
        EQA $80
        TEST                    ; 12
        lda #$80
        deca
        ECC $0E,CC_V
        lda #$7F
        inca
        ECC $0E,CC_N|CC_V
        TEST                    ; 13
        lda #$33
        sta $2000
        inc $2000
        EQM $2000,$34
        dec $2000
        com $2000
        EQM $2000,$CC
        clr $2000
        ECC $0F,CC_Z
        TEST                    ; 14  DAA
        lda #$19
        adda #$28
        daa
        EQA $47
        lda #$99
        adda #$01
        daa
        ECC $01,CC_C
        EQA $00
        TEST                    ; 15 MUL SEX
        lda #200
        ldb #100
        mul
        EQD 20000
        ldb #$80
        sex
        ECC $0C,CC_N
        EQD $FF80
* ---------------- 16 bit
        TEST                    ; 16
        ldd #$7FFF
        addd #1
        ECC $0F,CC_N|CC_V
        EQD $8000
        subd #$8001
        ECC $0F,CC_N|CC_C
        EQD $FFFF
        ldx #$1234
        cmpx #$1234
        ECC $0F,CC_Z
        TEST                    ; 17 indexed
        ldx #$2000
        lda #$11
        sta ,x+
        lda #$22
        sta ,x+
        ldd #$3344
        std ,x++
        EQX $2004
        lda ,-x
        EQA $44
        ldd ,--x
        EQD $2233
        EQX $2001
        lda -1,x
        EQA $11
        ldy #$1FF0
        lda $11,y
        EQA $22
        lda 256,x
        ldb #2
        lda b,x
        EQA $44
        ldd #1
        lda d,x
        EQA $33
        TEST                    ; 18 indirect, pcr
        ldx #$2010
        stx $2020
        ldy #$1234
        sty $2010
        ldd [$2020]
        EQD $1234
        ldx #$2020
        ldd [,x]
        EQD $1234
        ldd [0,x]
        EQD $1234
        lda pcrdata,pcr
        EQA $5A
        leax pcrdata,pcr
        lda ,x
        EQA $5A
        bra pcrskip
pcrdata fcb $5A
pcrskip
        TEST                    ; 19 stack ops
        lda #1
        ldb #2
        ldx #$3333
        pshs a,b,x
        clra
        clrb
        ldx #0
        puls a,b,x
        EQD $0102
        EQX $3333
        pshu x
        pulu y
        EQY $3333
        clra
        bsr sub0
        EQA $99
        jsr sub1
        lbsr sub1
        bra over0
sub0    lda #$99
        rts
over0
        TEST                    ; 20 TFR/EXG
        ldd #$1234
        tfr d,x
        EQX $1234
        ldx #$5678
        exg d,x
        EQD $5678
        EQX $1234
        lda #$42
        tfr a,dp
        tfr dp,b
        EQB $42
        clra
        tfr a,dp
        ldd #$1234
        tfr a,x                 ; 8 bit to 16 : $FF above A and B
        EQX $FF12
        ldx #$1234
        tfr x,a                 ; 16 bit to 8 : the low byte, for A too
        EQA $34
        lda #$AB
        exg a,x
        EQA $34
        EQX $FFAB
        orcc #$FF
        andcc #$D5
        tfr cc,y                ; CC and DP in both bytes
        EQY $D5D5
        ldd #$1234
        fcb $1F,$60             ; TFR 6,D : no such register
        EQD $FFFF
        TEST                    ; 21 branches
        lda #1
        cmpa #2
        bge fail1
        blt br1
fail1   lbra fail
br1     cmpa #1
        bne fail1
        bgt fail1
        ble br2
        bra fail1
br2     cmpa #0
        bls fail1
        bhi br3
        bra fail1
br3     lda #$80
        cmpa #1
        bvc fail1
        lbvs br4
        lbra fail
br4     lbrn fail
* ---------------- interrupts
        TEST                    ; 22 SWI SWI2 SWI3
        ldd #$1234
        swi
        EQA $55
        EQB $34
        swi2
        EQA $56
        swi3
        EQA $57
        TEST                    ; 23 IRQ via I/O
        clr irqcount
        andcc #~CC_I
        lda #1
        sta IRQIO
        nop
        EQM irqcount,1
        TEST                    ; 24 FIRQ
        clr irqcount
        andcc #~CC_F
        lda #1
        sta FIRQIO
        nop
        EQM irqcount,1
        TEST                    ; 25 NMI and CWAI
        clr irqcount
        sta NMIIO
        nop
        EQM irqcount,1
        orcc #CC_I
        lda #1
        sta IRQIO
        cwai #~CC_I
        EQM irqcount,2
        TEST                    ; 26 SYNC with masked IRQ
        orcc #CC_I
        lda #1
        sta IRQIO
        sync
        clr IRQIO
        TEST                    ; 27 6809 negative tests: pull pc
        ldx #ret38
        pshs x
        puls pc
        lbra fail
ret38
        TEST                    ; 28 LEA, ABX
        ldx #$1000
        leax 5,x
        EQX $1005
        ldb #$FF
        abx
        EQX $1104
        leay -1,x
        EQY $1103
        TEST                    ; 29DAA flags
        lda #$9A
        andcc #~(CC_H|CC_N|CC_Z|CC_V|CC_C)
        daa                     ; $00 with C set : V = C xor bit 7
        ECC $0F,CC_Z|CC_V|CC_C
        EQA 0
        lda #$79
        orcc #CC_V
        andcc #~(CC_H|CC_C)
        daa
        ECC $03,0
        EQA $79
        TEST                    ; 30undefined opcodes do nothing
        ldd #$1234
        fcb $15
        EQD $1234
        TEST                    ; 31FIRQ stacks only PC and CC, E clear
        sts oldstack
        lda #$FF
        sta firqcc
        andcc #~CC_F
        lda #2                  ; the handler saves what it finds
        sta FIRQIO
        nop
        ldd oldstack
        subd firqs
        EQD 3
        EQM firqcc,0
        TEST                    ; 32a masked FIRQ ends SYNC, and is not taken
        clr irqcount
        orcc #CC_F|CC_I
        lda #1
        sta FIRQIO
        sync
        EQM irqcount,0
        clr FIRQIO
        TEST                    ; 33NMI is taken with everything masked, and once
        clr irqcount
        orcc #CC_F|CC_I
        sta NMIIO
        nop
        nop
        EQM irqcount,1
        TEST                    ; 34FIRQ after CWAI finds everything stacked
        clr irqcount
        ldx #$4321
        lda #1
        sta FIRQIO
        cwai #~CC_F
        EQM irqcount,1
        EQX $4321
        EQM firqcc,CC_E
        TEST                    ; 35CMPD CMPY CMPU CMPS
        ldd #$8000
        cmpd #1
        ECC $0F,CC_V
        ldy #5
        cmpy #6
        ECC $0F,CC_N|CC_C
        ldu #$1234
        cmpu #$1234
        ECC $0F,CC_Z
        ldu #$7000
        cmps #$7F00
        ECC $0F,CC_Z
        lbra pass

sub1    lda #$99
        rts

irqcount fcb 0
oldstack fdb 0
firqs   fdb 0
firqcc  fcb 0

swih    lda #$55
        bra swiend
swi2h   lda #$56
        bra swiend
swi3h   lda #$57
swiend  sta 1,s                 ; saved A
        rti

irqh    inc irqcount
        clr IRQIO
        rti
firqh   sts firqs               ; where CC and PC were stacked
        pshs a
        lda 1,s                 ; the stacked CC's E bit
        anda #CC_E
        sta firqcc
        puls a
        inc irqcount
        clr FIRQIO
        rti
nmih    inc irqcount
        rti

fail    lda #$FF
        sta status
        bra *
pass    lda #1
        sta status
        bra *

        org $FFF0
        fdb fail,swi3h,swi2h,firqh,irqh,swih,nmih,start
