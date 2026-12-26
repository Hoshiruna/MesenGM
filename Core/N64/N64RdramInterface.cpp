// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64RdramInterface.h"

void N64RdramInterface::Reset(N64Rdram& ram)
{
	// IPL3 expects the PIF memory test result at the offset for its CIC revision.
	_registers = { 0x0E, 0x40, 0, 0x14, 0x63634, 0, 0, 0 };
	ram.Write<4>(0x318, ram.GetSize());
	ram.Write<4>(0x3F0, ram.GetSize());
}

uint32_t N64RdramInterface::Read(uint32_t address, uint32_t& delay) const
{
	uint32_t index = (address >> 2) & 7;
	if(index == 3) {
		// RI_SELECT skips the physical memory test. Charge its time to CP0 Count.
		delay += 35'282'000;
	}
	return _registers[index];
}
