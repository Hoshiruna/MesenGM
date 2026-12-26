// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64Bus.h"
#include "N64Pif.h"
#include "N64Scheduler.h"

class N64SerialInterface final
{
private:
	struct Registers
	{
		uint32_t Dram = 0;
		uint32_t ReadAddress = 0;
		uint32_t WriteAddress = 0;
		uint32_t Latch = 0;
		uint32_t Status = 0;
	} _io;

	N64Bus& _bus;
	N64Scheduler& _scheduler;
	N64Pif& _pif;

public:
	N64SerialInterface(N64Bus& bus, N64Scheduler& scheduler, N64Pif& pif)
		: _bus(bus), _scheduler(scheduler), _pif(pif) {}
	void Reset() { _io = {}; }
	uint32_t Read(uint32_t address);
	void Write(uint32_t address, uint32_t data);
	void Complete(N64Event event);
};
