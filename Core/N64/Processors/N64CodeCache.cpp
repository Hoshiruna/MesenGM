#include "N64CodeCache.h"
#include <new>
#include "Utilities/sljit/sljit_src/sljitLir.h"
#if defined(_WIN32) && defined(_M_X64)
	#include <windows.h>
#endif

namespace MesenN64
{
#if defined(_WIN32) && defined(_M_X64)
	// Keep direct calls to CPU and RSP helpers within x64 relative branch range.
	// Reserve address space per processor and commit physical pages on demand.
	static uint8_t* ReserveLocalCode(size_t size)
	{
		const uintptr_t origin = reinterpret_cast<uintptr_t>(&ReserveLocalCode);
		constexpr uintptr_t range = 1536ull * 1024 * 1024;
		SYSTEM_INFO info {};
		GetSystemInfo(&info);
		const uintptr_t mask = info.dwAllocationGranularity - 1;
		uintptr_t cursor = origin > range ? origin - range : info.dwAllocationGranularity;
		const uintptr_t limit = origin + range;
		MEMORY_BASIC_INFORMATION region {};
		while(cursor < limit && VirtualQuery(reinterpret_cast<void*>(cursor), &region, sizeof(region))) {
			uintptr_t end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
			if(end <= cursor) {
				break;
			}
			uintptr_t start = (cursor + mask) & ~mask;
			if(region.State == MEM_FREE && start + size <= end && start + size <= limit) {
				if(auto base = VirtualAlloc(reinterpret_cast<void*>(start), size, MEM_RESERVE, PAGE_NOACCESS)) {
					return static_cast<uint8_t*>(base);
				}
			}
			cursor = end;
		}
		return nullptr;
	}

	uint8_t* N64CodeCache::GenerateLocal(sljit_compiler* compiler)
	{
		// On x64 SLJIT's first pass gives a byte upper bound before branch relaxation.
		const size_t bound = compiler->size;
		if(!bound || bound > Capacity - _used) {
			return nullptr;
		}
		if(_used + bound > _committed) {
			constexpr size_t chunk = 65536;
			size_t end = (_used + bound + chunk - 1) & ~(chunk - 1);
			if(!VirtualAlloc(_base + _committed, end - _committed, MEM_COMMIT, PAGE_READWRITE)) {
				return nullptr;
			}
			_committed = end;
		}
		// The owning CPU only compiles between blocks. A shared tail page can
		// temporarily become writable while this processor is outside its code.
		auto start = _base + _used;
		DWORD previous;
		if(!VirtualProtect(start, bound, PAGE_READWRITE, &previous)) {
			return nullptr;
		}
		sljit_generate_code_buffer buffer { start, bound, 0 };
		auto code = static_cast<uint8_t*>(sljit_generate_code(compiler, SLJIT_GENERATE_CODE_BUFFER, &buffer));
		if(!VirtualProtect(start, bound, PAGE_EXECUTE_READ, &previous) || !code) {
			throw std::bad_alloc();
		}
		const size_t length = sljit_get_generated_code_size(compiler);
		FlushInstructionCache(GetCurrentProcess(), start, length);
		_used += (length + 15) & ~size_t(15);
		return code;
	}
#endif

	uint8_t* N64CodeCache::Generate(sljit_compiler* compiler)
	{
#if defined(_WIN32) && defined(_M_X64)
		if(!_initialized) {
			_base = ReserveLocalCode(Capacity);
			_initialized = true;
		}
		if(_base) {
			if(auto code = GenerateLocal(compiler)) {
				return code;
			}
		}
#endif
		// Other platforms and constrained address spaces use SLJIT's allocator.
		_allocations.push_back(nullptr);
		auto code = static_cast<uint8_t*>(sljit_generate_code(compiler, 0, nullptr));
		if(!code) {
			_allocations.pop_back();
			throw std::bad_alloc();
		}
		_allocations.back() = code;
		_used += sljit_get_generated_code_size(compiler);
		return code;
	}

	void N64CodeCache::Clear()
	{
		for(void* code : _allocations) {
			sljit_free_code(code, nullptr);
		}
		_allocations.clear();
		_used = 0;
	}

	N64CodeCache::~N64CodeCache()
	{
		Clear();
#if defined(_WIN32) && defined(_M_X64)
		if(_base) {
			VirtualFree(_base, 0, MEM_RELEASE);
		}
#endif
	}
}
