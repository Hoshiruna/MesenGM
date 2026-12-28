#include "pch.h"
#include "Pc98/Pc98Machine.h"
#include "Pc98/System/Pc98Hardware.h"
#include "Pc98/System/Pc98Debug.h"
#include "Shared/CpuType.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/RewindManager.h"
#include "Shared/MessageManager.h"
#include "Utilities/FolderUtilities.h"
#include <iterator>
#include <mutex>

namespace
{
	// Legacy callbacks and the SoftFloat environment require one active machine per process.
	std::mutex sessionLock;
	Pc98Machine* activeMachine = nullptr;

	class DebugScope
	{
	private:
		Pc98Devices& _devices;
		Pc98Hooks _hooks;
		const Pc98Hooks* _previous;

	public:
		DebugScope(Pc98Devices& devices, Pc98Hooks hooks) : _devices(devices), _hooks(hooks), _previous(devices.hooks)
		{
			_devices.hooks = hooks.context ? &_hooks : nullptr;
		}
		~DebugScope() { _devices.hooks = _previous; }
	};

}

Pc98Machine::Pc98Machine(Emulator* emu) : _emu(emu), _memory(emu), _devices(Pc98AllocateBoard(), Pc98FreeBoard)
{
	_frame.width = 640;
	_frame.height = 400;
}

Pc98Machine::~Pc98Machine()
{
	std::lock_guard<std::mutex> lock(sessionLock);
	Shutdown();
}

bool Pc98Machine::Load(const Pc98Startup& media)
{
	std::lock_guard<std::mutex> lock(sessionLock);
	if(!_devices || _active || (activeMachine && activeMachine->_emu != _emu)) {
		return false;
	}
	_config = media.ProfileId.empty() ? _emu->GetSettings()->GetPc98Config() : media.Settings;
	if(!media.ProfileId.empty()) {
		// Named machines never write through to a shared base image.
		_config.DiskOverlay = 1;
	}
	if(!_disks.Configure(media, _config.DiskOverlay != 0)) {
		return false;
	}
	SetProfileCapture(_config.Keyboard != 0, _config.Mouse != 0);
	return Activate();
}

bool Pc98Machine::RestartFrom(const Pc98Machine& previous)
{
	std::lock_guard<std::mutex> lock(sessionLock);
	if(!_devices || activeMachine != &previous || _emu != previous._emu) {
		return false;
	}
	_config = previous.GetInputConfig();
	_config.DiskOverlay = previous._config.DiskOverlay;
	_disks.CopyDrives(previous._disks);
	SetProfileCapture(_config.Keyboard != 0, _config.Mouse != 0);
	return Activate();
}

bool Pc98Machine::Activate()
{
	_firmware = FolderUtilities::CombinePath(FolderUtilities::GetFirmwareFolder(), "PC98");
	FolderUtilities::CreateFolder(_firmware);

	// Emulator keeps the previous console alive until the replacement has loaded successfully.
	auto previous = activeMachine;
	vector<uint8_t> checkpoint;
	if((previous && !previous->_disks.Flush()) || !_disks.OpenImages()) {
		return false;
	}
	if(previous) {
		checkpoint = previous->Capture();
		if(checkpoint.empty()) {
			return false;
		}
		previous->Shutdown();
	}
	if(Start()) {
		return true;
	}
	if(previous && previous->Start() && !previous->Restore(checkpoint)) {
		previous->Reset();
	}
	return false;
}

bool Pc98Machine::Start()
{
	static constexpr const char* models[] = { "VX", "VM", "EPSON" };
	const auto index = static_cast<unsigned>(_config.Model);
	const char* model = models[index < std::size(models) ? index : 0];
#ifdef _WIN32
	const char* midi = _config.Midi ? "default" : "";
#else
	const char* midi = _config.Midi ? "/dev/midi" : "";
#endif
	Pc98Boot boot { _firmware.c_str(), _disks.GetBootPath().c_str(), model, midi, std::clamp(_config.Multiplier, 1U, 100U), std::min(120U, _config.Memory), _config.SoundBoard, _disks.IsHardDisk(), _config.BaseClock20 != 0 };
	_disks.Bind();
	if(!Pc98Initialize(&boot, _devices.get())) {
		_disks.Unbind();
		return false;
	}
	if(!_disks.RestoreDrives()) {
		Pc98Terminate();
		_disks.Unbind();
		return false;
	}
	_frame.clockRate = (boot.baseClock20 ? 1996800U : 2457600U) * boot.multiplier;
	_clockRate = _frame.clockRate;
	_active = true;
	activeMachine = this;
	_snapshotEnabled = CanSnapshot();
	_memory.Map(*_devices);
	return true;
}

