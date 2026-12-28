#include "pch.h"
#include "Shared/RewindData.h"
#include "Shared/Emulator.h"
#include "Shared/SaveStateManager.h"
#include "Utilities/CompressionHelper.h"

void RewindData::GetStateData(stringstream& stateData, deque<RewindData>& prevStates, int32_t position)
{
	vector<uint8_t> data;
	if(!CompressionHelper::Decompress(_saveStateData, data, _stateSize)) {
		return;
	}

	if(!IsFullState) {
		position = (position >= 0 ? position : (int32_t)prevStates.size()) - 1;
		if(!ProcessXorState(data, prevStates, position)) {
			return;
		}
	}

	stateData.write((char*)data.data(), data.size());
}

bool RewindData::ProcessXorState(vector<uint8_t>& data, deque<RewindData>& prevStates, int32_t position)
{
	//Find last full state and XOR with it
	while(position >= 0 && static_cast<size_t>(position) < prevStates.size()) {
		RewindData& prevState = prevStates[position];
		if(prevState.IsFullState) {
			//XOR with previous state to restore state data to its initial state
			if(!prevState._uncompressedData.empty()) {
				for(size_t i = 0, len = std::min(prevState._uncompressedData.size(), data.size()); i < len; i++) {
					data[i] ^= prevState._uncompressedData[i];
				}
			} else {
				vector<uint8_t> prevStateData;
				if(!CompressionHelper::Decompress(prevState._saveStateData, prevStateData, prevState._stateSize)) {
					return false;
				}
				for(size_t i = 0, len = std::min(prevStateData.size(), data.size()); i < len; i++) {
					data[i] ^= prevStateData[i];
				}
			}
			return true;
		}
		position--;
	}
	return false;
}

void RewindData::ResetToStart()
{
	FrameCount = 0;
	for(int i = 0; i < BaseControlDevice::PortCount; i++) {
		InputLogs[i].clear();
	}
	EndOfSegment = false;
}

bool RewindData::LoadState(Emulator* emu, deque<RewindData>& prevStates, int32_t position, bool sendNotification)
{
	stringstream stream;
	GetStateData(stream, prevStates, position);
	if(!stream || stream.tellp() <= std::streampos(0)) {
		return false;
	}
	return emu->Deserialize(stream, SaveStateManager::FileFormatVersion, true, std::nullopt, sendNotification) == DeserializeResult::Success;
}

void RewindData::CompressState(vector<uint8_t>& data, deque<RewindData>& prevStates)
{
	_stateSize = static_cast<uint32_t>(data.size());
	int32_t position = static_cast<int32_t>(prevStates.size());

	if(position > 0 && (position % 30) != 0) {
		position--;
		if(!ProcessXorState(data, prevStates, position)) {
			return;
		}
	} else {
		IsFullState = true;
		while(position > 0) {
			position--;
			RewindData& prevState = prevStates[position];
			if(prevState.IsFullState) {
				//Get rid of previous full state's uncompressed data once the next full state is added
				vector<uint8_t>().swap(prevState._uncompressedData);
				break;
			}
		}

		//Keep uncompressed data for the next 30 states - this avoids having to decompress the state 30 times
		_uncompressedData = data;
	}

	CompressionHelper::Compress(data, 1, _saveStateData);
}
