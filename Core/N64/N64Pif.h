// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64Cic.h"
#include "N64Joybus.h"

class N64Pif final
{
public:
	enum class State : uint32_t
	{
		Init,
		WaitLockout,
		WaitGetChecksum,
		WaitCheckChecksum,
		WaitTerminateBoot,
		Run,
		Error
	};
	static constexpr uint32_t RomSize = 0x7C0;

private:
	static constexpr int32_t StepClocks = 10240 * 8;
	N64CartridgeMemory& _cartridge;
	N64Cic _cic;
	std::array<uint8_t, RomSize> _rom = {};
	N64Joybus::Ram _ram = {};
	std::array<uint8_t, 3> _osInfo = {};
	std::array<uint8_t, 6> _cpuChecksum = {};
	State _state = State::Init;
	int64_t _clock = 0;
	int32_t _timeout = 0;
	bool _romLocked = false;
	bool _nmi = false;

	void SwapBootData();
	void Step();
	void ProcessWrite();
	void StoreWord(uint32_t address, uint32_t data);

public:
	N64Joybus Joybus;

	explicit N64Pif(N64CartridgeMemory& cartridge) : _cartridge(cartridge) {}
	bool Load(const std::vector<uint8_t>& rom, const N64Cic& cic);
	void Reset();
	State GetState() const { return _state; }
	uint32_t GetReadDelay() const { return Joybus.GetReadDelay(_ram); }
	uint32_t Read(uint32_t address) const;
	void Write(uint32_t address, uint32_t data);
	void ReadDma(uint32_t address, N64Rdram& ram, uint32_t destination);
	void WriteDma(uint32_t address, const N64Rdram& ram, uint32_t source);

	bool Advance(int64_t clocks)
	{
		_clock -= clocks;
		while(_clock < 0) {
			Step();
		}
		bool pending = _nmi;
		_nmi = false;
		return pending;
	}
};
