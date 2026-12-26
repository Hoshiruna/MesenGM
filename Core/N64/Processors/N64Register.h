// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include <cstdint>
#include <type_traits>

namespace MesenN64
{
	// A write truncates to the physical width of the register. Using the
	// smallest host integer also preserves C++ promotion of narrow operands.
	template<unsigned Width>
	class Register
	{
		static_assert(Width > 0 && Width <= 64);
		using Word = std::conditional_t<(Width <= 8), uint8_t, std::conditional_t<(Width <= 16), uint16_t, std::conditional_t<(Width <= 32), uint32_t, uint64_t>>>;
		static constexpr uint64_t Mask = UINT64_MAX >> (64 - Width);
		Word _value = 0;

		class Field
		{
			Register& _reg;
			unsigned _low;
			uint64_t _mask;

		public:
			Field(Register& reg, unsigned low, unsigned high) : _reg(reg), _low(low), _mask(UINT64_MAX >> (63 - high + low)) {}
			operator Word() const { return static_cast<Word>((_reg._value >> _low) & _mask); }
			Field& operator=(uint64_t value)
			{
				_reg = (_reg._value & ~(_mask << _low)) | ((value & _mask) << _low);
				return *this;
			}
			Field& operator=(const Field& field) { return *this = static_cast<Word>(field); }
		};

	public:
		Register() = default;
		constexpr Register(uint64_t value) : _value(static_cast<Word>(value & Mask)) {}
		operator Word() const { return _value; }
		Field bit(unsigned low, unsigned high) { return Field(*this, low, high); }
		Field bit(unsigned index) { return bit(index, index); }
		Word bit(unsigned low, unsigned high) const { return static_cast<Word>((_value >> low) & (UINT64_MAX >> (63 - high + low))); }
		Word bit(unsigned index) const { return bit(index, index); }
		Register& operator=(uint64_t value)
		{
			_value = static_cast<Word>(value & Mask);
			return *this;
		}
		Register& operator+=(uint64_t value) { return *this = _value + value; }
		Register& operator-=(uint64_t value) { return *this = _value - value; }
		Register& operator|=(uint64_t value) { return *this = _value | value; }
		Register& operator&=(uint64_t value) { return *this = _value & value; }
		Register& operator^=(uint64_t value) { return *this = _value ^ value; }
		Register& operator++() { return *this += 1; }
		Register& operator--() { return *this -= 1; }
		Register operator++(int)
		{
			auto old = *this;
			++*this;
			return old;
		}
		Register operator--(int)
		{
			auto old = *this;
			--*this;
			return old;
		}
	};
}
