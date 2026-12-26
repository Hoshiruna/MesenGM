// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <functional>
#include "N64Bus.h"
#include "N64CartridgeMemory.h"
#include "N64Scheduler.h"

class N64PeripheralInterface final
{
private:
	struct Domain
	{
		uint32_t Latency = 0;
		uint32_t Pulse = 0;
		uint32_t Page = 0;
		uint32_t Release = 0;
	};

	struct Registers
	{
		uint32_t Dram = 0;
		uint32_t Cart = 0;
		uint32_t ReadLength = 0;
		uint32_t WriteLength = 0;
		uint32_t Latch = 0;
		bool DmaBusy = false;
		bool IoBusy = false;
		bool Error = false;
		bool Interrupt = false;
		Domain Timing[2] = {};
	} _io;

	N64Bus& _bus;
	N64Scheduler& _scheduler;
	N64CartridgeMemory& _cartridge;

	uint32_t GetDuration(uint32_t length) const;
	void CopyToRam(uint32_t length);
	void CopyToCartridge();

public:
	N64PeripheralInterface(N64Bus& bus, N64Scheduler& scheduler, N64CartridgeMemory& cartridge)
		: _bus(bus), _scheduler(scheduler), _cartridge(cartridge) {}

	void Reset() { _io = {}; }
	uint32_t Read(uint32_t address, uint32_t& delay);
	void Write(uint32_t address, uint32_t data, const std::function<void(uint32_t, uint32_t)>& invalidateCode);
	void FinishDma();
	void FinishWrite() { _io.IoBusy = false; }
};
