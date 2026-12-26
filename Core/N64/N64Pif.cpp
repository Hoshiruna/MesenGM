// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64Pif.h"
#include "N64/N64System.h"

bool N64Pif::Load(const std::vector<uint8_t>& rom, const N64Cic& cic)
{
	if(rom.size() != RomSize || !cic.Model) {
		return false;
	}
	std::copy(rom.begin(), rom.end(), _rom.begin());
	_cic = cic;
	return true;
}

void N64Pif::Reset()
{
	_ram = {};
	_osInfo = {};
	_cpuChecksum = {};
	_state = State::Init;
	_clock = 0;
	_timeout = 0;
	_romLocked = false;
	_nmi = false;
	Joybus.Reset();
}

void N64Pif::SwapBootData()
{
	std::swap_ranges(_osInfo.begin(), _osInfo.end(), _ram.begin() + 0x25);
	std::swap_ranges(_cpuChecksum.begin(), _cpuChecksum.end(), _ram.begin() + 0x32);
}

void N64Pif::Step()
{
	_clock += StepClocks;
	if(_timeout > 0) {
		_timeout -= StepClocks;
	}
	uint8_t& command = _ram.back();
	switch(_state) {
		case State::Init:
			// The high-level PIF exchanges decoded boot fields with the cartridge CIC.
			_osInfo = { 0xB4, _cic.Seed, _cic.Seed };
			command = 0;
			SwapBootData();
			_state = State::WaitLockout;
			break;
		case State::WaitLockout:
			if(command & 0x10) {
				_romLocked = true;
				Joybus.Reset();
				_state = State::WaitGetChecksum;
			}
			break;
		case State::WaitGetChecksum:
			if(command & 0x20) {
				SwapBootData();
				command |= 0x80;
				_state = State::WaitCheckChecksum;
			}
			break;
		case State::WaitCheckChecksum:
			if(command & 0x40) {
				if(!_cic.Matches(_cpuChecksum)) {
					_state = State::Error;
					break;
				}
				_osInfo[0] |= 2;
				_cpuChecksum = {};
				_timeout = 6 * N64System::MasterClockRate;
				_state = State::WaitTerminateBoot;
			}
			break;
		case State::WaitTerminateBoot:
			if(command & 8) {
				command = 0;
				_state = State::Run;
			} else if(_timeout <= 0) {
				_state = State::Error;
			}
			break;
		case State::Run: break;
		case State::Error: _nmi = true; break;
	}
}

uint32_t N64Pif::Read(uint32_t address) const
{
	uint32_t offset = address & 0x7FC;
	if(offset < RomSize && _romLocked) {
		return 0;
	}
	const uint8_t* data = offset < RomSize ? &_rom[offset] : &_ram[offset - RomSize];
	return (uint32_t(data[0]) << 24) | (uint32_t(data[1]) << 16) | (uint32_t(data[2]) << 8) | data[3];
}

void N64Pif::StoreWord(uint32_t address, uint32_t data)
{
	uint32_t offset = address & 0x7FC;
	if(offset >= RomSize) {
		for(int i = 0; i < 4; i++) {
			_ram[offset - RomSize + i] = static_cast<uint8_t>(data >> (24 - i * 8));
		}
	}
}

void N64Pif::ProcessWrite()
{
	if(_ram.back() & 1) {
		_ram.back() &= 0xFE;
		Joybus.Configure(_ram);
	}
	Step();
}

void N64Pif::Write(uint32_t address, uint32_t data)
{
	StoreWord(address, data);
	ProcessWrite();
}

void N64Pif::ReadDma(uint32_t address, N64Rdram& ram, uint32_t destination)
{
	if(_ram.back() & 2) {
		_cic.Exchange(&_ram[0x30]);
	} else {
		Joybus.Run(_ram, _cartridge);
	}
	for(uint32_t i = 0; i < 64; i += 4) {
		ram.Write<4>(destination + i, Read(address + i));
	}
}

void N64Pif::WriteDma(uint32_t address, const N64Rdram& ram, uint32_t source)
{
	for(uint32_t i = 0; i < 64; i += 4) {
		StoreWord(address + i, static_cast<uint32_t>(ram.Read<4>(source + i)));
	}
	ProcessWrite();
}
