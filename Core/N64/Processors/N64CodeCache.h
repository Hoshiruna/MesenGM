#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
struct sljit_compiler;

namespace MesenN64
{
	// Generated functions and their dispatch indices share the same lifetime.
	class N64CodeCache final
	{
	public:
		N64CodeCache() = default;
		~N64CodeCache();
		N64CodeCache(const N64CodeCache&) = delete;
		N64CodeCache& operator=(const N64CodeCache&) = delete;
		bool IsFull() const { return _used >= Capacity - 1024 * 1024; }
		void Clear();
		uint8_t* Generate(sljit_compiler* compiler);

	private:
		static constexpr size_t Capacity = 64 * 1024 * 1024;
		size_t _used = 0;
		std::vector<void*> _allocations;
#if defined(_WIN32) && defined(_M_X64)
		uint8_t* _base = nullptr;
		size_t _committed = 0;
		bool _initialized = false;
		uint8_t* GenerateLocal(sljit_compiler* compiler);
#endif
	};
}