void Pc98Machine::Shutdown()
{
	if(_active) {
		_snapshotEnabled = false;
		Pc98Terminate();
		_disks.Unbind();
		_active = false;
		activeMachine = nullptr;
	}
}

void Pc98Machine::Reset()
{
	if(_active) {
		_memory.Reset();
		Pc98ResetHardware();
		if(!_disks.RefreshAfterReset()) {
			MessageManager::DisplayMessage("Error", "PC-98 could not reopen a disk after reset.");
		}
		_snapshotEnabled = CanSnapshot();
		_frame.samples = _frame.clocks = _frame.lines = 0;
		Pc98CopyVideo(&_frame);
	}
}

void Pc98Machine::Flush()
{
	if(_active && !_disks.Flush()) {
		MessageManager::DisplayMessage("Error", "PC-98 disk changes could not be saved.");
	}
}

bool Pc98Machine::ChangeDisk(int drive, const string& path, bool writeProtect)
{
	if(!_active || _emu->GetRewindManager()->IsRewinding()) {
		return false;
	}
	bool changed = _disks.ChangeDisk(drive, path, writeProtect);
	const bool wasEnabled = _snapshotEnabled.exchange(CanSnapshot());
	if(changed || (wasEnabled && !_snapshotEnabled.load())) {
		_emu->GetRewindManager()->InitHistory();
	}
	return changed;
}

Pc98Config Pc98Machine::GetInputConfig() const
{
	if(!_disks.HasProfile()) {
		return _emu->GetSettings()->GetPc98Config();
	}
	// The shortcut thread also polls keyboard capture while the CPU is running.
	Pc98Config input = _config;
	uint8_t capture = _profileCapture.load();
	input.Keyboard = capture & 1;
	input.Mouse = (capture >> 1) & 1;
	return input;
}

void Pc98Machine::SetProfileCapture(bool keyboard, bool mouse)
{
	_profileCapture = (keyboard ? 1 : 0) | (mouse ? 2 : 0);
}

void Pc98Machine::SetKey(uint8_t scanCode, bool pressed)
{
	if(_active) {
		Pc98SendKey(scanCode, pressed);
	}
}

void Pc98Machine::SetPointer(int16_t dx, int16_t dy, bool left, bool right, uint8_t joystick)
{
	_devices->mouseX = static_cast<int16_t>(std::clamp(_devices->mouseX + dx, -32768, 32767));
	_devices->mouseY = static_cast<int16_t>(std::clamp(_devices->mouseY + dy, -32768, 32767));
	// The 8255 button inputs are active low.
	_devices->buttons = (left ? 0 : 0x80) | (right ? 0 : 0x20);
	_devices->joystick = joystick;
}

bool Pc98Machine::RunFrame()
{
	bool resetRequested;
	{
		DebugScope debug(*_devices, { _emu->InternalGetDebugger() ? this : nullptr, Instruction, Access });
		Pc98BeginFrame();
		while(Pc98ExecuteSlice()) {
			// The display event ends the frame after vertical retrace.
		}
		resetRequested = Pc98EndFrame(&_frame) != 0;
		_clockRate = _frame.clockRate;
		if(_devices->driveActivity) {
			_driveActivity.fetch_or(_devices->driveActivity);
			_devices->driveActivity = 0;
		}
	}
	Present();
	_frameCount++;
	_clock += _frame.clocks;
	_executedClocks.fetch_add(_frame.clocks, std::memory_order_relaxed);
	return resetRequested;
}

void Pc98Machine::Present()
{
	Pc98CopyAudio(&_frame);
	Pc98CopyVideo(&_frame);
}

void Pc98Machine::Instruction(void* context)
{
	static_cast<Pc98Machine*>(context)->_emu->ProcessInstruction<CpuType::I386>();
}

void Pc98Machine::Access(void* context, uint32_t address, uint32_t value, int width, int write, int port)
{
	static_cast<Pc98Machine*>(context)->_memory.Report(address, value, width, write != 0, port != 0);
}

Pc98Registers Pc98Machine::ReadRegisters() const
{
	Pc98Registers registers = {};
	if(_active) {
		Pc98ReadRegisters(&registers);
	}
	return registers;
}

uint8_t Pc98Machine::ReadByte(uint32_t address) const
{
	return _active ? _memory.ReadByte(address) : 0;
}

int Pc98Machine::Decode(uint32_t address, char* text, int capacity, uint8_t* bytes) const
{
	return _active ? Pc98Decode(address, text, capacity, bytes) : 0;
}
