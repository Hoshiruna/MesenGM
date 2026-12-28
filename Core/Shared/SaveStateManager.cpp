#include "pch.h"
#include <filesystem>
#include "Pc98/Pc98Types.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/ZipWriter.h"
#include "Utilities/ZipReader.h"
#include "Utilities/PNGHelper.h"
#include "Shared/SaveStateManager.h"
#include "Shared/MessageManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/Movies/MovieManager.h"
#include "Shared/RewindManager.h"
#include "Shared/RenderedFrame.h"
#include "Shared/EventType.h"
#include "Debugger/Debugger.h"
#include "Netplay/GameClient.h"
#include "Shared/Video/VideoDecoder.h"
#include "Shared/Video/VideoRenderer.h"
#include "Shared/Video/BaseVideoFilter.h"
#include "Shared/RomInfo.h"

SaveStateManager::SaveStateManager(Emulator* emu)
{
	_emu = emu;
	_lastIndex = 1;
}

string SaveStateManager::GetStateFilepath(int stateIndex)
{
	string romFile = _emu->GetRomInfo().RomFile.GetFileName();

	string folder = FolderUtilities::GetSaveStateFolder();
	string ext = FolderUtilities::GetExtension(romFile);
	string filename = FolderUtilities::GetFilename(romFile, false) + "_" + std::to_string(stateIndex) + ext + ".mss";
	string path = FolderUtilities::CombinePath(FolderUtilities::CombinePath(folder, RomInfo::GetConsoleName(ext)), filename);
	if(!((VirtualFile)path).IsValid()) {
		string oldPath = FolderUtilities::CombinePath(folder, FolderUtilities::GetFilename(romFile, false) + "_" + std::to_string(stateIndex) + ".mss");
		if(((VirtualFile)oldPath).IsValid() && !FolderUtilities::RenamePath(oldPath, path)) {
			//Couldn't move the file, keep using the old path
			return oldPath;
		}
	}
	return path;
}

void SaveStateManager::SelectSaveSlot(int slotIndex)
{
	_lastIndex = slotIndex;
	MessageManager::DisplayMessage("SaveStates", "SaveStateSlotSelected", std::to_string(_lastIndex));
}

void SaveStateManager::MoveToNextSlot()
{
	_lastIndex = (_lastIndex % MaxIndex) + 1;
	MessageManager::DisplayMessage("SaveStates", "SaveStateSlotSelected", std::to_string(_lastIndex));
}

void SaveStateManager::MoveToPreviousSlot()
{
	_lastIndex = (_lastIndex == 1 ? SaveStateManager::MaxIndex : (_lastIndex - 1));
	MessageManager::DisplayMessage("SaveStates", "SaveStateSlotSelected", std::to_string(_lastIndex));
}

void SaveStateManager::SaveState()
{
	SaveState(_lastIndex);
}

bool SaveStateManager::LoadState()
{
	return LoadState(_lastIndex);
}

void SaveStateManager::GetSaveStateHeader(ostream& stream)
{
	uint32_t emuVersion = _emu->GetSettings()->GetVersion();
	uint32_t formatVersion = SaveStateManager::FileFormatVersion;
	stream.write("MSS", 3);
	WriteValue(stream, emuVersion);
	WriteValue(stream, formatVersion);

	WriteValue(stream, (uint32_t)_emu->GetConsoleType());

	SaveVideoData(stream);

	RomInfo romInfo = _emu->GetRomInfo();
	string romName = FolderUtilities::GetFilename(romInfo.RomFile.GetFileName(), true);
	WriteValue(stream, (uint32_t)romName.size());
	stream.write(romName.c_str(), romName.size());
}

void SaveStateManager::SaveState(ostream& stream)
{
	if(!_emu->SupportsSaveStates()) {
		stream.setstate(ios::failbit);
		return;
	}
	GetSaveStateHeader(stream);
	_emu->Serialize(stream, false);
}

