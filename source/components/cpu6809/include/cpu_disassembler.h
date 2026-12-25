// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_disassembler.h
//      Purpose :   6809 disassembler.
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>

typedef uint8_t (*CPUPEEKFUNCTION)(uint16_t address);                               // Reads a byte, with no side effects.

int CPUDisassemble(uint16_t address,char *buffer,CPUPEEKFUNCTION reader);           // One instruction, returns its length.
