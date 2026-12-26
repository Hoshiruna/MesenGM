// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "../N64System.h"
#include "N64Register.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <limits>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include "Utilities/sljit/sljit_src/sljitLir.h"
#define XXH_INLINE_ALL
#include "Utilities/xxhash.h"

#if defined(_MSC_VER)
	#include <intrin.h>
	#define COMPILER_MICROSOFT 1
	#define N64_NOINLINE __declspec(noinline)
#else
	#define N64_NOINLINE __attribute__((noinline))
#endif
#if defined(_M_X64) || defined(__x86_64__)
	#define ARCHITECTURE_AMD64 1
	#include <immintrin.h>
#elif defined(_M_ARM64) || defined(__aarch64__)
	#define ARCHITECTURE_ARM64 1
	#if !defined(_MSC_VER)
		#include "Utilities/sse2neon.h"
	#endif
#endif

#if defined(_M_X64) || defined(__SSE4_1__) || (defined(ARCHITECTURE_ARM64) && !defined(_MSC_VER))
	#define ARCHITECTURE_SUPPORTS_SSE4_1 1
#else
	#define ARCHITECTURE_SUPPORTS_SSE4_1 0
#endif
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	#define order_msb2(high, low) high,low
#else
	#define order_msb2(high, low) low,high
#endif
namespace MesenN64
{
	using f32 = float;
	using f64 = double;
	using std::isnan;
	using std::isinf;
	using u8 = uint8_t;
	using u16 = uint16_t;
	using u32 = uint32_t;
	using u64 = uint64_t;
	using s8 = int8_t;
	using s16 = int16_t;
	using s32 = int32_t;
	using s64 = int64_t;
#if defined(__SIZEOF_INT128__)
	using s128 = __int128;
	using u128 = unsigned __int128;
#endif
	enum : u32
	{
		Byte = 1,
		Half = 2,
		Word = 4,
		Dual = 8,
		DCache = 16,
		ICache = 32
	};
	struct Thread
	{
		int64_t clock = 0;
		void reset() { clock = 0; }
		void step(uint32_t ticks) { clock += ticks; }
	};

	template<unsigned Width> int64_t sclip(int64_t value)
	{
		return static_cast<int64_t>(static_cast<uint64_t>(value) << (64 - Width)) >> (64 - Width);
	}
	template<unsigned Width> int64_t sclamp(int64_t value)
	{
		constexpr int64_t limit = int64_t(1) << (Width - 1);
		return std::clamp(value, -limit, limit - 1);
	}

	namespace Accuracy
	{
		namespace CPU
		{
			constexpr bool Recompiler = sizeof(void*) == 8;
			constexpr bool AddressErrors = true;
		}
		namespace RSP
		{
			constexpr bool Recompiler = CPU::Recompiler;
			constexpr bool SIMD = ARCHITECTURE_SUPPORTS_SSE4_1;
			constexpr bool SISD = !SIMD;
		}
	}
}
#include "N64FloatEnvironment.h"
#include "N64Jit.h"
