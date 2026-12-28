#pragma once
#include "pch.h"
#include "Pc98/Pc98ControlManager.h"
#include "Pc98/Pc98Machine.h"
#include "Shared/Interfaces/IConsole.h"
#include "Shared/CpuType.h"
#include "Shared/MemoryType.h"

class Pc98Console final : public IConsole
{
private:
	Emulator* _emu;
	Pc98Machine _machine;
	Pc98ControlManager _controls;

public:
	explicit Pc98Console(Emulator* emu);
	Pc98Machine& GetMachine() { return _machine; }
	static vector<string> GetSupportedExtensions();
	static vector<string> GetSupportedSignatures() { return {}; }

	LoadRomResult Start(const Pc98Startup& media);
	LoadRomResult LoadRom(VirtualFile& romFile) override;
	LoadRomResult PowerCycle(unique_ptr<IConsole>& replacement) override;
	void RunFrame() override;
	void Reset() override;
	void SaveBattery() override;
	bool ChangeDisk(int drive, const string& path, bool writeProtect);
	bool SupportsSaveStates() override { return _machine.SupportsSaveStates(); }
	bool SupportsRewind() override { return _machine.SupportsRewind(); }
	bool SupportsRunAhead() override { return false; }
	uint32_t GetStateSizeLimit() override { return Pc98MaxSnapshot; }
	void Serialize(Serializer& s) override;

	ConsoleType GetConsoleType() override { return ConsoleType::Pc98; }
	ConsoleRegion GetRegion() override { return ConsoleRegion::NtscJapan; }
	RomFormat GetRomFormat() override { return RomFormat::Pc98; }
	vector<CpuType> GetCpuTypes() override { return { CpuType::I386 }; }
	BaseControlManager* GetControlManager() override { return &_controls; }
	uint64_t GetMasterClock() override { return _machine.GetMasterClock(); }
	uint32_t GetMasterClockRate() override { return _machine.GetMasterClockRate(); }
	uint32_t GetFrameCount() override { return _machine.GetFrameCount(); }
	double GetFps() override;
	BaseVideoFilter* GetVideoFilter(bool) override;
	PpuFrameInfo GetPpuFrame() override;
	AudioTrackInfo GetAudioTrackInfo() override { return {}; }
	void ProcessAudioPlayerAction(AudioPlayerActionParams) override {}
	AddressInfo GetAbsoluteAddress(AddressInfo& address) override { return address; }
	AddressInfo GetRelativeAddress(AddressInfo& address, CpuType) override;
	void GetConsoleState(BaseState&, ConsoleType) override {}
};
