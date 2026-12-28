// Device event timing derived from NP2kai nevent.c. See ../Licenses.
#include "compiler.h"
#include <nevent.h>
#include <cpucore.h>
#include <pccore.h>
#include <limits.h>

namespace
{
	void Remove(NEVENTID* list, UINT& count, NEVENTID id)
	{
		for(UINT i = 0; i < count; i++) {
			if(list[i] == id) {
				count--;
				memmove(list + i, list + i + 1, (count - i) * sizeof(*list));
				return;
			}
		}
	}

	// A waiting event may also have a deadline. Dispatch each ID once.
	void AppendWaiting(Pc98EventQueue& queue, NEVENTID id)
	{
		for(UINT i = 0; i < queue.waitevents; i++) {
			if(queue.waitevent[i] == id) {
				return;
			}
		}
		if(queue.waitevents < NEVENT_MAXEVENTS) {
			queue.waitevent[queue.waitevents++] = id;
		}
	}

	void Dispatch()
	{
		auto& queue = pc98->events;
		UINT keep = 0;
		for(UINT i = 0; i < queue.waitevents; i++) {
			const auto id = queue.waitevent[i];
			auto& event = queue.item[id];
			if(event.proc) {
				event.proc(&event);
				if(event.flag & NEVENT_WAIT) {
					queue.waitevent[keep++] = id;
				}
			} else {
				event.flag &= ~NEVENT_WAIT;
			}
			event.flag &= ~NEVENT_SETEVENT;
		}
		queue.waitevents = keep;
	}
}

void nevent_allreset()
{
	pc98->events = {};
}

void nevent_get1stevent()
{
	auto& queue = pc98->events;
	CPU_BASECLOCK = queue.readyevents ? queue.item[queue.level[0]].clock : NEVENT_MAXCLOCK;
	CPU_REMCLOCK = CPU_BASECLOCK;
}

void nevent_progress()
{
	auto& queue = pc98->events;
	CPU_CLOCK += CPU_BASECLOCK;
	SINT32 next = NEVENT_MAXCLOCK;
	UINT keep = 0;
	bool hasFrame = false;
	for(UINT i = 0; i < queue.readyevents; i++) {
		const auto id = queue.level[i];
		auto& event = queue.item[id];
		hasFrame |= id == NEVENT_FLAMES;
		event.clock -= CPU_BASECLOCK;
		if(event.clock > 0) {
			queue.level[keep++] = id;
			if(event.clock < next) {
				next = event.clock;
			}
		} else {
			AppendWaiting(queue, id);
			event.flag = (event.flag | NEVENT_SETEVENT) & ~NEVENT_ENABLE;
		}
	}
	queue.readyevents = keep;
	CPU_BASECLOCK = next;
	CPU_REMCLOCK += next;
	// A callback may schedule another event in this same slice.
	Dispatch();
	if(!hasFrame) {
		pc98->system->status.screendispflag = 0;
	}
}

void nevent_changeclock(UINT32 oldClock, UINT32 newClock)
{
	auto& queue = pc98->events;
	if(!oldClock || !queue.readyevents) {
		return;
	}
	auto scale = [=](SINT32 cycles) {
		const SINT64 value = (static_cast<SINT64>(cycles) * newClock + oldClock / 2) / oldClock;
		if(value > INT_MAX) {
			return INT_MAX;
		}
		return value < INT_MIN ? INT_MIN : static_cast<SINT32>(value);
	};
	for(UINT i = 0; i < queue.readyevents; i++) {
		auto& cycles = queue.item[queue.level[i]].clock;
		if(cycles > 0) {
			cycles = scale(cycles);
			if(cycles == 0) {
				cycles = 1;
			}
		}
	}
	if(CPU_BASECLOCK == CPU_REMCLOCK) {
		nevent_get1stevent();
	} else {
		CPU_BASECLOCK = scale(CPU_BASECLOCK);
		CPU_REMCLOCK = scale(CPU_REMCLOCK);
	}
}

void nevent_reset(NEVENTID id)
{
	auto& queue = pc98->events;
	Remove(queue.level, queue.readyevents, id);
}

void nevent_waitreset(NEVENTID id)
{
	auto& queue = pc98->events;
	Remove(queue.waitevent, queue.waitevents, id);
}

void nevent_set(NEVENTID id, SINT32 cycles, NEVENTCB proc, NEVENTPOSITION position)
{
	auto& queue = pc98->events;
	auto& event = queue.item[id];
	event.proc = proc;
	event.flag = 0;
	// Relative events retain overshoot from the previous deadline.
	event.clock = cycles + (position == NEVENT_ABSOLUTE ? CPU_BASECLOCK - CPU_REMCLOCK : event.clock);
	nevent_reset(id);

	// Keep registration order for equal deadlines.
	UINT index = queue.readyevents;
	while(index > 0 && event.clock < queue.item[queue.level[index - 1]].clock) {
		queue.level[index] = queue.level[index - 1];
		index--;
	}
	queue.level[index] = id;
	queue.readyevents++;
	if(index == 0) {
		CPU_REMCLOCK -= CPU_BASECLOCK - event.clock;
		CPU_BASECLOCK = event.clock;
	}
}

void nevent_setbyms(NEVENTID id, SINT32 ms, NEVENTCB proc, NEVENTPOSITION position)
{
	const UINT64 cycles = static_cast<UINT64>(pc98->system->timing.realclock / 1000) * ms;
	const UINT32 limit = INT_MAX - pc98->system->timing.realclock;
	nevent_set(id, static_cast<SINT32>(cycles > limit ? limit : cycles), proc, position);
}

BOOL nevent_iswork(NEVENTID id)
{
	auto& queue = pc98->events;
	for(UINT i = 0; i < queue.readyevents; i++) {
		if(queue.level[i] == id) {
			return TRUE;
		}
	}
	return FALSE;
}

void nevent_forceexecute(NEVENTID id)
{
	auto& queue = pc98->events;
	auto& event = queue.item[id];
	if(event.proc) {
		event.proc(&event);
	}
}

SINT32 nevent_getremain(NEVENTID id)
{
	auto& queue = pc98->events;
	return nevent_iswork(id) ? queue.item[id].clock - (CPU_BASECLOCK - CPU_REMCLOCK) : -1;
}

void nevent_forceexit()
{
	if(CPU_REMCLOCK > 0) {
		CPU_BASECLOCK -= CPU_REMCLOCK;
		CPU_REMCLOCK = 0;
	}
}
