// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64Rdram.h"

class N64RdramInterface final
{
private:
	std::array<uint32_t, 8> _registers = {};

public:
	void Reset(N64Rdram& ram);
	uint32_t Read(uint32_t address, uint32_t& delay) const;
	void Write(uint32_t address, uint32_t value) { _registers[(address >> 2) & 7] = value; }
};
