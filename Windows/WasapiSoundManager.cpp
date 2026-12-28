#include "Common.h"
#include "WasapiSoundManager.h"
#include "Core/Shared/Audio/SoundMixer.h"
#include "Core/Shared/Emulator.h"
#include "Core/Shared/EmuSettings.h"
#include "Core/Shared/MessageManager.h"
#include "Utilities/UTF8Util.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <Functiondiscoverykeys_devpkey.h>
#include <utility>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

WasapiSoundManager::WasapiSoundManager(Emulator* emu) : _emu(emu)
{
	const AudioConfig& config = _emu->GetSettings()->GetAudioConfig();
	_requestedDevice = config.AudioDevice ? config.AudioDevice : "";
	std::promise<bool> ready;
	auto initialized = ready.get_future();
	_worker = std::thread(&WasapiSoundManager::Run, this, std::move(ready), config.AudioLatency);
	if(initialized.get()) {
		_emu->GetSoundMixer()->RegisterAudioDevice(this);
	} else {
		_worker.join();
		MessageManager::DisplayMessage("Error", "CouldNotInitializeAudioSystem");
	}
}

WasapiSoundManager::~WasapiSoundManager()
{
	if(!_worker.joinable()) {
		return;
	}
	if(_emu->GetSoundMixer()) {
		_emu->GetSoundMixer()->RegisterAudioDevice(nullptr);
	}
	SendCommand(Command::Shutdown);
	_worker.join();
}

void WasapiSoundManager::Run(std::promise<bool> ready, uint32_t latency)
{
	// The caller can be a Windows pool thread that the Shell later needs as an STA.
	HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if(FAILED(hr)) {
		LogError("CoInitializeEx failed.", hr);
		ready.set_value(false);
		return;
	}

	SelectDevice(_requestedDevice);
	bool initialized = Initialize(48000, true, latency);
	ready.set_value(initialized);
	if(initialized) {
		ProcessRequests();
	}
	Release();
	CoUninitialize();
}

void WasapiSoundManager::ProcessRequests()
{
	AudioBuffer buffer;
	string deviceName;
	while(true) {
		std::unique_lock<std::mutex> lock(_mutex);
		_statistics = BaseSoundManager::GetStatistics();
		_wake.wait(lock, [this] {
			return _command != Command::None || _queued > 0 || !_deviceRequests.empty();
		});

		// Never hold the queue lock across calls into the audio driver.
		if(_command != Command::None) {
			Command command = std::exchange(_command, Command::None);
			lock.unlock();
			if(command == Command::Shutdown) {
				return;
			}
			StopPlayback(command == Command::Stop);
		} else if(!_deviceRequests.empty()) {
			auto request = std::move(_deviceRequests.front());
			_deviceRequests.pop_front();
			lock.unlock();
			request.set_value(EnumerateDevices());
		} else {
			std::swap(buffer, _buffers[_readIndex]);
			_readIndex = (_readIndex + 1) % _buffers.size();
			_queued--;
			deviceName = _requestedDevice;
			lock.unlock();

			WriteBuffer(buffer, deviceName);
			UpdateLatency(buffer.FastForward);
		}
	}
}

void WasapiSoundManager::SendCommand(Command command)
{
	{
		std::lock_guard<std::mutex> lock(_mutex);
		_queued = 0;
		// A subsequent pause must not cancel a pending buffer reset.
		if(command != Command::Pause || _command == Command::None) {
			_command = command;
		}
	}
	_wake.notify_one();
}

void WasapiSoundManager::Pause()
{
	SendCommand(Command::Pause);
}

void WasapiSoundManager::Stop()
{
	SendCommand(Command::Stop);
}

AudioStatistics WasapiSoundManager::GetStatistics()
{
	std::lock_guard<std::mutex> lock(_mutex);
	return _statistics;
}

void WasapiSoundManager::PlayBuffer(int16_t* soundBuffer, uint32_t sampleCount, uint32_t sampleRate, bool isStereo)
{
	{
		std::lock_guard<std::mutex> lock(_mutex);
		if(_queued == _buffers.size()) {
			// Bound the backlog when emulation runs faster than the output device.
			return;
		}

		AudioBuffer& buffer = _buffers[(_readIndex + _queued) % _buffers.size()];
		buffer.Samples.assign(soundBuffer, soundBuffer + sampleCount * (isStereo ? 2 : 1));
		buffer.SampleRate = sampleRate;
		buffer.Stereo = isStereo;
		buffer.Latency = _emu->GetSettings()->GetAudioConfig().AudioLatency;
		buffer.FastForward = _emu->GetSettings()->IsFastForward();
		_queued++;
	}
	_wake.notify_one();
}

void WasapiSoundManager::ProcessEndOfFrame()
{
	const char* device = _emu->GetSettings()->GetAudioConfig().AudioDevice;
	std::lock_guard<std::mutex> lock(_mutex);
	_requestedDevice = device ? device : "";
}

