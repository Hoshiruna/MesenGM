#pragma once
#include <array>
#include <cstdint>

struct N64Input
{
	enum Button : uint8_t
	{
		A,
		B,
		Z,
		Start,
		Up,
		Down,
		Left,
		Right,
		L,
		R,
		CUp,
		CDown,
		CLeft,
		CRight,
		Count
	};

	std::array<bool, Count> Buttons = {};
	int16_t X = 0;
	int16_t Y = 0;
};