bool SaveStateManager::SaveState(string filepath, bool showSuccessMessage)
{
	if(!_emu->SupportsSaveStates()) {
		return false;
	}
	// Finish capturing before opening the slot. A media change or a failed capture
	// must leave the previous save intact.
	stringstream snapshot;
	{
		auto lock = _emu->AcquireLock();
		if(!_emu->SupportsSaveStates()) {
			return false;
		}
		SaveState(snapshot);
		if(!snapshot) {
			return false;
		}
		const string temp = filepath + ".tmp";
		ofstream file(temp, ios::out | ios::binary);
		if(!file) {
			return false;
		}
		file << snapshot.rdbuf();
		file.close();
		std::error_code error;
		auto staged = std::filesystem::u8path(temp);
		if(file) {
			std::filesystem::rename(staged, std::filesystem::u8path(filepath), error);
		}
		if(!file || error) {
			std::filesystem::remove(staged, error);
			return false;
		}
		_emu->ProcessEvent(EventType::StateSaved);
	}

	if(showSuccessMessage) {
		MessageManager::DisplayMessage("SaveStates", "SaveStateSavedFile", filepath);
	}
	return true;
}

void SaveStateManager::SaveState(int stateIndex, bool displayMessage)
{
	string filepath = SaveStateManager::GetStateFilepath(stateIndex);
	FolderUtilities::CreateFolder(FolderUtilities::GetFolderName(filepath));
	if(SaveState(filepath, false)) {
		if(displayMessage) {
			MessageManager::DisplayMessage("SaveStates", "SaveStateSaved", std::to_string(stateIndex));
		}
	}
}

void SaveStateManager::SaveVideoData(ostream& stream)
{
	PpuFrameInfo frame = _emu->GetPpuFrame();
	WriteValue(stream, frame.FrameBufferSize);
	WriteValue(stream, frame.Width);
	WriteValue(stream, frame.Height);
	WriteValue(stream, (uint32_t)(_emu->GetVideoDecoder()->GetLastFrameScale() * 100));

	unsigned long compressedSize = compressBound(frame.FrameBufferSize);
	vector<uint8_t> compressedData(compressedSize, 0);
	if(compress2(compressedData.data(), &compressedSize, (const unsigned char*)frame.FrameBuffer, frame.FrameBufferSize, MZ_DEFAULT_LEVEL) != MZ_OK) {
		stream.setstate(ios::failbit);
		return;
	}

	WriteValue(stream, (uint32_t)compressedSize);
	stream.write((char*)compressedData.data(), (uint32_t)compressedSize);
}

bool SaveStateManager::GetVideoData(vector<uint8_t>& out, RenderedFrame& frame, istream& stream)
{
	uint32_t frameBufferSize = ReadValue(stream);
	frame.Width = ReadValue(stream);
	frame.Height = ReadValue(stream);
	frame.Scale = ReadValue(stream) / 100.0;

	uint32_t compressedSize = ReadValue(stream);
	if(!stream || !frame.Width || !frame.Height || !frameBufferSize || frameBufferSize > 2 * 1024 * 1024 ||
		!compressedSize || compressedSize > compressBound(frameBufferSize)) {
		return false;
	}
	// PC-98 stores packed RGB565. Other video filters can expand a smaller native buffer.
	if(_emu->GetConsoleType() == ConsoleType::Pc98 &&
		(frame.Width > Pc98Pitch || frame.Height > Pc98Rows || frameBufferSize != frame.Width * frame.Height * sizeof(uint16_t))) {
		return false;
	}

	vector<uint8_t> compressedData(compressedSize, 0);
	stream.read((char*)compressedData.data(), compressedSize);

	out = vector<uint8_t>(frameBufferSize, 0);
	unsigned long decompSize = frameBufferSize;
	if(stream && uncompress(out.data(), &decompSize, compressedData.data(), (unsigned long)compressedData.size()) == MZ_OK && decompSize == frameBufferSize) {
		return true;
	}
	return false;
}

