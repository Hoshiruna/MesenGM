#pragma once

#include "Common.h"
#include "Core/Shared/Audio/BaseSoundManager.h"
#include <array>
#include <audioclient.h>
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <wrl/client.h>

class Emulator;

class WasapiSoundManager final : public BaseSoundManager
{
	struct SoundDeviceInfo
	{
		string Description;
		string Id;
	};

	struct AudioBuffer
	{
		vector<int16_t> Samples;
		uint32_t SampleRate = 0;
		uint32_t Latency = 0;
		bool Stereo = true;
		bool FastForward = false;

		AudioBuffer()
		{
			// Match the largest stereo block produced by SoundMixer.
			Samples.reserve(0x10000);
		}
	};

	enum class Command
	{
		None,
		Pause,
		Stop,
		Shutdown
	};

	Emulator* _emu;
	std::thread _worker;
	std::mutex _mutex;
	std::condition_variable _wake;
	Command _command = Command::None;
	std::array<AudioBuffer, 4> _buffers;
	size_t _readIndex = 0;
	size_t _queued = 0;
	string _requestedDevice;
	std::deque<std::promise<string>> _deviceRequests;
	AudioStatistics _statistics;

	// Only the audio thread accesses the clients and playback state.
	string _audioDeviceId;
	string _audioDeviceName;
	uint32_t _latency = 0;
	uint32_t _bufferFrameCount = 0;
	bool _playing = false;
	bool _waitForHalfBuffer = false;

	Microsoft::WRL::ComPtr<IAudioClient> _audioClient;
	Microsoft::WRL::ComPtr<IAudioRenderClient> _renderClient;

	void Run(std::promise<bool> ready, uint32_t latency);
	void ProcessRequests();
	void SendCommand(Command command);
	vector<SoundDeviceInfo> GetAvailableDeviceInfo();
	string EnumerateDevices();
	bool SelectDevice(const string& deviceName);
	bool Initialize(uint32_t sampleRate, bool isStereo, uint32_t latency);
	void Release();
	void StopPlayback(bool reset);
	void WriteBuffer(const AudioBuffer& buffer, const string& deviceName);
	void UpdateLatency(bool fastForward);
	void LogError(const char* msg, HRESULT hr);

public:
	WasapiSoundManager(Emulator* emu);
	~WasapiSoundManager() override;

	void ProcessEndOfFrame() override;
	void PlayBuffer(int16_t* soundBuffer, uint32_t sampleCount, uint32_t sampleRate, bool isStereo) override;
	void Pause() override;
	void Stop() override;
	AudioStatistics GetStatistics() override;

	string GetAvailableDevices() override;
	void SetAudioDevice(string deviceName) override;
};
