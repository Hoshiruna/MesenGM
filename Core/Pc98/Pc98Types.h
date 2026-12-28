#pragma once
#include <stdint.h>

enum
{
	Pc98Pitch = 800,
	Pc98Rows = 600,
	Pc98AudioFrames = 4096,
	Pc98Rate = 44100,
	Pc98MemorySize = 0x110000,
	Pc98MaxState = 160 * 1024 * 1024,
	Pc98MaxDiskState = 128 * 1024 * 1024,
	Pc98MaxSnapshot = Pc98MaxState + Pc98MaxDiskState + 3 * 1024 * 1024
};

typedef struct
{
	uint32_t eax, ebx, ecx, edx, esi, edi, esp, ebp, eip;
	uint32_t cs, ds, es, fs, gs, ss, eflags, csBase, cr0, cycles;
} Pc98Registers;

struct Pc98Frame
{
	uint16_t pixels[Pc98Pitch * Pc98Rows];
	int16_t audio[Pc98AudioFrames * 2];
	uint32_t width, height, samples;
	uint32_t clocks, clockRate, lines;
};
