#include "pch.h"
#include "Pc98/Pc98MemoryManager.h"
#include "Pc98/System/Pc98Hardware.h"
#include "Shared/MemoryOperationType.h"
#include "Shared/CpuType.h"
#include "Shared/MemoryType.h"
#include "Shared/Emulator.h"

namespace
{
	template<MemoryType type>
	void ReportAccess(Emulator* emu, uint32_t address, uint8_t value, bool write)
	{
		if(write) {
			emu->ProcessMemoryAccess<CpuType::I386, type, MemoryOperationType::Write>(address, value);
		} else {
			emu->ProcessMemoryAccess<CpuType::I386, type, MemoryOperationType::Read>(address, value);
		}
	}
}

void Pc98MemoryManager::Map(Pc98Devices& devices)
{
	_ram = devices.ram;
	_emu->RegisterMemory(MemoryType::Pc98Memory, _ram, Pc98MemorySize);
	_emu->RegisterMemory(MemoryType::Pc98VideoRam, _ram + 0xA0000, 0x20000);
	_emu->RegisterMemory(MemoryType::Pc98Bios, _ram + 0xE8000, 0x18000);
	_emu->RegisterMemory(MemoryType::Pc98Port, _ports.data(), static_cast<uint32_t>(_ports.size()));
	_emu->RegisterMemory(MemoryType::Pc98Font, Pc98Font(), 0x84000);
	uint32_t paletteSize = 0;
	auto palette = Pc98Palette(&paletteSize);
	_emu->RegisterMemory(MemoryType::Pc98Palette, palette, paletteSize);
}

uint8_t Pc98MemoryManager::ReadByte(uint32_t address) const
{
	return _ram && address < Pc98MemorySize ? _ram[address] : 0;
}

AddressInfo Pc98MemoryManager::GetRelativeAddress(AddressInfo address)
{
	switch(address.Type) {
		case MemoryType::Pc98Memory: return address;
		case MemoryType::Pc98VideoRam: return { address.Address + 0xA0000, MemoryType::Pc98Memory };
		case MemoryType::Pc98Bios: return { address.Address + 0xE8000, MemoryType::Pc98Memory };
		default: return { -1, MemoryType::None };
	}
}

void Pc98MemoryManager::Report(uint32_t address, uint32_t value, int width, bool write, bool port)
{
	for(int i = 0; i < width; i++, address++, value >>= 8) {
		auto byte = static_cast<uint8_t>(value);
		if(port) {
			_ports[address & 0xFFFF] = byte;
			ReportAccess<MemoryType::Pc98Port>(_emu, address & 0xFFFF, byte, write);
		} else if(address < Pc98MemorySize) {
			ReportAccess<MemoryType::Pc98Memory>(_emu, address, byte, write);
		}
	}
}
