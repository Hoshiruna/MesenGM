// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64Cic.h"

bool N64Cic::Matches(const std::array<uint8_t, 6>& checksum) const
{
	uint64_t value = 0;
	for(uint8_t byte : checksum) {
		value = (value << 8) | byte;
	}
	return Model && value == Checksum;
}

void N64Cic::Exchange(uint8_t* packet) const
{
	// Same cartridge response as ares v139 cic/commands.cpp. The HLE PIF
	// exchanges the entire 15-byte message in one operation.
	if(!HasChallenge) {
		for(int i = 0; i < 15; i++) {
			packet[i] ^= 0xFF;
		}
		return;
	}
	static constexpr uint8_t lookup[2][16] = {
		{ 4, 7, 10, 7, 14, 5, 14, 1, 12, 15, 8, 15, 6, 3, 6, 9 },
		{ 4, 1, 10, 7, 14, 5, 14, 1, 12, 9, 8, 5, 6, 3, 12, 9 }
	};
	uint8_t key = 11;
	bool select = false;
	auto exchangeNibble = [&](uint8_t input) {
		uint8_t data = (key + 5 * input) & 15;
		key = lookup[select][data];
		bool mode = data >= 8;
		uint8_t magnitude = mode ? 15 - data : data;
		if(magnitude % 3 != 1) {
			mode = !mode;
		}
		if(select) {
			if(data == 1 || data == 9) {
				mode = true;
			}
			if(data == 11 || data == 14) {
				mode = false;
			}
		}
		select = mode;
		return data;
	};
	for(int i = 0; i < 15; i++) {
		uint8_t high = exchangeNibble(packet[i] >> 4);
		uint8_t low = exchangeNibble(packet[i] & 15);
		packet[i] = static_cast<uint8_t>((high << 4) | low);
	}
}
