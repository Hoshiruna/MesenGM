// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64InterruptController.h"

namespace
{
	// Each command pair clears then sets one bit. Setting takes precedence.
	void ApplyCommand(uint32_t& reg, uint32_t bit, uint32_t command)
	{
		if(command & 2) {
			reg |= 1u << bit;
		} else if(command & 1) {
			reg &= ~(1u << bit);
		}
	}
}

uint32_t N64InterruptController::Read(uint32_t address) const
{
	switch(address & 0x0C) {
		case 0: return _mode;
		case 4: return 0x02020102;
		case 8: return _pending;
		default: return _mask;
	}
}

void N64InterruptController::Write(uint32_t address, uint32_t value)
{
	switch(address & 0x0C) {
		case 0:
			_mode = (_mode & ~0x7Fu) | (value & 0x7F);
			ApplyCommand(_mode, 7, value >> 7);
			ApplyCommand(_mode, 8, value >> 9);
			if(value & 0x800) {
				Lower(Source::DP);
			}
			ApplyCommand(_mode, 9, value >> 12);
			break;

		case 12:
			for(uint32_t i = 0; i < 6; i++) {
				ApplyCommand(_mask, i, value >> (2 * i));
			}
			break;
	}
}