bool SaveStateManager::LoadState(istream& stream)
{
	MovieManager* movieManager = _emu->GetMovieManager();
	if(!_emu->IsRunning() || !_emu->SupportsSaveStates()) {
		return false;
	} else if(_emu->GetGameClient()->Connected()) {
		MessageManager::DisplayMessage("Netplay", "NetplayNotAllowed");
		return false;
	} else if(movieManager->Playing() || movieManager->Recording() || _emu->GetRewindManager()->IsRewinding()) {
		return false;
	}

	char header[3];
	stream.read(header, 3);
	if(stream && memcmp(header, "MSS", 3) == 0) {
		uint32_t emuVersion = ReadValue(stream);
		if(emuVersion > _emu->GetSettings()->GetVersion()) {
			MessageManager::DisplayMessage("SaveStates", "SaveStateNewerVersion");
			return false;
		}

		uint32_t fileFormatVersion = ReadValue(stream);
		if(fileFormatVersion < SaveStateManager::MinimumSupportedVersion) {
			MessageManager::DisplayMessage("SaveStates", "SaveStateIncompatibleVersion");
			return false;
		}

		if(fileFormatVersion <= 3) {
			//Skip over old SHA1 field
			stream.seekg(40, ios::cur);
		}

		ConsoleType stateConsoleType = (ConsoleType)ReadValue(stream);

		RenderedFrame frame;
		vector<uint8_t> frameData;
		if(GetVideoData(frameData, frame, stream)) {
			uint32_t size = _emu->GetPpuFrame().FrameBufferSize;
			if(frameData.size() < size) {
				frameData.resize(size);
			}
			frame.FrameBuffer = frameData.data();
		} else {
			MessageManager::DisplayMessage("SaveStates", "SaveStateInvalidFile");
			return false;
		}

		uint32_t nameLength = ReadValue(stream);

		if(!stream || nameLength > 65536 || !stream.seekg(nameLength, ios::cur)) {
			MessageManager::DisplayMessage("SaveStates", "SaveStateInvalidFile");
			return false;
		}

		DeserializeResult result = _emu->Deserialize(stream, fileFormatVersion, false, stateConsoleType);

		if(result == DeserializeResult::Success) {
			if(_emu->IsPaused() && !_emu->GetVideoRenderer()->IsRecording()) {
				//Only send the saved frame if the emulation is paused and no avi recording is in progress
				//Otherwise the avi recorder will receive an extra frame that has no sound, which will
				//create a video vs audio desync in the avi file.
				_emu->GetVideoDecoder()->UpdateFrame(frame, true, false);
			}
			return true;
		} else if(result == DeserializeResult::SpecificError) {
			return false;
		}
	}

	MessageManager::DisplayMessage("SaveStates", "SaveStateInvalidFile");
	return false;
}

bool SaveStateManager::LoadState(string filepath, bool showSuccessMessage)
{
	ifstream file(filepath, ios::in | ios::binary);
	bool result = false;

	if(file.good()) {
		{
			auto lock = _emu->AcquireLock();
			result = LoadState(file);
			if(result) {
				_emu->ProcessEvent(EventType::StateLoaded);
			}
		}
		file.close();

		if(result) {
			if(showSuccessMessage) {
				MessageManager::DisplayMessage("SaveStates", "SaveStateLoadedFile", filepath);
			}
		}
	} else {
		MessageManager::DisplayMessage("SaveStates", "SaveStateEmpty");
	}

	return result;
}

bool SaveStateManager::LoadState(int stateIndex)
{
	string filepath = SaveStateManager::GetStateFilepath(stateIndex);
	if(LoadState(filepath, false)) {
		MessageManager::DisplayMessage("SaveStates", "SaveStateLoaded", std::to_string(stateIndex));
		return true;
	}
	return false;
}

void SaveStateManager::SaveRecentGame(string romName, string romPath, string patchPath)
{
	if(_emu->GetSettings()->CheckFlag(EmulationFlags::ConsoleMode) || _emu->GetSettings()->CheckFlag(EmulationFlags::TestMode)) {
		//Skip saving the recent game file when running in testrunner/CLI console mode
		return;
	}

	std::stringstream stateStream;
	SaveStateManager::SaveState(stateStream);
	if(!stateStream) {
		return;
	}

	string romFilename = FolderUtilities::GetFilename(_emu->GetRomInfo().RomFile.GetFileName(), true);
	string filename = FolderUtilities::GetFilename(romFilename, false) + FolderUtilities::GetExtension(romFilename) + ".rgd";
	ZipWriter writer;
	writer.Initialize(FolderUtilities::CombinePath(FolderUtilities::GetRecentGamesFolder(), filename));

	std::stringstream pngStream;
	_emu->GetVideoDecoder()->TakeScreenshot(pngStream);
	writer.AddFile(pngStream, "Screenshot.png");

	writer.AddFile(stateStream, "Savestate.mss");

	std::stringstream romInfoStream;
	romInfoStream << romName << std::endl;
	romInfoStream << romPath << std::endl;
	romInfoStream << patchPath << std::endl;
	if(_emu->GetConsoleType() == ConsoleType::Genesis) {
		romInfoStream << "console=genesis" << std::endl;
	}

	FrameInfo baseFrameSize = _emu->GetVideoDecoder()->GetBaseFrameInfo(true);
	double aspectRatio = _emu->GetSettings()->GetAspectRatio(_emu->GetRegion(), baseFrameSize);
	if(aspectRatio > 0) {
		romInfoStream << "aspectratio=" << aspectRatio << std::endl;
	}

	writer.AddFile(romInfoStream, "RomInfo.txt");
	writer.Save();
}

