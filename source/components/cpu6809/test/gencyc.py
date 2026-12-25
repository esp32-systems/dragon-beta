# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      gencyc.py
#       Purpose :   Generates cyc.asm : one of each instruction and mode, to check the cycles
#                   (and the disassembler) against lwasm's listing.
#       Date :      16th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

inh = ("nop sync daa sex abx mul rts nega coma lsra rora asra asla rola deca inca "
       "tsta clra negb comb lsrb rorb asrb aslb rolb decb incb tstb clrb swi swi2 "
       "swi3").split()
idx = [",x", ",y+", ",u++", ",-s", ",--x", "5,x", "-16,y", "100,u", "-1000,s", "a,x", "b,y", "d,u", "*+20,pcr", "*+2000,pcr",
       "[,x]", "[,y++]", "[,--u]", "[10,s]", "[1000,x]", "[a,y]", "[b,u]", "[d,s]", "[*+20,pcr]", "[*+2000,pcr]", "[$1234]"]
mem = "neg com lsr ror asr asl rol dec inc tst clr jmp".split()
acc8 = "suba cmpa sbca anda bita lda eora adca ora adda subb cmpb sbcb andb bitb ldb eorb adcb orb addb".split()
st8 = "sta stb".split()
acc16 = "subd addd cmpx ldx ldd ldu cmpd cmpy ldy lds cmpu cmps".split()
st16 = "stx std stu sty sts".split()
out = [" opt c"," org $1000"]
for i in inh: out.append(" " + i)
for m in mem:
    out += [" %s <$20" % m," %s >$E000" % m] + [" %s %s" % (m,x) for x in idx]
for m in acc8:
    out += [" %s #1" % m," %s <$20" % m," %s >$E000" % m] + [" %s %s" % (m,x) for x in idx]
for m in st8 + st16 + ["jsr","leax","leay","leas","leau"]:
    out += [" %s %s" % (m,x) for x in idx]
    if not m.startswith("lea"): out += [" %s <$20" % m," %s >$E000" % m]
for m in acc16:
    out += [" %s #1000" % m," %s <$20" % m," %s >$E000" % m] + [" %s %s" % (m,x) for x in idx]
for m in "pshs puls pshu pulu".split():
    out += [" %s a" % m," %s a,b,x,y,dp,cc" % m," %s pc,x" % m]
out += [" pshs u"," pulu s"]
for r in "tfr exg".split():
    out += [" %s x,y" % r," %s a,b" % r]
out += [" orcc #0"," andcc #$ff"," cwai #$ff"]
for b in "bra brn bhi bls bcc bcs bne beq bvc bvs bpl bmi bge blt bgt ble bsr".split():
    out += [" %s *+10" % b," l%s *+1000" % b]
out += [" org $20"," fcb 1,2,3,4"," org $E000"," fcb 1,2,3,4"]
print("\n".join(out))
