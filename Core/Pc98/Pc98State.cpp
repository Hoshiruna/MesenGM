#include "pch.h"
#include "Pc98/Pc98Machine.h"
#include "Pc98/Pc98ControlManager.h"
#include "Pc98/System/Pc98StateStream.h"
#include "Pc98/System/Pc98Hardware.h"
#include "Shared/Emulator.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/RewindManager.h"
#include "Shared/MessageManager.h"
#include "Utilities/Serializer.h"

struct Pc98StateStream
{
	vector<uint8_t>& data;
	size_t start = 0;
	uint32_t position = 0;
	bool failed = false;
};

uint32_t state_remaining(const Pc98StateStream* stream)
{
	return static_cast<uint32_t>(stream->data.size() - stream->start) - stream->position;
}

uint32_t state_read(Pc98StateStream* stream, void* data, uint32_t size)
{
	if(!size) {
		return 0;
	}
	if(!data || stream->failed || size > state_remaining(stream)) {
		stream->failed = true;
		return 0;
	}
	memcpy(data, stream->data.data() + stream->start + stream->position, size);
	stream->position += size;
	return size;
}

uint32_t state_write(Pc98StateStream* stream, const void* data, uint32_t size)
{
	if(!size) {
		return 0;
	}
	if(!data || stream->failed || size > Pc98MaxState - stream->position) {
		stream->failed = true;
		return 0;
	}
	// Most writes append RAM or device data. Only section headers are rewritten.
	const size_t offset = stream->start + stream->position;
	const auto* bytes = static_cast<const uint8_t*>(data);
	const size_t overwrite = std::min<size_t>(size, stream->data.size() - offset);
	if(overwrite) {
		memcpy(stream->data.data() + offset, bytes, overwrite);
	}
	if(overwrite < size) {
		try {
			stream->data.insert(stream->data.end(), bytes + overwrite, bytes + size);
		} catch(const std::bad_alloc&) {
			stream->failed = true;
			return 0;
		}
	}
	stream->position += size;
	return size;
}

// Device sections backfill their sizes after writing the payload.
long state_seek(Pc98StateStream* stream, long offset)
{
	if(stream->failed || offset < 0 || static_cast<size_t>(offset) > stream->data.size() - stream->start) {
		stream->failed = true;
		return -1;
	}
	stream->position = static_cast<uint32_t>(offset);
	return offset;
}

bool Pc98Machine::CanSnapshot() const
{
	return _active && _disks.CanSnapshot();
}

string Pc98Machine::MediaIdentity(const Pc98DiskController& disks, bool legacy) const
{
	string id = "np2-5939e0c6-2/" + std::to_string(_config.Model) + "/" + std::to_string(_config.Memory) +
		"/" + std::to_string(_config.Multiplier) + "/" + std::to_string(_config.SoundBoard) + "/" + std::to_string(_config.BaseClock20);
	if(!legacy) {
		id += "/3/" + std::to_string(_config.Midi) + "/" + std::to_string(_config.DiskOverlay);
	}
	return disks.MediaIdentity(id, legacy);
}

vector<uint8_t> Pc98Machine::Capture()
{
	vector<uint8_t> data;
	Pc98StateStream output { data };
	if(!_active || Pc98SaveDevices(&output) < 0 || output.failed) {
		return {};
	}
	return data;
}

static bool CheckDevices(vector<uint8_t>& data)
{
	Pc98StateStream check { data };
	return !data.empty() && data.size() <= Pc98MaxState && Pc98CheckDevices(&check) == 0 && !check.failed;
}

static bool LoadDevices(vector<uint8_t>& data)
{
	Pc98StateStream input { data };
	return Pc98LoadDevices(&input) == 0 && !input.failed;
}

bool Pc98Machine::Restore(vector<uint8_t>& data)
{
	return _active && CheckDevices(data) && LoadDevices(data);
}

static bool HasHostFields(Serializer& s, bool legacy)
{
	if(s.GetStoredSize("frames") != sizeof(uint32_t) || s.GetStoredSize("clock") != sizeof(uint64_t) ||
		s.GetStoredSize("frameClocks") != sizeof(uint32_t) || s.GetStoredSize("rate") != sizeof(uint32_t) ||
		s.GetStoredSize("np2Size") != sizeof(uint32_t) || s.GetStoredSize("controls.pollCounter") != sizeof(uint32_t) ||
		s.GetStoredSize("controls.input.keys") != 16) {
		return false;
	}
	if(legacy) {
		return true;
	}
	return s.GetStoredSize("pc98Version") == sizeof(uint32_t) && s.GetStoredSize("width") == sizeof(uint32_t) &&
		s.GetStoredSize("height") == sizeof(uint32_t) && s.GetStoredSize("lines") == sizeof(uint32_t);
}

