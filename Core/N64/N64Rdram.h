// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>

class N64Rdram final
{
private:
	// Vulkan imports this allocation directly. Its address must stay fixed until GPU teardown.
	static constexpr uint32_t Alignment = 64 * 1024;
	std::unique_ptr<uint8_t[]> _allocation;
	uint8_t* _data = nullptr;
	uint32_t _size = 0;
	std::array<std::array<uint32_t, 11>, 4> _chips = {};

	uint32_t ReadWord(uint32_t address) const
	{
		uint32_t word;
		std::memcpy(&word, _data + (address & ~3u), sizeof(word));
		return word;
	}

	void WriteWord(uint32_t address, uint32_t word)
	{
		std::memcpy(_data + (address & ~3u), &word, sizeof(word));
	}

public:
	explicit N64Rdram(bool expansionPak);
	uint32_t GetSize() const { return _size; }
	uint8_t* GetData() { return _data; }
	void Clear();
	uint32_t ReadRegister(uint32_t address) const;
	void WriteRegister(uint32_t address, uint32_t value);
	uint64_t ReadCommand(uint32_t address) const;

	// Native 32-bit words are shared with the GPU. CPU lanes are big-endian.
	template<uint32_t Size>
	uint64_t Read(uint32_t address) const
	{
		static_assert(Size == 1 || Size == 2 || Size == 4 || Size == 8);
		if(address >= _size) {
			return 0;
		}
		uint32_t word = ReadWord(address);
		if constexpr(Size == 1) {
			return (word >> (8 * (~address & 3))) & 0xFF;
		} else if constexpr(Size == 2) {
			return (word >> (8 * (~address & 2))) & 0xFFFF;
		} else if constexpr(Size == 4) {
			return word;
		} else {
			return (uint64_t(word) << 32) | ReadWord((address + 4) & (_size - 1));
		}
	}

	template<uint32_t Size>
	void Write(uint32_t address, uint64_t value)
	{
		static_assert(Size == 1 || Size == 2 || Size == 4 || Size == 8);
		if(address >= _size) {
			return;
		}
		if constexpr(Size == 8) {
			WriteWord(address, static_cast<uint32_t>(value >> 32));
			WriteWord((address + 4) & (_size - 1), static_cast<uint32_t>(value));
		} else if constexpr(Size == 4) {
			WriteWord(address, static_cast<uint32_t>(value));
		} else {
			constexpr uint32_t mask = Size == 1 ? 0xFF : 0xFFFF;
			uint32_t shift = 8 * (~address & (4 - Size));
			uint32_t bits = (static_cast<uint32_t>(value) & mask) << shift;
			WriteWord(address, (ReadWord(address) & ~(mask << shift)) | bits);
		}
	}

	template<uint32_t Size>
	void ReadBurst(uint32_t address, uint32_t* words) const
	{
		static_assert(Size == 16 || Size == 32);
		if(address >= _size) {
			std::memset(words, 0, Size);
			return;
		}
		std::memcpy(words, _data + (address & ~(Size - 1)), Size);
	}

	template<uint32_t Size>
	void WriteBurst(uint32_t address, const uint32_t* words)
	{
		static_assert(Size == 16 || Size == 32);
		if(address < _size) {
			std::memcpy(_data + (address & ~(Size - 1)), words, Size);
		}
	}

	template<typename Serializer>
	void SerializeRegisters(Serializer& s)
	{
		for(auto& chip : _chips) {
			for(auto& reg : chip) {
				s(reg);
			}
		}
	}
};
