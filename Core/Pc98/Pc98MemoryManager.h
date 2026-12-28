#pragma once
#include "pch.h"
#include "Debugger/AddressInfo.h"
#include <array>

class Emulator;
struct Pc98Devices;

class Pc98MemoryManager final
{
private:
	Emulator* _emu;
	uint8_t* _ram = nullptr;
	std::array<uint8_t, 65536> _ports = {};

public:
	explicit Pc98MemoryManager(Emulator* emu) : _emu(emu) {}
	void Map(Pc98Devices& devices);
	void Reset() { _ports.fill(0); }
	uint8_t ReadByte(uint32_t address) const;
	static AddressInfo GetRelativeAddress(AddressInfo address);
	void Report(uint32_t address, uint32_t value, int width, bool write, bool port);
};
