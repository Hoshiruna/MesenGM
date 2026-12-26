// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64AudioInterface.h"
#include "N64Bus.h"
#include "N64PeripheralInterface.h"
#include "N64RdramInterface.h"
#include "N64SerialInterface.h"
#include "N64Scheduler.h"
#include "N64Processors.h"
#include "Graphics/N64Graphics.h"

class N64System final
{
public:
	static constexpr uint32_t MasterClockRate = 187500000;
	N64Bus Bus;
	N64Processors Processors { *this };
	N64Graphics Graphics { Bus, Processors };
	N64Scheduler Scheduler;
	N64CartridgeMemory Cartridge;
	N64PeripheralInterface Pi { Bus, Scheduler, Cartridge };
	N64RdramInterface Ri;
	N64Pif Pif { Cartridge };
	N64SerialInterface Si { Bus, Scheduler, Pif };
	N64AudioInterface Ai { Bus };

	explicit N64System(bool expansionPak) : Bus(expansionPak) {}

	N64System(const N64System&) = delete;
	N64System& operator=(const N64System&) = delete;

	bool Mount(const N64Cartridge& cartridge, const std::vector<uint8_t>& firmware, const std::vector<uint8_t>& save)
	{
		if(!Pif.Load(firmware, cartridge.Cic) || !Cartridge.Mount(cartridge, save)) {
			return false;
		}
		_isPal = cartridge.IsPal;
		return true;
	}

	void Reset(bool softReset)
	{
		Scheduler.Reset();
		_random = 1;
		Bus.Interrupts.Reset();
		if(!softReset) {
			Bus.Ram.Clear();
		}
		Cartridge.Reset();
		Ai.Reset(_isPal);
		Graphics.Reset(_isPal);
		Pi.Reset();
		Pif.Reset();
		Si.Reset();
		if(Cartridge.IsMounted()) {
			Ri.Reset(Bus.Ram);
		}
	}

	template<typename Devices>
	uint32_t RunFrame(Devices& devices)
	{
		uint32_t start = Scheduler.GetClock();
		while(!devices.FrameComplete()) {
			int64_t clocks = devices.ExecuteCpu();
			// Device writes can enqueue DMA. Dispatch it before updating CP0 Count.
			devices.ClockPeripherals(clocks);
			Scheduler.Advance(static_cast<uint32_t>(clocks), [&](N64Event event) { devices.Dispatch(event); });
			devices.ClockTimer(clocks >> 1);
		}
		devices.EndFrame();
		return Scheduler.GetClock() - start;
	}

	uint32_t RunFrame();
	uint32_t NextRandom()
	{
		// Keep the CP0 Random sequence local to this cartridge.
		_random ^= _random << 13;
		_random ^= _random >> 17;
		_random ^= _random << 5;
		return _random;
	}

private:
	uint32_t _random = 1;
	bool _isPal = false;
};
