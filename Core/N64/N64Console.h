#pragma once
#include "pch.h"
#include "N64/N64Platform.h"
#include "N64/N64System.h"
#include "N64/N64ControlManager.h"
#include "Shared/CpuType.h"
#include "Shared/Interfaces/IConsole.h"
#include "Shared/MemoryType.h"
#include "Shared/SettingTypes.h"

class Emulator;

class N64Console final : public IConsole
{
private:
	Emulator* _emu;
	bool _useVulkan;
	N64Platform _platform;
	N64Frame _frame;
	N64SaveMemory _save;
	unique_ptr<N64ControlManager> _controlManager;
	optional<ConsoleRegion> _cartridgeRegion;
	uint64_t _masterClock = 0;
	uint32_t _frameCount = 0;

	void ClearSessionInfo();
	void PresentFrame();

public:
	explicit N64Console(Emulator* emu = nullptr, bool useVulkan = true);
	bool IsVulkanActive() const { return _platform.IsVulkanActive(); }

	static vector<string> GetSupportedExtensions() { return { ".z64", ".v64", ".n64" }; }
	static vector<string> GetSupportedSignatures() { return { "\x80\x37\x12\x40", "\x37\x80\x40\x12", "\x40\x12\x37\x80" }; }

	bool Initialize();
	void Shutdown();

	ConsoleType GetConsoleType() override { return ConsoleType::N64; }
	ConsoleRegion GetRegion() override { return _cartridgeRegion.value_or(ConsoleRegion::Ntsc); }
	RomFormat GetRomFormat() override { return _cartridgeRegion ? RomFormat::N64 : RomFormat::Unknown; }

	LoadRomResult LoadRom(VirtualFile& romFile) override;
	void Reset() override;
	void RunFrame() override;
	void SaveBattery() override;
	void Serialize(Serializer&) override {}

	BaseControlManager* GetControlManager() override { return _controlManager.get(); }
	BaseVideoFilter* GetVideoFilter(bool) override;
	PpuFrameInfo GetPpuFrame() override;
	uint32_t GetFrameCount() override { return _frameCount; }
	double GetFps() override { return GetRegion() == ConsoleRegion::Pal ? 50.0 : 60.0; }
	uint64_t GetMasterClock() override { return _masterClock; }
	uint32_t GetMasterClockRate() override { return N64System::MasterClockRate; }
	AudioTrackInfo GetAudioTrackInfo() override { return {}; }
	void ProcessAudioPlayerAction(AudioPlayerActionParams) override {}

	vector<CpuType> GetCpuTypes() override { return { CpuType::Vr4300 }; }
	AddressInfo GetAbsoluteAddress(AddressInfo&) override { return { -1, MemoryType::None }; }
	AddressInfo GetRelativeAddress(AddressInfo&, CpuType) override { return { -1, MemoryType::None }; }
	void GetConsoleState(BaseState&, ConsoleType) override {}
};
