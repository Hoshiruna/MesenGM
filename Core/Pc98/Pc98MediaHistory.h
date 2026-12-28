#pragma once
#include "pch.h"

// Only images explicitly selected for this boot disk may be reopened by a state.
class Pc98MediaHistory final
{
private:
	string _file;
	unordered_set<string> _entries;

	static string Key(int drive, const string& path, bool writeProtect, const string& cdData);

public:
	void Open(const string& bootPath, bool hardDisk, bool writeProtect, const string& profileId);
	bool Remember(int drive, const string& path, bool writeProtect, const string& cdData);
	bool Contains(int drive, const string& path, bool writeProtect, const string& cdData) const;
};
