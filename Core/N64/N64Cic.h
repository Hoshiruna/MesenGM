// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <array>
#include <cstdint>

struct N64Cic
{
	const char* Model = nullptr;
	uint8_t Seed = 0;
	uint64_t Checksum = 0;
	bool HasChallenge = false;

	bool Matches(const std::array<uint8_t, 6>& checksum) const;
	void Exchange(uint8_t* packet) const;
};
