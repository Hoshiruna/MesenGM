#include "pch.h"
#include "N64/N64Console.h"
#include "N64/N64Cartridge.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/BatteryManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/FirmwareHelper.h"
#include "Shared/MessageManager.h"
#include "Shared/NotificationManager.h"
#include "Shared/Video/BaseVideoFilter.h"
#include "Shared/Video/VideoDecoder.h"

namespace
{
	class N64VideoFilter final : public BaseVideoFilter
	{
	public:
		using BaseVideoFilter::BaseVideoFilter;

		void ApplyFilter(uint16_t* buffer) override
		{
			// The VI adapter has already expanded the pixels to ARGB8888.
			auto crop = GetOverscan();
			const auto* source = reinterpret_cast<const uint32_t*>(buffer) + crop.Top * _baseFrameInfo.Width + crop.Left;
			for(uint32_t y = 0; y < _frameInfo.Height; y++) {
				std::copy_n(source + y * _baseFrameInfo.Width, _frameInfo.Width, GetOutputBuffer() + y * _frameInfo.Width);
			}
		}
	};
}

N64Console::N64Console(Emulator* emu, bool useVulkan) : _emu(emu), _useVulkan(useVulkan)
{
	if(_emu) {
		_controlManager = std::make_unique<N64ControlManager>(_emu);
	}
}

BaseVideoFilter* N64Console::GetVideoFilter(bool)
{
	return _emu ? new N64VideoFilter(_emu) : nullptr;
}

bool N64Console::Initialize()
{
	return _platform.Initialize();
}

void N64Console::Shutdown()
{
	_platform.Shutdown();
	ClearSessionInfo();
}

void N64Console::ClearSessionInfo()
{
	_cartridgeRegion.reset();
	_frame = {};
	_save = {};
	_masterClock = 0;
	_frameCount = 0;
}

LoadRomResult N64Console::LoadRom(VirtualFile& romFile)
{
	N64Cartridge cartridge;
	LoadRomResult result = cartridge.Load(romFile);
	if(result != LoadRomResult::Success) {
		return result;
	}

	N64Boot boot { cartridge, {}, _useVulkan, {} };
	if(_emu) {
		boot.ResolutionScale = _emu->GetSettings()->GetN64Config()->ResolutionScale;
	}
	FirmwareType type = cartridge.IsPal ? FirmwareType::N64PifPal : FirmwareType::N64PifNtsc;
	if(!FirmwareHelper::LoadRequiredFirmware(_emu, type, boot.PifFilename(), N64Boot::PifSize, boot.PifRom)) {
		return LoadRomResult::Failure;
	}
	if(cartridge.Save.Size) {
		if(_emu) {
			boot.SaveData = _emu->GetBatteryManager()->LoadBattery(cartridge.Save.Extension);
		}
		if(!boot.SaveData.empty() && boot.SaveData.size() != cartridge.Save.Size) {
			MessageManager::DisplayMessage("N64", "Unexpected cartridge save size. The existing save was left untouched.");
			return LoadRomResult::Failure;
		}
		boot.SaveData.resize(cartridge.Save.Size, 0xFF);
	}

	ClearSessionInfo();
	if(!_platform.Initialize(&boot)) {
		return LoadRomResult::Failure;
	}
	_cartridgeRegion = cartridge.IsPal ? ConsoleRegion::Pal : ConsoleRegion::Ntsc;
	_save = cartridge.Save;
	uint32_t scale = _platform.GetResolutionScale();
	_frame.Video.Configure(cartridge.IsPal, scale);
	if(_emu && _useVulkan) {
		if(IsVulkanActive()) {
			MessageManager::Log("N64: Vulkan RDP enabled at " + std::to_string(scale) + "x");
			if(scale != boot.ResolutionScale) {
				MessageManager::DisplayMessage("N64", "The requested resolution is unavailable. Using 1x.");
			}
		} else {
			MessageManager::DisplayMessage("N64", "Vulkan initialization failed. Only CPU-drawn graphics are available.");
		}
	}
	return LoadRomResult::Success;
}

void N64Console::SaveBattery()
{
	if(_emu && _save.Size) {
		auto data = _platform.GetSaveData();
		if(data.size() == _save.Size) {
			_emu->GetBatteryManager()->SaveBattery(_save.Extension, data.data(), _save.Size);
		}
	}
}

void N64Console::Reset()
{
	// A soft reset keeps the session timeline and RDRAM intact.
	_platform.Reset();
	std::fill(_frame.Video.Pixels.begin(), _frame.Video.Pixels.end(), 0xFF000000);
	_frame.Audio.clear();
}

void N64Console::RunFrame()
{
	if(!_cartridgeRegion) {
		return;
	}
	if(_controlManager) {
		auto config = _emu->GetSettings()->GetN64Config();
		_frame.ViOptions = { config->AntiAliasing, config->Bilinear, config->Divot, config->DitherFilter };
		_frame.ViOptions.FrameInterpolation = config->FrameInterpolation && !_emu->GetSettings()->IsFastForward();
		_controlManager->ApplyConfig(config);
		_controlManager->UpdateInputState();
		_frame.Input = _controlManager->GetInput();
	}
	uint32_t clocks = _platform.RunFrame(_frame);
	if(!clocks) {
		return;
	}
	_masterClock += clocks;

	if(_emu) {
		if(_frame.InputPolled) {
			_controlManager->SetInputReadFlag();
		}
		// Let GPU readback overlap the frame limiter's wait before presenting this field.
		_emu->ProcessEndOfFrame();
	}
	PresentFrame();
}

void N64Console::PresentFrame()
{
	_platform.Present(_frame.Video);
	_frameCount++;
	if(!_emu) {
		return;
	}
	_emu->GetSoundMixer()->PlayAudioBuffer(_frame.Audio.data(), static_cast<uint32_t>(_frame.Audio.size() / 2), N64Frame::AudioRate);
	double scale = static_cast<double>(N64Video::Width) / _frame.Video.OutputWidth;
	RenderedFrame frame(_frame.Video.Pixels.data(), _frame.Video.OutputWidth, _frame.Video.Height, scale, _frameCount, _controlManager->GetPortStates());
	// Finish decoding before returning the buffer to the reader.
	_emu->GetVideoDecoder()->UpdateFrame(frame, true, false);
	_emu->GetNotificationManager()->SendNotification(ConsoleNotificationType::PpuFrameDone);
}

PpuFrameInfo N64Console::GetPpuFrame()
{
	PpuFrameInfo frame = {};
	if(_cartridgeRegion) {
		frame.FrameBuffer = reinterpret_cast<uint8_t*>(_frame.Video.Pixels.data());
		frame.Width = _frame.Video.OutputWidth;
		frame.Height = _frame.Video.Height;
		frame.FrameBufferSize = static_cast<uint32_t>(_frame.Video.Pixels.size() * sizeof(uint32_t));
	}
	frame.FrameCount = _frameCount;
	frame.ScanlineCount = GetRegion() == ConsoleRegion::Pal ? 312 : 262;
	frame.CycleCount = GetMasterClockRate() / static_cast<uint32_t>(GetFps()) / frame.ScanlineCount;
	return frame;
}
