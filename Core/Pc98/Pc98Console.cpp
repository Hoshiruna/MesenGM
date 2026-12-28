#include "pch.h"
#include "Pc98/Pc98Console.h"
#include "Shared/EventType.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/NotificationManager.h"
#include "Shared/Video/BaseVideoFilter.h"
#include "Shared/Video/VideoDecoder.h"
#include "Shared/RewindManager.h"
#include "Shared/SystemActionManager.h"
#include "Utilities/VirtualFile.h"

namespace
{
	class Pc98VideoFilter final : public BaseVideoFilter
	{
	public:
		using BaseVideoFilter::BaseVideoFilter;

		void ApplyFilter(uint16_t* pixels) override
		{
			const auto crop = GetOverscan();
			auto dest = GetOutputBuffer();
			for(uint32_t y = 0; y < _frameInfo.Height; y++) {
				auto src = pixels + (y + crop.Top) * _baseFrameInfo.Width + crop.Left;
				for(uint32_t x = 0; x < _frameInfo.Width; x++) {
					uint32_t rgb = ((src[x] & 0xF800U) << 8) | ((src[x] & 0x7E0U) << 5) | ((src[x] & 31U) << 3);
					*dest++ = 0xFF000000 | rgb | ((rgb >> 5) & 0x070007) | ((rgb >> 6) & 0x000300);
				}
			}
		}
	};
}

Pc98Console::Pc98Console(Emulator* emu) : _emu(emu), _machine(emu), _controls(emu, _machine)
{
}

vector<string> Pc98Console::GetSupportedExtensions()
{
	return { ".hdi", ".nhd", ".thd", ".hdd", ".d88", ".d98", ".fdi", ".hdm", ".2hd", ".xdf", ".nfd" };
}

LoadRomResult Pc98Console::LoadRom(VirtualFile& file)
{
	const string ext = file.GetFileExtension();
	const auto supported = GetSupportedExtensions();
	if(std::find(supported.begin(), supported.end(), ext) == supported.end()) {
		return LoadRomResult::UnknownType;
	}
	Pc98Startup media;
	if(ext == ".hdi" || ext == ".nhd" || ext == ".thd" || ext == ".hdd") {
		media.HardDisk = file.GetFilePath();
	} else {
		media.Floppies[0] = file.GetFilePath();
		media.WriteProtect[0] = _emu->GetSettings()->GetPc98Config().WriteProtect != 0;
	}
	return file.IsArchive() ? LoadRomResult::Failure : Start(media);
}

LoadRomResult Pc98Console::Start(const Pc98Startup& media)
{
	if(!_machine.Load(media)) {
		return LoadRomResult::Failure;
	}
	_controls.Reset(false);
	return LoadRomResult::Success;
}

LoadRomResult Pc98Console::PowerCycle(unique_ptr<IConsole>& replacement)
{
	auto next = std::make_unique<Pc98Console>(_emu);
	if(!next->_machine.RestartFrom(_machine)) {
		return LoadRomResult::Failure;
	}
	replacement = std::move(next);
	return LoadRomResult::Success;
}

void Pc98Console::Reset()
{
	if(_machine.IsActive()) {
		_emu->GetSoundMixer()->StopAudio(true);
		const bool couldRewind = SupportsRewind();
		_machine.Reset();
		_controls.Reset(true);
		if(couldRewind != SupportsRewind()) {
			_emu->GetRewindManager()->InitHistory();
		}
	}
}

void Pc98Console::SaveBattery()
{
	_machine.Flush();
}

bool Pc98Console::ChangeDisk(int drive, const string& path, bool writeProtect)
{
	return _machine.ChangeDisk(drive, path, writeProtect);
}

void Pc98Console::RunFrame()
{
	if(!_machine.IsActive()) {
		_emu->ProcessEndOfFrame();
		return;
	}
	_emu->ProcessEvent(EventType::StartFrame, CpuType::I386);
	if(_machine.RunFrame()) {
		_emu->GetSystemActionManager()->Reset();
	}
	auto& output = _machine.GetFrame();
	_emu->GetSoundMixer()->PlayAudioBuffer(output.audio, output.samples, Pc98Rate);
	RenderedFrame frame(output.pixels, output.width, output.height, 1.0, _machine.GetFrameCount(), _controls.GetPortStates());
	_emu->GetVideoDecoder()->UpdateFrame(frame, true, _emu->GetRewindManager()->IsRewinding());
	_emu->ProcessEvent(EventType::EndFrame, CpuType::I386);
	_emu->GetNotificationManager()->SendNotification(ConsoleNotificationType::PpuFrameDone);
	_emu->ProcessEndOfFrame();
	// The host already polled the first input packet at load/reset.
	_controls.UpdateInputState();
}

double Pc98Console::GetFps()
{
	const auto& output = _machine.GetFrame();
	return output.clocks ? static_cast<double>(output.clockRate) / output.clocks : 56.42;
}

BaseVideoFilter* Pc98Console::GetVideoFilter(bool)
{
	return new Pc98VideoFilter(_emu);
}

PpuFrameInfo Pc98Console::GetPpuFrame()
{
	auto& output = _machine.GetFrame();
	PpuFrameInfo info = {};
	info.FrameBuffer = reinterpret_cast<uint8_t*>(output.pixels);
	info.Width = output.width;
	info.Height = output.height;
	info.FrameBufferSize = info.Width * info.Height * 2;
	info.FrameCount = _machine.GetFrameCount();
	info.ScanlineCount = output.lines ? output.lines : info.Height;
	info.CycleCount = output.clocks / info.ScanlineCount;
	return info;
}

AddressInfo Pc98Console::GetRelativeAddress(AddressInfo& address, CpuType)
{
	return Pc98MemoryManager::GetRelativeAddress(address);
}

void Pc98Console::Serialize(Serializer& s)
{
	_machine.Serialize(s, _controls);
}
