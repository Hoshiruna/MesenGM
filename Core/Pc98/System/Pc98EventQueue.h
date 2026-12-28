#pragma once
#include <stdint.h>

// IDs and deadlines follow the PC-98 hardware state format.
enum
{
	NEVENT_MAXCLOCK = 0x400000,
};

/**
 * NEvent ID
 */
enum tagNEventId
{
	NEVENT_FLAMES = 0,
	NEVENT_ITIMER = 1,
	NEVENT_BEEP = 2,
	NEVENT_RS232C = 3,
	NEVENT_MUSICGEN = 4,
	NEVENT_FMTIMERA = 5,
	NEVENT_FMTIMERB = 6,
	NEVENT_FMTIMER2A = 7,
	NEVENT_FMTIMER2B = 8,
	NEVENT_MOUSE = 13,
	NEVENT_KEYBOARD = 14,
	NEVENT_MIDIWAIT = 15,
	NEVENT_MIDIINT = 16,
	NEVENT_PICMASK = 17,
	NEVENT_S98TIMER = 18,
	NEVENT_CS4231 = 19,
	NEVENT_GDCSLAVE = 20,
	NEVENT_FDBIOSBUSY = 21,
	NEVENT_FDCINT = 22,
	NEVENT_PC9861CH1 = 23,
	NEVENT_PC9861CH2 = 24,
	NEVENT_86PCM = 25,
	NEVENT_SASIIO = 26,
	NEVENT_SCSIIO = 27,
	NEVENT_CDWAIT = 28,
	NEVENT_CT1741 = 29,
	NEVENT_FDCSTATE = 32,
	NEVENT_HRTIMER = 34,
	/* ---- */
	NEVENT_MAXEVENTS = 35
};
typedef enum tagNEventId NEVENTID;

enum
{
	NEVENT_ENABLE = 0x0001,
	NEVENT_SETEVENT = 0x0002,
	NEVENT_WAIT = 0x0004
};

/**
 * event position
 */
enum tagNEventPosition
{
	NEVENT_RELATIVE = 0, /*!< relative */
	NEVENT_ABSOLUTE = 1 /*!< absolute */
};
typedef enum tagNEventPosition NEVENTPOSITION; /*!< the defines of position */

struct _neventitem;
typedef struct _neventitem _NEVENTITEM;
typedef struct _neventitem* NEVENTITEM;
typedef void (*NEVENTCB)(NEVENTITEM item);

struct _neventitem
{
	int32_t clock;
	uint32_t flag;
	NEVENTCB proc;
	intptr_t userData;
};

typedef struct
{
	unsigned int readyevents;
	unsigned int waitevents;
	NEVENTID level[NEVENT_MAXEVENTS];
	NEVENTID waitevent[NEVENT_MAXEVENTS];
	_NEVENTITEM item[NEVENT_MAXEVENTS];
} Pc98EventQueue;
