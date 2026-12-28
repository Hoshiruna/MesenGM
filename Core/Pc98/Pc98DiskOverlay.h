#pragma once
#include "pch.h"
#include <array>
#include <map>

// One sparse view of a mounted image. File offsets include image headers and
// track tables, so a floppy format is reversible just like a sector write.
class Pc98DiskOverlay final
{
private:
	static constexpr int64_t BlockSize = 4096;
	using Block = std::array<uint8_t, BlockSize>;
	std::map<int64_t, Block> _blocks;
	string _path;
	string _savePath;
	int64_t _originalSize = 0;
	int64_t _modified = 0;
	bool _fixedSize = false;
	int64_t _baseEnd = 0;
	int64_t _size = 0;
	bool _dirty = false;

	bool ReadBase(FILE* file, int64_t offset, uint8_t* data, size_t count) const;
	bool Encode(ostream& out) const;
	bool Decode(istream& in);

public:
	bool Open(const string& path, const string& profileId, bool loadPersistent = true, bool fixedSize = false);
	bool MatchesSource(uintmax_t size, int64_t modified) const { return static_cast<uintmax_t>(_originalSize) == size && _modified == modified; }
	bool Flush();
	bool HasChanges() const { return !_blocks.empty() || _size != _originalSize || _baseEnd != _originalSize; }
	int64_t Size() const { return _size; }
	bool Resize(int64_t length);
	uint32_t Read(FILE* file, int64_t offset, uint8_t* data, uint32_t count) const;
	uint32_t Write(FILE* file, int64_t offset, const uint8_t* data, uint32_t count);
	bool Save(string& data, size_t limit) const;
	bool Load(const string& data);

	static void Bind(Pc98DiskOverlay* images);
	static Pc98DiskOverlay* Find(const char* path);
	static FILE* Attach(FILE* file, Pc98DiskOverlay* image);
};
