// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64CartridgeMemory.h"

namespace
{
	uint16_t ReadBigEndian(const std::vector<uint8_t>& data, uint32_t offset)
	{
		return static_cast<uint16_t>((data[offset] << 8) | data[offset + 1]);
	}

	void WriteBigEndian(std::vector<uint8_t>& data, uint32_t offset, uint16_t value)
	{
		data[offset] = static_cast<uint8_t>(value >> 8);
		data[offset + 1] = static_cast<uint8_t>(value);
	}
}

bool N64CartridgeMemory::Mount(const N64Cartridge& cartridge, const std::vector<uint8_t>& save)
{
	if(cartridge.Rom.empty() || save.size() != cartridge.Save.Size) {
		return false;
	}
	switch(cartridge.Save.Type) {
		case N64SaveType::None:
			if(!save.empty()) {
				return false;
			}
			break;
		case N64SaveType::Eeprom:
			if(save.size() != 512 && save.size() != 2048) {
				return false;
			}
			break;
		case N64SaveType::Flash:
			if(save.size() != 0x20000) {
				return false;
			}
			break;
		case N64SaveType::Sram:
			if(save.size() != 0x8000 && save.size() != 0x20000) {
				return false;
			}
			break;
		default: return false;
	}

	_rom = cartridge.Rom;
	_title = cartridge.Title;
	_type = cartridge.Save.Type;
	_save = save;
	_viewer.resize(_rom.size() <= 0x03FEFFFF ? 0x10000 : 0);
	Reset();
	return true;
}

void N64CartridgeMemory::Reset()
{
	_flash = {};
	std::fill(_viewer.begin(), _viewer.end(), 0);
}

bool N64CartridgeMemory::IsViewer(uint32_t address) const
{
	return !_viewer.empty() && (address >> 20) == 0x13F;
}

uint16_t N64CartridgeMemory::ReadHalf(uint32_t address) const
{
	address &= ~1u;
	if(IsViewer(address)) {
		return ReadBigEndian(_viewer, address & 0xFFFF);
	}
	if(address >= 0x10000000) {
		uint32_t offset = address - 0x10000000;
		if(offset + 1 < _rom.size()) {
			return ReadBigEndian(_rom, offset);
		}
	} else if(address >= 0x08000000) {
		if(_type == N64SaveType::Sram || (_type == N64SaveType::Flash && _flash.Mode == FlashMode::Read)) {
			return ReadBigEndian(_save, address % _save.size());
		}
		if(_type == N64SaveType::Flash) {
			return _flash.Mode == FlashMode::Status ? static_cast<uint16_t>(_flash.Status >> (48 - 8 * (address & 6))) : 0;
		}
	}
	return static_cast<uint16_t>(address);
}

uint32_t N64CartridgeMemory::Read(uint32_t address, bool dma) const
{
	if(dma) {
		return ReadHalf(address);
	}
	if(address >= 0x08000000 && address < 0x10000000 && _type == N64SaveType::Flash) {
		return static_cast<uint32_t>(_flash.Status >> ((address & 4) ? 0 : 32));
	}
	bool saveWindow = address >= 0x08000000 && address < 0x10000000 && _type == N64SaveType::Sram;
	if(!saveWindow && !IsViewer(address) && (address < 0x10000000 || address - 0x10000000 >= _rom.size())) {
		// The 16-bit PI bus repeats its address on an unmapped CPU read.
		return (address << 16) | (address & 0xFFFF);
	}
	return (uint32_t(ReadHalf(address)) << 16) | ReadHalf(address + 2);
}

void N64CartridgeMemory::WriteHalf(uint32_t address, uint16_t data, uint32_t dramAddress)
{
	if(IsViewer(address)) {
		// The IS-Viewer byte count triggers output and does not latch.
		if((address & 0xFFFE) != 0x16) {
			WriteBigEndian(_viewer, address & 0xFFFE, data);
		}
	} else if(address >= 0x08000000 && address < 0x10000000) {
		if(_type == N64SaveType::Sram) {
			WriteBigEndian(_save, (address & ~1u) % _save.size(), data);
		} else if(_type == N64SaveType::Flash && _flash.Mode == FlashMode::Write) {
			_flash.Source = dramAddress;
		}
	}
}

void N64CartridgeMemory::Write(uint32_t address, uint32_t data, const N64Rdram& ram, uint32_t dramAddress, bool dma)
{
	if(dma) {
		WriteHalf(address, static_cast<uint16_t>(data), dramAddress);
	} else if(address >= 0x08000000 && address < 0x10000000 && _type == N64SaveType::Flash) {
		if(address >= 0x08000004) {
			FlashCommand(data, ram);
		}
	} else {
		WriteHalf(address, static_cast<uint16_t>(data >> 16), dramAddress);
		WriteHalf(address + 2, static_cast<uint16_t>(data), dramAddress);
	}
}

void N64CartridgeMemory::FlashCommand(uint32_t data, const N64Rdram& ram)
{
	switch(data >> 24) {
		case 0x4B:
		case 0xA5:
			_flash.Offset = (data & 0x3FF) * 128;
			if((data >> 24) == 0xA5) {
				_flash.Status = 0x1111800400C2001DULL;
			}
			break;
		case 0x78:
			_flash.Mode = FlashMode::Erase;
			_flash.Status = 0x1111800800C2001DULL;
			break;
		case 0xB4:
			_flash.Mode = FlashMode::Write;
			break;
		case 0xD2:
			// Keep v139's deferred DMA source until the page execute command.
			if(_flash.Mode == FlashMode::Erase) {
				std::fill_n(_save.begin() + _flash.Offset, 128, 0xFF);
			} else if(_flash.Mode == FlashMode::Write) {
				for(uint32_t i = 0; i < 128; i += 2) {
					WriteBigEndian(_save, _flash.Offset + i, static_cast<uint16_t>(ram.Read<2>(_flash.Source + i)));
				}
			}
			break;
		case 0xE1:
			_flash.Mode = FlashMode::Status;
			_flash.Status = 0x1111800100C2001DULL;
			break;
		case 0xF0:
			_flash.Mode = FlashMode::Read;
			_flash.Status = 0x11118004F000001DULL;
			break;
	}
}

bool N64CartridgeMemory::EepromCommand(const uint8_t* request, uint32_t send, uint8_t* response, uint32_t receive)
{
	if(_type != N64SaveType::Eeprom || !send) {
		return false;
	}
	if(request[0] == 0 || request[0] == 0xFF) {
		if(receive < 3) {
			return false;
		}
		response[0] = 0;
		response[1] = _save.size() == 512 ? 0x80 : 0xC0;
		response[2] = 0;
		return true;
	}
	if(send < 2) {
		return false;
	}
	uint32_t address = request[1] * 8;
	if(request[0] == 4) {
		for(uint32_t i = 0; i < receive; i++) {
			response[i] = _save[(address + i) % _save.size()];
		}
		return true;
	}
	if(request[0] == 5 && receive) {
		for(uint32_t i = 2; i < send; i++) {
			_save[address++ % _save.size()] = request[i];
		}
		response[0] = 0;
		return true;
	}
	return false;
}
