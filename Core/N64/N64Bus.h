// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64InterruptController.h"
#include "N64Rdram.h"

class N64Bus final
{
public:
	enum class Target
	{
		Ram,
		RamRegisters,
		Rsp,
		RspStatus,
		Rdp,
		RdpSpan,
		Mi,
		Vi,
		Ai,
		Pi,
		Ri,
		Si,
		Unmapped,
		InvalidBurst,
		InvalidDualRead
	};

	N64Rdram Ram;
	N64InterruptController Interrupts;

	explicit N64Bus(bool expansionPak) : Ram(expansionPak) {}

	static Target Decode(uint32_t address, uint32_t size, bool write);

	template<uint32_t Size>
	bool ReadBurst(uint32_t address, uint32_t* words) const
	{
		Target target = Decode(address, Size, false);
		if(target == Target::Ram) {
			Ram.ReadBurst<Size>(address, words);
		} else if(target == Target::RamRegisters) {
			std::memset(words, 0, Size);
			words[0] = Ram.ReadRegister(address);
		} else {
			return false;
		}
		return true;
	}

	template<uint32_t Size>
	bool WriteBurst(uint32_t address, const uint32_t* words)
	{
		Target target = Decode(address, Size, true);
		if(target == Target::Ram) {
			Ram.WriteBurst<Size>(address, words);
		} else if(target == Target::RamRegisters) {
			Ram.WriteRegister(address, words[0]);
		} else {
			return false;
		}
		return true;
	}
};
