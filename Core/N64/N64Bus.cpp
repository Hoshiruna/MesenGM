// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64Bus.h"

N64Bus::Target N64Bus::Decode(uint32_t address, uint32_t size, bool write)
{
	if(address < 0x03F00000) {
		return Target::Ram;
	}
	if(address < 0x04000000) {
		return Target::RamRegisters;
	}
	if(size >= 16) {
		return Target::InvalidBurst;
	}
	if(size == 8 && !write) {
		return Target::InvalidDualRead;
	}

	switch(address >> 20) {
		case 0x040:
			if(address < 0x04080000) {
				return Target::Rsp;
			}
			return address < 0x040C0000 ? Target::RspStatus : Target::Unmapped;

		case 0x041: return Target::Rdp;
		case 0x042: return Target::RdpSpan;
		case 0x043: return Target::Mi;
		case 0x044: return Target::Vi;
		case 0x045: return Target::Ai;
		case 0x046: return Target::Pi;
		case 0x047: return Target::Ri;
		case 0x048: return Target::Si;
		case 0x1FC: return Target::Si;
		default:
			return address >= 0x05000000 && address < 0x80000000 ? Target::Pi : Target::Unmapped;
	}
}
