// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64Scheduler.h"

void N64Scheduler::Reset()
{
	_clock = 0;
	_count = 0;
}

bool N64Scheduler::Schedule(N64Event event, uint32_t delay)
{
	if(_count == _heap.size()) {
		return false;
	}

	Entry next { _clock + delay, event, true };
	uint32_t index = _count++;
	while(index > 0) {
		uint32_t parent = (index - 1) / 2;
		if(Reached(next.Deadline, _heap[parent].Deadline)) {
			break;
		}
		_heap[index] = _heap[parent];
		index = parent;
	}
	_heap[index] = next;
	return true;
}

N64Scheduler::Entry N64Scheduler::Pop()
{
	Entry first = _heap[0];
	Entry last = _heap[--_count];
	uint32_t index = 0;
	while(index * 2 + 1 < _count) {
		uint32_t child = index * 2 + 1;
		// On a tie the right child wins, but the last entry keeps an equal deadline.
		if(child + 1 < _count && Reached(_heap[child].Deadline, _heap[child + 1].Deadline)) {
			child++;
		}
		if(Reached(_heap[child].Deadline, last.Deadline)) {
			break;
		}
		_heap[index] = _heap[child];
		index = child;
	}
	_heap[index] = last;
	return first;
}

uint32_t N64Scheduler::Cancel(N64Event event)
{
	// PI reads need the remaining bus delay. Leave canceled entries in place
	// until their deadlines so other events on the same cycle keep their order.
	uint32_t remaining = 0;
	for(uint32_t i = 0; i < _count; i++) {
		if(_heap[i].Event == event) {
			_heap[i].Active = false;
			remaining = std::max(remaining, _heap[i].Deadline - _clock);
		}
	}
	return remaining;
}