void SaveStateManager::LoadRecentGame(string filename, bool resetGame)
{
	VirtualFile file(filename);
	if(!file.IsValid()) {
		MessageManager::DisplayMessage("Error", "CouldNotLoadFile", file.GetFileName());
		return;
	}

	ZipReader reader;
	reader.LoadArchive(filename);

	stringstream romInfoStream, stateStream;
	reader.GetStream("RomInfo.txt", romInfoStream);
	reader.GetStream("Savestate.mss", stateStream);

	string romName, romPath, patchPath;
	std::getline(romInfoStream, romName);
	std::getline(romInfoStream, romPath);
	std::getline(romInfoStream, patchPath);

	optional<ConsoleType> forcedConsoleType;
	string option;
	while(std::getline(romInfoStream, option)) {
		if(option == "console=genesis") {
			forcedConsoleType = ConsoleType::Genesis;
			break;
		}
	}

	try {
		if(_emu->LoadRom(romPath, patchPath, true, false, forcedConsoleType)) {
			if(!resetGame) {
				auto lock = _emu->AcquireLock();
				SaveStateManager::LoadState(stateStream);
			}
		}
	} catch(std::exception&) {
		_emu->Stop(true);
	}
}

int32_t SaveStateManager::GetSaveStatePreview(string saveStatePath, uint8_t* pngData, uint32_t capacity)
{
	ifstream stream(saveStatePath, ios::binary);

	if(!stream) {
		return -1;
	}

	char header[3];
	stream.read(header, 3);
	if(stream && memcmp(header, "MSS", 3) == 0) {
		uint32_t emuVersion = ReadValue(stream);
		if(emuVersion > _emu->GetSettings()->GetVersion()) {
			return -1;
		}

		uint32_t fileFormatVersion = ReadValue(stream);
		if(fileFormatVersion < SaveStateManager::MinimumSupportedVersion) {
			return -1;
		}

		if(fileFormatVersion <= 3) {
			//Format 3 stores a 40-byte SHA-1 field before the console type.
			stream.seekg(40, ios::cur);
		}
		auto source = static_cast<ConsoleType>(ReadValue(stream));
		if(source != _emu->GetConsoleType()) {
			return -1;
		}

		vector<uint8_t> frameData;
		RenderedFrame frame;
		if(GetVideoData(frameData, frame, stream)) {
			FrameInfo baseFrameInfo;
			baseFrameInfo.Width = frame.Width;
			baseFrameInfo.Height = frame.Height;

			unique_ptr<BaseVideoFilter> filter(_emu->GetVideoFilter(true));
			filter->SetBaseFrameInfo(baseFrameInfo);
			FrameInfo frameInfo = filter->SendFrame((uint16_t*)frameData.data(), 0, 0, nullptr);

			std::stringstream pngStream;
			PNGHelper::WritePNG(pngStream, filter->GetOutputBuffer(), frameInfo.Width, frameInfo.Height);

			string data = pngStream.str();
			if(!pngData || data.size() > capacity) {
				return -1;
			}
			memcpy(pngData, data.data(), data.size());
			return static_cast<int32_t>(data.size());
		}
	}
	return -1;
}

void SaveStateManager::WriteValue(ostream& stream, uint32_t value)
{
	stream.put(value & 0xFF);
	stream.put((value >> 8) & 0xFF);
	stream.put((value >> 16) & 0xFF);
	stream.put((value >> 24) & 0xFF);
}

uint32_t SaveStateManager::ReadValue(istream& stream)
{
	char a = 0, b = 0, c = 0, d = 0;
	stream.get(a);
	stream.get(b);
	stream.get(c);
	stream.get(d);

	uint32_t result = (uint8_t)a | ((uint8_t)b << 8) | ((uint8_t)c << 16) | ((uint8_t)d << 24);
	return result;
}
