#include "pch.h"
#include "Pc98/Pc98DiskOverlay.h"
#include "Pc98/System/Pc98Host.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/sha1.h"
#include <filesystem>

namespace
{
	// NP2's file API shares the lifetime of the single bound board.
	Pc98DiskOverlay* mounted = nullptr;
	unordered_map<FILE*, Pc98DiskOverlay*> handles;
	constexpr uint32_t Version = 0x314F4350; // PCO1
	constexpr int64_t MaxImageSize = 1LL << 48;
	constexpr size_t HeaderSize = sizeof(Version) + 2 * sizeof(int64_t) + sizeof(uint64_t);

	template<typename T>
	void WriteValue(ostream& out, T value)
	{
		out.write(reinterpret_cast<const char*>(&value), sizeof(value));
	}

	template<typename T>
	bool ReadValue(istream& in, T& value)
	{
		return !!in.read(reinterpret_cast<char*>(&value), sizeof(value));
	}
}

void Pc98DiskOverlay::Bind(Pc98DiskOverlay* images)
{
	handles.clear();
	mounted = images;
}

Pc98DiskOverlay* Pc98DiskOverlay::Find(const char* path)
{
	if(mounted && path && *path) {
		for(int i = 0; i < 3; i++) {
			if(mounted[i]._path == path) {
				return &mounted[i];
			}
		}
	}
	return nullptr;
}

FILE* Pc98DiskOverlay::Attach(FILE* file, Pc98DiskOverlay* image)
{
	if(file && image) {
		try {
			handles.emplace(file, image);
		} catch(const std::bad_alloc&) {
			fclose(file);
			return nullptr;
		}
	}
	return file;
}

void* Pc98FindOverlay(FILE* file)
{
	auto it = handles.find(file);
	return it == handles.end() ? nullptr : it->second;
}

void Pc98CloseOverlay(FILE* file)
{
	handles.erase(file);
}

int64_t Pc98OverlaySize(void* image)
{
	return static_cast<Pc98DiskOverlay*>(image)->Size();
}

int Pc98ResizeOverlay(void* image, int64_t length)
{
	return static_cast<Pc98DiskOverlay*>(image)->Resize(length);
}

uint32_t Pc98ReadOverlay(void* image, FILE* file, int64_t offset, void* data, uint32_t count)
{
	return static_cast<Pc98DiskOverlay*>(image)->Read(file, offset, static_cast<uint8_t*>(data), count);
}

uint32_t Pc98WriteOverlay(void* image, FILE* file, int64_t offset, const void* data, uint32_t count)
{
	return static_cast<Pc98DiskOverlay*>(image)->Write(file, offset, static_cast<const uint8_t*>(data), count);
}

bool Pc98DiskOverlay::Open(const string& path, const string& profileId, bool loadPersistent, bool fixedSize)
{
	if(path.empty()) {
		return true;
	}
	std::error_code error;
	auto source = std::filesystem::u8path(path);
	auto size = std::filesystem::file_size(source, error);
	if(error || !size || size > MaxImageSize) {
		return false;
	}
	auto modified = std::filesystem::last_write_time(source, error);
	if(error) {
		return false;
	}
	// Different directories can contain identically named game disks.
	SHA1 key;
	if(!profileId.empty()) {
		key.update("profile/" + profileId + "\n");
	}
	key.update(path + "\n" + std::to_string(size) + "\n" + std::to_string(modified.time_since_epoch().count()));
	_path = path;
	_fixedSize = fixedSize;
	_modified = modified.time_since_epoch().count();
	_originalSize = _baseEnd = _size = static_cast<int64_t>(size);
	_savePath = FolderUtilities::CombinePath(FolderUtilities::GetSaveFolder(), "PC98-" + key.final() + ".cow");
	if(!loadPersistent) {
		return true;
	}
	if(!std::filesystem::exists(std::filesystem::u8path(_savePath), error)) {
		return !error;
	}
	ifstream in(_savePath, ios::binary);
	return in && Decode(in);
}

bool Pc98DiskOverlay::ReadBase(FILE* file, int64_t offset, uint8_t* data, size_t count) const
{
	size_t available = offset < _baseEnd ? std::min<int64_t>(_baseEnd - offset, count) : 0;
	if(available && (Pc98FileSeek(file, offset, SEEK_SET) != offset || fread(data, 1, available, file) != available)) {
		return false;
	}
	memset(data + available, 0, count - available);
	return true;
}

uint32_t Pc98DiskOverlay::Read(FILE* file, int64_t offset, uint8_t* data, uint32_t count) const
{
	if(offset < 0 || offset >= _size) {
		return 0;
	}
	uint32_t total = 0;
	count = static_cast<uint32_t>(std::min<int64_t>(count, _size - offset));
	while(total < count) {
		int64_t index = offset / BlockSize;
		int64_t start = offset % BlockSize;
		uint32_t bytes = static_cast<uint32_t>(std::min<int64_t>(BlockSize - start, count - total));
		auto block = _blocks.find(index);
		if(block != _blocks.end()) {
			memcpy(data + total, block->second.data() + start, bytes);
		} else if(!ReadBase(file, offset, data + total, bytes)) {
			break;
		}
		total += bytes;
		offset += bytes;
	}
	return Pc98FileSeek(file, offset, SEEK_SET) == offset ? total : 0;
}