void Pc98Machine::Serialize(Serializer& s, Pc98ControlManager& controls)
{
	if(s.GetFormat() == SerializeFormat::Map) {
		Pc98Registers cpu = ReadRegisters();
		SV(cpu.eax);
		SV(cpu.ebx);
		SV(cpu.ecx);
		SV(cpu.edx);
		SV(cpu.esi);
		SV(cpu.edi);
		SV(cpu.ebp);
		SV(cpu.esp);
		SV(cpu.cs);
		SV(cpu.ds);
		SV(cpu.es);
		SV(cpu.fs);
		SV(cpu.gs);
		SV(cpu.ss);
		SV(cpu.eip);
		SV(cpu.eflags);
		SV(cpu.csBase);
		SV(cpu.cr0);
		SV(cpu.cycles);
		return;
	}
	string error = s.IsSaving() ? "PC-98 snapshot failed." : "SaveStateInvalidFile";
	try {
		if(StreamSnapshot(s, controls, error)) {
			return;
		}
	} catch(const std::bad_alloc&) {
		// Leave existing save slots intact if there is no room for the snapshot.
	}
	s.SetErrorFlag();
	MessageManager::DisplayMessage("SaveStates", error);
}

bool Pc98Machine::StreamSnapshot(Serializer& s, Pc98ControlManager& controls, string& error)
{
	if(!CanSnapshot() || !Pc98FlushFloppy()) {
		return false;
	}
	const bool saving = s.IsSaving();
	const bool legacy = !saving && !s.ContainsKey("pc98Version");
	if(!saving && (!HasHostFields(s, legacy) || s.GetStoredSize("media") > 1024 * 1024)) {
		return false;
	}
	Pc98DiskController pending;
	if(legacy) {
		if(_config.Midi || !_disks.CanLoadLegacy()) {
			return false;
		}
	} else {
		uint32_t version = 3;
		s.Stream(version, "pc98Version");
		if(version != 3 || !_disks.StreamMedia(s, pending, error)) {
			return false;
		}
	}

	const auto current = MediaIdentity(saving || legacy ? _disks : pending, legacy);
	string identity = saving ? current : "";
	s.Stream(identity, "media");
	if(current.empty() || identity != current) {
		error = "PC-98 disk images or machine settings have changed.";
		return false;
	}

	// Stage host fields before the first change to the mounted disks or devices.
	uint32_t frames = _frameCount, clocks = _frame.clocks, rate = _frame.clockRate;
	uint64_t clock = _clock;
	s.Stream(frames, "frames");
	s.Stream(clock, "clock");
	s.Stream(clocks, "frameClocks");
	s.Stream(rate, "rate");
	if(!rate) {
		return false;
	}

	uint32_t width = _frame.width, height = _frame.height, lines = _frame.lines;
	if(!legacy) {
		s.Stream(width, "width");
		s.Stream(height, "height");
		s.Stream(lines, "lines");
		if(!width || width > Pc98Pitch || !height || height > Pc98Rows ||
			(!saving && s.GetStoredSize("pixels") != width * height * sizeof(uint16_t))) {
			return false;
		}
	}

	vector<uint8_t> data;
	uint32_t size = 0;
	if(saving) {
		// Write directly into the snapshot so extended RAM is copied only once.
		s.ReserveAdditional((std::min(_config.Memory, 120U) + 4) * 1024 * 1024 + width * height * sizeof(uint16_t));
		size = s.AppendBinary("np2", [](vector<uint8_t>& buffer) {
			Pc98StateStream output { buffer, buffer.size() };
			return Pc98SaveDevices(&output) >= 0 && !output.failed;
		});
	}
	s.Stream(size, "np2Size");
	if(s.HasError() || !size || size > Pc98MaxState || (!saving && s.GetStoredSize("np2") != size)) {
		return false;
	}
	if(!saving) {
		data.resize(size);
		s.StreamArray(data.data(), size, "np2");
	}
	vector<uint16_t> pixels;
	if(!legacy) {
		if(!saving) {
			pixels.resize(width * height);
		}
		s.StreamArray(saving ? _frame.pixels : pixels.data(), width * height, "pixels");
	}
	auto input = controls.GetState();
	s.Stream(input, "controls");
	if(saving || s.HasError()) {
		return !s.HasError();
	}

	if(!CheckDevices(data)) {
		return false;
	}
	auto backup = Capture();
	if(backup.empty() || (!legacy && !_disks.FlushRemoved(pending))) {
		return false;
	}
	if((!legacy && !_disks.ExchangeMedia(pending)) || !LoadDevices(data)) {
		bool disksOk = legacy || _disks.ExchangeMedia(pending);
		if(!Restore(backup) || !disksOk) {
			Reset();
			controls.Reset(true);
			_snapshotEnabled = disksOk && CanSnapshot();
		}
		return false;
	}

	controls.SetState(input);
	_frameCount = frames;
	_clock = clock;
	_frame.clocks = clocks;
	_frame.clockRate = rate;
	_clockRate = rate;
	_frame.samples = 0;
	_frame.lines = lines;
	_frame.width = width;
	_frame.height = height;
	if(!legacy) {
		_devices->surface.width = width;
		_devices->surface.height = height;
		std::copy(pixels.begin(), pixels.end(), _frame.pixels);
		for(uint32_t y = 0; y < height; y++) {
			memcpy(_devices->pixels + y * Pc98Pitch, _frame.pixels + y * width, width * sizeof(uint16_t));
		}
	}
	_memory.Reset();
	if(!_emu->GetRewindManager()->IsRewinding()) {
		_emu->GetSoundMixer()->StopAudio(true);
	}
	return true;
}
