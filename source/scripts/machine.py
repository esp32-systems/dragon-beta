#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Beta in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the Beta"
GREETING = "BETACONTROL"
ROMS = "dragon-beta"
HAS = "turbo sound network profile load type joy mouse"
FRAME_RATE = 1750000 / (312 * 112)   # 50.08 frames a second
REGISTERS = [ "A","B","X","Y","U","S","DP","CC","PC" ]
JOYSTICK = { "left":1,"right":2,"up":4,"down":8,"fire":16 }
PLAYERS = { "1":"0","2":"1" }
DRIVES = { "0":"0","1":"1","2":"2","3":"3" }
TYPING = (7,13)

@Command("regs [reg=value ...]","show the registers of both 6809s, or change the main one's (A B X Y U S DP CC PC)","memory",(0,MANY))
def Registers(link,storage,words,args):
    SetRegisters(link,words)
    for n,cpu in enumerate(("Main","DMA ")):
        print(cpu," ".join("{0}={1}".format(r,v) for r,v in zip(REGISTERS,link.Command("REGS",n).split())))

@Command("reset [128 | 256 | 512 | 768]","",words = (0,1))
def ResetCommand(link,storage,words,args):
    if words and words[0] not in ("128","256","512","768"): raise ControlError("reset [128 | 256 | 512 | 768]")
    link.Command("RESET",*words)

@Command("resetkey","press the reset button","input")
def ResetkeyCommand(link,storage,words,args):
    link.Command("RESETKEY")