uint32_t Pc98DiskOverlay::Write(FILE* file, int64_t offset, const uint8_t* data, uint32_t count)
{
	if(offset < 0 || offset > MaxImageSize - count || (_fixedSize && offset + count > _originalSize)) {
		return 0;
	}
	uint32_t total = 0;
	while(total < count) {
		int64_t index = offset / BlockSize;
		int64_t start = offset % BlockSize;
		uint32_t bytes = static_cast<uint32_t>(std::min<int64_t>(BlockSize - start, count - total));
		auto block = _blocks.find(index);
		if(block == _blocks.end()) {
			Block original = {};
			if(bytes != BlockSize && !ReadBase(file, index * BlockSize, original.data(), BlockSize)) {
				break;
			}
			try {
				block = _blocks.emplace(index, original).first;
			} catch(const std::bad_alloc&) {
				break;
			}
		}
		memcpy(block->second.data() + start, data + total, bytes);
		total += bytes;
		offset += bytes;
		_size = std::max(offset, _size);
		_dirty = true;
	}
	return Pc98FileSeek(file, offset, SEEK_SET) == offset ? total : 0;
}

bool Pc98DiskOverlay::Resize(int64_t length)
{
	if(length < 0 || length > MaxImageSize || (_fixedSize && length != _originalSize)) {
		return false;
	}
	if(length < _size) {
		// Truncated bytes must stay zero if the guest later extends the file.
		_baseEnd = std::min(_baseEnd, length);
		_blocks.erase(_blocks.lower_bound((length + BlockSize - 1) / BlockSize), _blocks.end());
		auto tail = _blocks.find(length / BlockSize);
		if(tail != _blocks.end()) {
			std::fill(tail->second.begin() + length % BlockSize, tail->second.end(), 0);
		}
	}
	_size = length;
	_dirty = true;
	return true;
}

bool Pc98DiskOverlay::Encode(ostream& out) const
{
	WriteValue(out, Version);
	WriteValue(out, _size);
	WriteValue(out, _baseEnd);
	WriteValue(out, static_cast<uint64_t>(_blocks.size()));
	for(const auto& block : _blocks) {
		WriteValue(out, block.first);
		out.write(reinterpret_cast<const char*>(block.second.data()), BlockSize);
	}
	return !!out;
}

bool Pc98DiskOverlay::Decode(istream& in)
{
	uint32_t version;
	int64_t size, baseEnd;
	uint64_t count;
	if(!ReadValue(in, version) || version != Version || !ReadValue(in, size) || size < 0 || size > MaxImageSize ||
		!ReadValue(in, baseEnd) || baseEnd < 0 || baseEnd > std::min(size, _originalSize) ||
		(_fixedSize && (size != _originalSize || baseEnd != _originalSize)) ||
		!ReadValue(in, count) || count > static_cast<uint64_t>((size + BlockSize - 1) / BlockSize)) {
		return false;
	}
	decltype(_blocks) blocks;
	for(uint64_t i = 0; i < count; i++) {
		int64_t index;
		if(!ReadValue(in, index) || index < 0 || index >= (size + BlockSize - 1) / BlockSize || (!blocks.empty() && index <= blocks.rbegin()->first)) {
			return false;
		}
		if(!in.read(reinterpret_cast<char*>(blocks[index].data()), BlockSize)) {
			return false;
		}
	}
	if(in.peek() != std::char_traits<char>::eof() || in.bad()) {
		return false;
	}
	_blocks.swap(blocks);
	_size = size;
	_baseEnd = baseEnd;
	return true;
}

bool Pc98DiskOverlay::Flush()
{
	if(!_dirty) {
		return true;
	}
	string temp = _savePath + ".tmp";
	ofstream out(temp, ios::binary | ios::trunc);
	if(!out || !Encode(out)) {
		return false;
	}
	out.close();
	if(!out) {
		return false;
	}
	std::error_code error;
	std::filesystem::rename(std::filesystem::u8path(temp), std::filesystem::u8path(_savePath), error);
	_dirty = !!error;
	return !_dirty;
}

bool Pc98DiskOverlay::Save(string& data, size_t limit) const
{
	if(_path.empty() || !HasChanges()) {
		data.clear();
		return true;
	}
	if(HeaderSize + _blocks.size() * (BlockSize + sizeof(int64_t)) > limit) {
		return false;
	}
	std::ostringstream out(ios::binary);
	if(!Encode(out)) {
		return false;
	}
	data = out.str();
	return true;
}

bool Pc98DiskOverlay::Load(const string& data)
{
	if(data.empty()) {
		// An older, pristine snapshot must supersede a persisted delta, but
		// restoring a never-written disk should not create a new save file.
		std::error_code error;
		_dirty = !_path.empty() && std::filesystem::exists(std::filesystem::u8path(_savePath), error);
		_blocks.clear();
		_size = _baseEnd = _originalSize;
		return !error;
	}
	std::istringstream in(data, ios::binary);
	if(_path.empty() || !Decode(in)) {
		return false;
	}
	_dirty = true;
	return true;
}