void WasapiSoundManager::SetAudioDevice(string deviceName)
{
	std::lock_guard<std::mutex> lock(_mutex);
	_requestedDevice = std::move(deviceName);
}

string WasapiSoundManager::GetAvailableDevices()
{
	if(!_worker.joinable()) {
		return "Default||";
	}
	std::promise<string> request;
	auto result = request.get_future();
	{
		std::lock_guard<std::mutex> lock(_mutex);
		_deviceRequests.push_back(std::move(request));
	}
	_wake.notify_one();
	return result.get();
}

vector<WasapiSoundManager::SoundDeviceInfo> WasapiSoundManager::GetAvailableDeviceInfo()
{
	ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
	if(FAILED(hr)) {
		LogError("IMMDeviceEnumerator creation failed.", hr);
		return {};
	}

	ComPtr<IMMDeviceCollection> collection;
	hr = enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection);
	if(FAILED(hr)) {
		LogError("EnumAudioEndpoints failed.", hr);
		return {};
	}

	UINT count = 0;
	collection->GetCount(&count);

	vector<SoundDeviceInfo> devices;

	for(UINT i = 0; i < count; i++) {
		ComPtr<IMMDevice> device;
		if(SUCCEEDED(collection->Item(i, &device))) {
			LPWSTR deviceId = nullptr;
			if(SUCCEEDED(device->GetId(&deviceId))) {
				ComPtr<IPropertyStore> props;
				if(SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props))) {
					PROPVARIANT varName;
					PropVariantInit(&varName);
					if(SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &varName))) {
						SoundDeviceInfo info;
						info.Description = utf8::utf8::encode(varName.pwszVal);
						info.Id = utf8::utf8::encode(deviceId);
						devices.push_back(info);
						PropVariantClear(&varName);
					}
				}
				CoTaskMemFree(deviceId);
			}
		}
	}

	return devices;
}

string WasapiSoundManager::EnumerateDevices()
{
	string deviceString = "Default||";
	for(SoundDeviceInfo device : GetAvailableDeviceInfo()) {
		deviceString += device.Description + "||"s;
	}
	return deviceString;
}

bool WasapiSoundManager::SelectDevice(const string& deviceName)
{
	if(_audioDeviceName == deviceName) {
		return false;
	}

	_audioDeviceName = deviceName;
	// An empty ID selects the default endpoint if the requested device is missing.
	string deviceId;
	if(!deviceName.empty() && deviceName != "Default") {
		for(const SoundDeviceInfo& device : GetAvailableDeviceInfo()) {
			if(device.Description == deviceName) {
				deviceId = device.Id;
				break;
			}
		}
	}
	bool changed = deviceId != _audioDeviceId;
	_audioDeviceId = std::move(deviceId);
	return changed;
}

void WasapiSoundManager::LogError(const char* msg, HRESULT hr)
{
	LPSTR messageBuffer = nullptr;
	size_t size = FormatMessageA(
		FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
		NULL,
		hr,
		LANG_USER_DEFAULT,
		(LPSTR)&messageBuffer,
		0,
		NULL);

	string errorMsg = size ? string(messageBuffer, size) : "";
	LocalFree(messageBuffer);
	MessageManager::Log("[WASAPI] " + string(msg) + " Error: " + errorMsg + " (" + std::to_string(hr) + ")");
}

