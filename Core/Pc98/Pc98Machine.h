#pragma once
#include "pch.h"
#include "Pc98/Pc98Types.h"
#include "Shared/SettingTypes.h"
#include "Pc98/Pc98MemoryManager.h"
#include "Pc98/Pc98DiskController.h"
#include <atomic>

class Emulator;
class Serializer;
class Pc98ControlManager;
struct Pc98Devices;

class Pc98Machine final
{
private:
	Emulator* _emu;
	Pc98Config _config;
	Pc98MemoryManager _memory;
	Pc98DiskController _disks;
	unique_ptr<Pc98Devices, void (*)(Pc98Devices*)> _devices;
	Pc98Frame _frame = {};
	uint32_t _frameCount = 0;
	uint64_t _clock = 0;
	string _firmware;
	bool _active = false;
	std::atomic<bool> _snapshotEnabled { false };
	std::atomic<uint32_t> _driveActivity { 0 };
	std::atomic<uint8_t> _profileCapture { 0 };
	std::atomic<uint32_t> _clockRate { 0 };
	// Unlike the emulated clock, this counter never jumps when a state is loaded.
	std::atomic<uint64_t> _executedClocks { 0 };

	bool Activate();
	bool Start();
	void Shutdown();
	bool CanSnapshot() const;
	string MediaIdentity(const Pc98DiskController& disks, bool legacy) const;
	bool StreamSnapshot(Serializer& s, Pc98ControlManager& controls, string& error);
	vector<uint8_t> Capture();
	bool Restore(vector<uint8_t>& data);
	void Present();
	static void Instruction(void* context);
	static void Access(void* context, uint32_t address, uint32_t value, int width, int write, int port);

public:
	explicit Pc98Machine(Emulator* emu);
	~Pc98Machine();
	bool Load(const Pc98Startup& media);
	bool RestartFrom(const Pc98Machine& previous);
	bool IsActive() const { return _active; }
	const Pc98Config& GetBootConfig() const { return _config; }
	Pc98Config GetInputConfig() const;
	void SetProfileCapture(bool keyboard, bool mouse);
	uint32_t TakeDriveActivity() { return _driveActivity.exchange(0); }
	uint32_t GetMountedDrives() const { return _disks.GetMountedDrives(); }
	void Reset();
	void Flush();
	bool ChangeDisk(int drive, const string& path, bool writeProtect);
	void SetKey(uint8_t scanCode, bool pressed);
	void SetPointer(int16_t dx, int16_t dy, bool left, bool right, uint8_t joystick);
	bool RunFrame();
	Pc98Frame& GetFrame() { return _frame; }
	uint32_t GetFrameCount() const { return _frameCount; }
	uint64_t GetMasterClock() const { return _clock; }
	uint32_t GetMasterClockRate() const { return _clockRate.load(); }
	uint64_t GetExecutedClocks() const { return _executedClocks.load(std::memory_order_relaxed); }
	bool SupportsSaveStates() const { return _snapshotEnabled.load(); }
	// Replaying frames cannot undo messages sent to a host MIDI device.
	bool SupportsRewind() const { return SupportsSaveStates() && !_config.Midi; }
	int GetDriveInfo(int drive, string& path) const { return _disks.GetDriveInfo(drive, path); }
	void Serialize(Serializer& s, Pc98ControlManager& controls);
	Pc98Registers ReadRegisters() const;
	uint8_t ReadByte(uint32_t address) const;
	int Decode(uint32_t address, char* text, int capacity, uint8_t* bytes) const;
};
