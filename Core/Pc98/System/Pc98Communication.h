#pragma once
#include <compiler.h>
#include <commng.h>

// Only communication devices need host configuration. Mesen owns the UI and input settings.
typedef struct
{
	UINT8 direct;
	UINT8 port;
	UINT8 def_en;
	UINT8 param;
	UINT32 speed;
	char mout[MAX_PATH];
	char min[MAX_PATH];
	char mdl[64];
	char def[MAX_PATH];
} COMCFG;

typedef struct Pc98Communication
{
	UINT8 jastsnd;
	char MIDIDEV[2][MAX_PATH];
	char MIDIDEVA[2][MAX_PATH];
	char MIDIDEVB[2][MAX_PATH];
	COMCFG mpu;
	COMCFG smpuA;
	COMCFG smpuB;
	COMCFG com[3];
} Pc98Communication;
