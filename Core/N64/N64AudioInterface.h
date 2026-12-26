// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64Bus.h"

class N64AudioSink
{
public:
	virtual ~N64AudioSink() = default;
	virtual void SetSampleRate(uint32_t rate) = 0;
	virtual void PushSample(int16_t left, int16_t right) = 0;
};

class N64AudioInterface final
{
private:
	struct Transfer
	{
		uint32_t Address = 0;
		uint32_t Length = 0;
	};

	N64Bus& _bus;
	N64AudioSink* _sink = nullptr;
	std::array<Transfer, 2> _fifo = {};
	uint32_t _count = 0;
	bool _enabled = false;
	bool _carry = false;
	int64_t _clock = 0;
	uint32_t _videoClock = 0;
	uint32_t _frequency = 0;
	uint32_t _period = 0;
	uint32_t _precision = 0;

	void OutputSample();

public:
	explicit N64AudioInterface(N64Bus& bus) : _bus(bus) { Reset(false); }
	void SetSink(N64AudioSink* sink) { _sink = sink; }
	void Reset(bool pal);
	uint32_t Read(uint32_t address) const;
	void Write(uint32_t address, uint32_t value);

	void Advance(int64_t clocks)
	{
		_clock -= clocks;
		while(_clock < 0) {
			OutputSample();
			_clock += _period;
		}
	}
};