bool WasapiSoundManager::Initialize(uint32_t sampleRate, bool isStereo, uint32_t latency)
{
	HRESULT hr;
	_sampleRate = sampleRate;
	_isStereo = isStereo;
	_latency = latency;

	ComPtr<IMMDeviceEnumerator> enumerator;
	hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&enumerator);
	if(FAILED(hr)) {
		LogError("IMMDeviceEnumerator creation failed.", hr);
		return false;
	}

	ComPtr<IMMDevice> device;
	if(!_audioDeviceId.empty()) {
		std::wstring deviceId = utf8::utf8::decode(_audioDeviceId);
		hr = enumerator->GetDevice(deviceId.c_str(), &device);
		if(FAILED(hr)) {
			LogError("IMMDeviceEnumerator::GetDevice failed.", hr);
		}
	}

	if(!device) {
		hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
		if(FAILED(hr)) {
			LogError("IMMDeviceEnumerator::GetDefaultAudioEndpoint failed.", hr);
		}
	}

	hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void**)&_audioClient);
	if(FAILED(hr)) {
		LogError("IAudioClient::Activate failed.", hr);
		return false;
	}

	WAVEFORMATEX waveFormat = {};
	waveFormat.wFormatTag = WAVE_FORMAT_PCM;
	waveFormat.nChannels = isStereo ? 2 : 1;
	waveFormat.nSamplesPerSec = sampleRate;
	waveFormat.wBitsPerSample = 16;
	waveFormat.nBlockAlign = (waveFormat.wBitsPerSample / 8) * waveFormat.nChannels;
	waveFormat.nAvgBytesPerSec = waveFormat.nSamplesPerSec * waveFormat.nBlockAlign;
	waveFormat.cbSize = 0;

	//Make the buffer at least 100ms long, or 2x the size of the requested latency (whichever is bigger)
	REFERENCE_TIME bufferDuration = (REFERENCE_TIME)std::max(50U, latency) * 10000 * 2;

	//Init in shared mode
	hr = _audioClient->Initialize(
		AUDCLNT_SHAREMODE_SHARED,
		AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
		bufferDuration,
		0,
		&waveFormat,
		NULL);

	if(FAILED(hr)) {
		LogError("IAudioClient::Initialize failed.", hr);
		return false;
	}

	hr = _audioClient->GetBufferSize(&_bufferFrameCount);
	if(FAILED(hr)) {
		LogError("IAudioClient::GetBufferSize failed.", hr);
		return false;
	}
	//Used to display buffer size in debug overlay
	_bufferSize = _bufferFrameCount * waveFormat.nBlockAlign;

	hr = _audioClient->GetService(__uuidof(IAudioRenderClient), (void**)&_renderClient);
	if(FAILED(hr)) {
		LogError("IAudioClient::GetService failed.", hr);
		return false;
	}

	return true;
}

void WasapiSoundManager::Release()
{
	StopPlayback(true);
	_renderClient.Reset();
	_audioClient.Reset();
}

void WasapiSoundManager::StopPlayback(bool reset)
{
	if(_playing && _audioClient) {
		_audioClient->Stop();
		_playing = false;
	}
	if(reset) {
		if(_audioClient) {
			_audioClient->Reset();
		}
		_waitForHalfBuffer = false;
		ResetStats();
	}
}

void WasapiSoundManager::UpdateLatency(bool fastForward)
{
	if(!_audioClient) {
		return;
	}
	UINT32 paddingFrames = 0;
	HRESULT hr = _audioClient->GetCurrentPadding(&paddingFrames);
	if(FAILED(hr)) {
		LogError("IAudioClient::GetCurrentPadding failed.", hr);
		return;
	}

	uint32_t bytesPerFrame = (_isStereo ? 2 : 1) * sizeof(int16_t);
	ProcessLatency(0, paddingFrames * bytesPerFrame);

	if(_averageLatency > 0 && !fastForward && std::abs(_averageLatency - _latency) > 50) {
		StopPlayback(true);
	} else if(!_playing && paddingFrames > _sampleRate * _latency / 1000) {
		_playing = SUCCEEDED(_audioClient->Start());
	}
}

void WasapiSoundManager::WriteBuffer(const AudioBuffer& buffer, const string& deviceName)
{
	bool deviceChanged = SelectDevice(deviceName);
	if(deviceChanged || _sampleRate != buffer.SampleRate || _isStereo != buffer.Stereo || _latency != buffer.Latency) {
		Release();
		if(!Initialize(buffer.SampleRate, buffer.Stereo, buffer.Latency)) {
			Release();
		}
	}
	if(!_audioClient) {
		return;
	}

	UINT32 paddingFrames = 0;
	HRESULT hr = _audioClient->GetCurrentPadding(&paddingFrames);
	if(FAILED(hr)) {
		LogError("IAudioClient::GetCurrentPadding failed.", hr);
		return;
	}

	if(paddingFrames == 0) {
		// An empty buffer during playback indicates an underrun.
		_bufferUnderrunEventCount++;
	}

	if(_waitForHalfBuffer && buffer.FastForward && paddingFrames > 0 && (_bufferFrameCount / paddingFrames) < 2) {
		return;
	}
	_waitForHalfBuffer = false;

	uint32_t sampleCount = (uint32_t)(buffer.Samples.size() / (_isStereo ? 2 : 1));
	UINT32 availableFrames = _bufferFrameCount - paddingFrames;
	UINT32 framesToWrite = std::min(sampleCount, availableFrames);

	if(sampleCount >= availableFrames && buffer.FastForward) {
		// During fast-forward, resume writes once the buffer is half empty.
		_waitForHalfBuffer = true;
	}

	if(framesToWrite > 0) {
		uint8_t* data = nullptr;
		hr = _renderClient->GetBuffer(framesToWrite, &data);
		if(SUCCEEDED(hr)) {
			uint32_t bytesPerFrame = (_isStereo ? 2 : 1) * sizeof(int16_t);
			memcpy(data, buffer.Samples.data(), framesToWrite * bytesPerFrame);
			_renderClient->ReleaseBuffer(framesToWrite, 0);
		} else {
			LogError("IAudioRenderClient::GetBuffer failed.", hr);
		}
	}
}
