// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <array>
#include <cstdint>

enum class N64Event : uint32_t
{
	RspDma,
	PiDmaRead,
	PiDmaWrite,
	PiBusWrite,
	SiDmaRead,
	SiDmaWrite,
	SiBusWrite
};

class N64Scheduler final
{
private:
	struct Entry
	{
		uint32_t Deadline = 0;
		N64Event Event = {};
		bool Active = false;
	};

	std::array<Entry, 512> _heap = {};
	uint32_t _count = 0;
	uint32_t _clock = 0;

	// Deadlines wrap at 32 bits. Preserve the comparison used by the device timers.
	static bool Reached(uint32_t now, uint32_t deadline) { return now - deadline < 0x7FFFFFFF; }
	Entry Pop();

public:
	uint32_t GetClock() const { return _clock; }
	void Reset();
	bool Schedule(N64Event event, uint32_t delay);
	uint32_t Cancel(N64Event event);

	template<typename Callback>
	void Advance(uint32_t clocks, Callback dispatch)
	{
		// DMA callbacks schedule the next transfer relative to the end of the CPU step.
		_clock += clocks;
		while(_count && Reached(_clock, _heap[0].Deadline)) {
			Entry entry = Pop();
			if(entry.Active) {
				dispatch(entry.Event);
			}
		}
	}

	template<typename Serializer>
	void Serialize(Serializer& s)
	{
		s(_clock);
		s(_count);
		if(_count > _heap.size()) {
			_count = 0;
		}
		for(auto& entry : _heap) {
			s(entry.Deadline);
			uint32_t id = static_cast<uint32_t>(entry.Event);
			s(id);
			entry.Event = static_cast<N64Event>(id);
			s(entry.Active);
		}
	}
};
