#pragma once
#include "N64Cic.h"
#include <cstdint>
#include <string>
#include <vector>

class VirtualFile;
enum class LoadRomResult;

enum class N64SaveType : uint8_t
{
	None,
	Eeprom,
	Sram,
	Flash
};

struct N64SaveMemory
{
	N64SaveType Type = N64SaveType::None;
	const char* Extension = nullptr;
	uint32_t Size = 0;
};

struct N64Cartridge
{
	std::vector<uint8_t> Rom;
	N64SaveMemory Save;
	std::string Title;
	bool IsPal = false;
	N64Cic Cic;

	LoadRomResult Load(VirtualFile& file);

private:
	N64Cic DetectCic() const;
	N64SaveMemory DetectSaveMemory() const;
};
