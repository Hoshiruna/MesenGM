// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64Rdram.h"

N64Rdram::N64Rdram(bool expansionPak)
{
	_size = (expansionPak ? 8 : 4) * 1024 * 1024;
	size_t space = _size + Alignment - 1;
	_allocation.reset(new uint8_t[space]);
	void* buffer = _allocation.get();
	_data = static_cast<uint8_t*>(std::align(Alignment, _size, buffer, space));
	std::memset(_data, 0xFF, _size);
}

void N64Rdram::Clear()
{
	std::memset(_data, 0, _size);
	_chips = {};
}

uint32_t N64Rdram::ReadRegister(uint32_t address) const
{
	const auto& chip = _chips[(address >> 13) & 3];
	uint32_t index = (address >> 2) & 0xFF;
	if(index >= chip.size()) {
		return 0;
	}
	// RDRAM_MODE returns the inverted top two bits of each byte.
	return chip[index] ^ (index == 3 ? 0xC0C0C0C0u : 0);
}

void N64Rdram::WriteRegister(uint32_t address, uint32_t value)
{
	auto& chip = _chips[(address >> 13) & 3];
	uint32_t index = (address >> 2) & 0xFF;
	if(index < chip.size()) {
		chip[index] = value;
	}
}

uint64_t N64Rdram::ReadCommand(uint32_t address) const
{
	// The software RDP can fetch an unaligned command across the end of RAM.
	uint64_t command = 0;
	for(uint32_t i = 0; i < 8; i++) {
		command = (command << 8) | Read<1>((address + i) & (_size - 1));
	}
	return command;
}
