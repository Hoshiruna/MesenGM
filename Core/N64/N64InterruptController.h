// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <cstdint>

class N64InterruptController final
{
public:
	enum class Source : uint32_t
	{
		SP,
		SI,
		AI,
		VI,
		PI,
		DP
	};

private:
	uint32_t _pending = 0x3F;
	uint32_t _mask = 0;
	uint32_t _mode = 0;

public:
	void Reset() { *this = {}; }
	bool IsAsserted() const { return (_pending & _mask) != 0; }
	void Raise(Source source) { _pending |= 1u << static_cast<uint32_t>(source); }
	void Lower(Source source) { _pending &= ~(1u << static_cast<uint32_t>(source)); }
	uint32_t Read(uint32_t address) const;
	void Write(uint32_t address, uint32_t value);

	template<typename Serializer>
	void Serialize(Serializer& s)
	{
		// Upstream saves alternate line and mask bytes, followed by four mode fields.
		for(uint32_t i = 0; i < 6; i++) {
			SerializeField(s, _pending, i, 1);
			SerializeField(s, _mask, i, 1);
		}
		SerializeField(s, _mode, 0, 0x7F);
		for(uint32_t i = 7; i <= 9; i++) {
			SerializeField(s, _mode, i, 1);
		}
	}

private:
	template<typename Serializer>
	static void SerializeField(Serializer& s, uint32_t& reg, uint32_t bit, uint32_t mask)
	{
		uint8_t value = static_cast<uint8_t>((reg >> bit) & mask);
		s(value);
		reg = (reg & ~(mask << bit)) | ((value & mask) << bit);
	}
};
