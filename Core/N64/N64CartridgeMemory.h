// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64Cartridge.h"
#include "N64Rdram.h"

class N64CartridgeMemory final
{
private:
	enum class FlashMode
	{
		Idle,
		Erase,
		Write,
		Read,
		Status
	};
	struct FlashState
	{
		FlashMode Mode = FlashMode::Idle;
		uint64_t Status = 0;
		uint32_t Offset = 0;
		uint32_t Source = 0;
	} _flash;

	std::vector<uint8_t> _rom;
	std::vector<uint8_t> _save;
	std::vector<uint8_t> _viewer;
	std::string _title;
	N64SaveType _type = N64SaveType::None;

	void FlashCommand(uint32_t data, const N64Rdram& ram);
	uint16_t ReadHalf(uint32_t address) const;
	void WriteHalf(uint32_t address, uint16_t data, uint32_t dramAddress);

public:
	bool Mount(const N64Cartridge& cartridge, const std::vector<uint8_t>& save);
	void Reset();
	bool IsMounted() const { return !_rom.empty(); }
	const std::string& GetTitle() const { return _title; }
	const std::vector<uint8_t>& GetSaveData() const { return _save; }
	bool IsViewer(uint32_t address) const;
	uint32_t Read(uint32_t address, bool dma) const;
	void Write(uint32_t address, uint32_t data, const N64Rdram& ram, uint32_t dramAddress, bool dma);
	bool EepromCommand(const uint8_t* request, uint32_t send, uint8_t* response, uint32_t receive);
};
