#include "N64Platform.h"
#include "N64System.h"
#include "N64AudioResampler.h"
#include <cfenv>
#include <thread_id.hpp>

namespace
{
	class ScopedCoreExecution
	{
	private:
		std::fenv_t _hostEnvironment;

	public:
		explicit ScopedCoreExecution(N64System& machine)
		{
			// VR4300 instructions can change the host thread's rounding mode.
			std::fegetenv(&_hostEnvironment);
			machine.Processors.RestoreRoundingMode();

			// The UI initializes the device, but the emulation thread submits frames.
			// Session operations are serialized, so they share Granite's single slot.
			Util::register_thread_index(0);
		}

		~ScopedCoreExecution()
		{
			std::fesetenv(&_hostEnvironment);
		}
	};
}

struct N64Platform::Session final
{
	N64AudioResampler Audio;
	N64System Machine { true };
	bool VulkanActive = false;
	uint32_t ResolutionScale = 1;

	void Reset(bool softReset)
	{
		ScopedCoreExecution execution(Machine);
		Machine.Reset(softReset);
		Machine.Processors.Reset(softReset);
	}
};

N64Platform::N64Platform() = default;

N64Platform::~N64Platform()
{
	Shutdown();
}

bool N64Platform::Initialize(const N64Boot* boot)
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	if(_session && !boot) {
		return true;
	}
	if(boot && (boot->PifRom.size() != N64Boot::PifSize || boot->SaveData.size() != boot->Cartridge.Save.Size || !boot->Cartridge.Cic.Model)) {
		return false;
	}
	auto session = std::make_unique<Session>();
	if(boot) {
		auto& machine = session->Machine;
		if(!machine.Mount(boot->Cartridge, boot->PifRom, boot->SaveData)) {
			return false;
		}
		machine.Ai.SetSink(&session->Audio);
		if(boot->UseVulkan) {
			if(boot->ResolutionScale > 1 && machine.Graphics.InitializeGpu(boot->ResolutionScale)) {
				session->ResolutionScale = boot->ResolutionScale;
				session->VulkanActive = true;
			} else {
				session->VulkanActive = machine.Graphics.InitializeGpu();
			}
		}
		session->Reset(false);
	}
	_session = std::move(session);
	return true;
}

bool N64Platform::IsVulkanActive() const
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	return _session && _session->VulkanActive;
}

uint32_t N64Platform::GetResolutionScale() const
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	return _session ? _session->ResolutionScale : 1;
}

std::vector<uint8_t> N64Platform::GetSaveData()
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	if(!_session) {
		return {};
	}
	return _session->Machine.Cartridge.GetSaveData();
}

void N64Platform::Reset()
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	if(_session && _session->Machine.Cartridge.IsMounted()) {
		_session->Reset(true);
	}
}

uint32_t N64Platform::RunFrame(N64Frame& frame)
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	if(!_session || !_session->Machine.Cartridge.IsMounted()) {
		return 0;
	}

	ScopedCoreExecution execution(_session->Machine);
	_session->Machine.Graphics.ViOptions = frame.ViOptions;
	_session->Machine.Pif.Joybus.SetInput(frame.Input);
	_session->Audio.Samples.clear();
	uint32_t clocks = _session->Machine.RunFrame();
	frame.Audio.swap(_session->Audio.Samples);
	frame.InputPolled = _session->Machine.Pif.Joybus.IsPolled();
	return clocks;
}

void N64Platform::Present(N64Video& video)
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	if(_session) {
		_session->Machine.Graphics.Present(video);
	}
}

void N64Platform::Shutdown()
{
	std::lock_guard<std::mutex> lock(_sessionMutex);
	_session.reset();
}
