#include "pch.h"
#include "Pc98/System/Pc98Host.h"
#include "Pc98/Pc98DiskOverlay.h"
#include "Utilities/UTF8Util.h"
#include <chrono>
#if defined(_WIN32) && !defined(_MSC_VER)
	#include <filesystem>
#endif

uint32_t Pc98Ticks()
{
	using namespace std::chrono;
	return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

namespace
{
	// Drivers retain seekable handles for random access to large disk images.
	enum class Access
	{
		Read,
		Update,
		Create
	};

	FILE* OpenNative(const char* path, Access access)
	{
		if(!path || !*path) {
			return nullptr;
		}
#ifdef _WIN32
		static constexpr const wchar_t* modes[] = { L"rb", L"rb+", L"wb+" };
		const auto mode = modes[static_cast<unsigned>(access)];
		try {
	#ifdef _MSC_VER
			FILE* file = nullptr;
			_wfopen_s(&file, utf8::utf8::decode(path).c_str(), mode);
			return file;
	#else
			return _wfopen(std::filesystem::u8path(path).c_str(), mode);
	#endif
		} catch(const std::exception&) {
			return nullptr;
		}
#else
		static constexpr const char* modes[] = { "rb", "rb+", "wb+" };
		return fopen(path, modes[static_cast<unsigned>(access)]);
#endif
	}
	FILE* OpenFile(const char* path, Access access)
	{
		auto image = Pc98DiskOverlay::Find(path);
		if(image && access == Access::Create) {
			return nullptr;
		}
		return Pc98DiskOverlay::Attach(OpenNative(path, image ? Access::Read : access), image);
	}
}

FILE* file_open(const char* path)
{
	return OpenFile(path, Access::Update);
}
FILE* file_open_rb(const char* path)
{
	return OpenFile(path, Access::Read);
}
FILE* file_open_rw(const char* path)
{
	return OpenFile(path, Access::Update);
}
FILE* file_create(const char* path)
{
	return OpenFile(path, Access::Create);
}
