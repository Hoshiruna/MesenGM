#include "pch.h"
#include "Pc98/Pc98MediaHistory.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/sha1.h"

string Pc98MediaHistory::Key(int drive, const string& path, bool writeProtect, const string& cdData)
{
	SHA1 hash;
	hash.update(std::to_string(drive) + (writeProtect ? "R" : "W"));
	hash.update(std::to_string(path.size()) + "/" + path);
	if(drive == 2) {
		hash.update(cdData);
	}
	return hash.final();
}

void Pc98MediaHistory::Open(const string& bootPath, bool hardDisk, bool writeProtect, const string& profileId)
{
	SHA1 hash;
	if(!profileId.empty()) {
		hash.update("profile/" + profileId + "\n");
	}
	hash.update(bootPath);
	_file = FolderUtilities::CombinePath(FolderUtilities::GetSaveFolder(), "PC98-" + hash.final() + ".media");
	_entries.clear();
	if(!hardDisk) {
		_entries.insert(Key(0, bootPath, writeProtect, ""));
		_entries.insert(Key(0, bootPath, true, ""));
	}
	ifstream in(_file, ios::binary);
	char entry[41];
	while(in.read(entry, sizeof(entry)) && entry[40] == '\n') {
		_entries.emplace(entry, 40);
	}
}

bool Pc98MediaHistory::Remember(int drive, const string& path, bool writeProtect, const string& cdData)
{
	if(path.empty()) {
		return true;
	}
	auto key = Key(drive, path, writeProtect, cdData);
	if(!_entries.insert(key).second) {
		return true;
	}
	// A failed history write still allows remounting in this session.
	ofstream out(_file, ios::binary | ios::app);
	out << key << '\n';
	out.close();
	return !!out;
}

bool Pc98MediaHistory::Contains(int drive, const string& path, bool writeProtect, const string& cdData) const
{
	return _entries.count(Key(drive, path, writeProtect, cdData)) != 0;
}
