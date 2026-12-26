// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <array>
#include <cstdint>
#include <type_traits>

// Each RSP memory wraps independently at 4 KiB. A word has the same host
// representation as an RDRAM word, including during DMA and instruction fetch.
class N64RspMemory
{
private:
	std::array<uint32_t, 1024> _words = {};

public:
	static constexpr uint32_t Size = 4096;
	const uint8_t* Data() const { return reinterpret_cast<const uint8_t*>(_words.data()); }
	void Clear() { _words.fill(0); }

	template<uint32_t Width>
	using Value = std::conditional_t<Width == 1, uint8_t, std::conditional_t<Width == 2, uint16_t, std::conditional_t<Width == 4, uint32_t, uint64_t>>>;
	template<uint32_t Width>
	Value<Width> Read(uint32_t address) const
	{
		static_assert(Width == 1 || Width == 2 || Width == 4 || Width == 8);
		uint32_t word = _words[(address >> 2) & 1023];
		if constexpr(Width == 8) {
			return (uint64_t(word) << 32) | Read<4>(address + 4);
		} else if constexpr(Width == 4) {
			return word;
		} else {
			return static_cast<Value<Width>>(word >> (8 * (~address & (4 - Width))));
		}
	}

	template<uint32_t Width>
	void Write(uint32_t address, uint64_t value)
	{
		static_assert(Width == 1 || Width == 2 || Width == 4 || Width == 8);
		uint32_t& word = _words[(address >> 2) & 1023];
		if constexpr(Width == 8) {
			word = static_cast<uint32_t>(value >> 32);
			Write<4>(address + 4, value);
		} else if constexpr(Width == 4) {
			word = static_cast<uint32_t>(value);
		} else {
			uint32_t shift = 8 * (~address & (4 - Width));
			uint32_t mask = ((1u << (8 * Width)) - 1) << shift;
			word = (word & ~mask) | ((static_cast<uint32_t>(value) << shift) & mask);
		}
	}

	template<uint32_t Width>
	Value<Width> ReadUnaligned(uint32_t address) const
	{
		uint64_t value = 0;
		for(uint32_t i = 0; i < Width; i++) {
			value = (value << 8) | Read<1>(address + i);
		}
		return static_cast<Value<Width>>(value);
	}

	template<uint32_t Width>
	void WriteUnaligned(uint32_t address, uint64_t value)
	{
		for(uint32_t i = 0; i < Width; i++) {
			Write<1>(address + i, value >> ((Width - i - 1) * 8));
		}
	}
};
