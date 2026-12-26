// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64CartridgeMemory.h"
#include "N64Input.h"

class N64Joybus final
{
public:
	using Ram = std::array<uint8_t, 64>;

private:
	struct Channel
	{
		uint8_t Offset = 0;
		bool Skip = true;
	};

	std::array<Channel, 5> _channels = {};
	N64Input _input = {};
	bool _polled = false;

	uint32_t Parse(const Ram& ram, std::array<Channel, 5>* channels) const;
	uint32_t ReadController();

public:
	void Reset()
	{
		_channels = {};
		_polled = false;
	}
	void SetInput(const N64Input& input)
	{
		_input = input;
		_polled = false;
	}
	bool IsPolled() const { return _polled; }
	uint32_t GetReadDelay(const Ram& ram) const { return Parse(ram, nullptr) * 3; }
	void Configure(const Ram& ram);
	void Run(Ram& ram, N64CartridgeMemory& cartridge);
};
