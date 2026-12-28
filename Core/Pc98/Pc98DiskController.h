#pragma once
#include "pch.h"
#include "Shared/SettingTypes.h"
#include "Pc98/Pc98DiskOverlay.h"
#include "Pc98/Pc98MediaHistory.h"
#include <array>
#include <mutex>

class Serializer;

struct Pc98Startup
{
	string ProfileId;
	Pc98Config Settings;
	string HardDisk;
	string Cd;
	std::array<string, 2> Floppies;
	std::array<bool, 2> WriteProtect { true, true };
};

class Pc98DiskController final
{
private:
	struct Drive
	{
		string Path;
		bool WriteProtect = true;
		bool Valid = true;
	};
	mutable std::mutex _driveLock;
	std::array<Drive, 3> _drives;
	Pc98MediaHistory _history;
	string _cdDataPath;
	string _bootPath;
	string _profileId;
	bool _hardDisk = false;
	bool _useOverlay = true;
	bool _hardDiskReadOnly = false;
	bool _hardDiskReady = true;
	// Two floppy slots followed by the boot hard disk. CD images are read-only.
	std::array<Pc98DiskOverlay, 3> _images;

	static bool Mount(int index, const Drive& drive);
	static bool IsValidImage(int index, const string& path);

public:
	bool Configure(const Pc98Startup& media, bool useOverlay);
	void CopyDrives(const Pc98DiskController& other, bool copyHistory = true);
	bool OpenImages(bool loadPersistent = true);
	void Bind() { Pc98DiskOverlay::Bind(_images.data()); }
	void Unbind() { Pc98DiskOverlay::Bind(nullptr); }
	bool Flush();
	const string& GetBootPath() const { return _bootPath; }
	bool IsHardDisk() const { return _hardDisk; }
	bool HasProfile() const { return !_profileId.empty(); }
	int GetDriveInfo(int drive, string& path) const;
	uint32_t GetMountedDrives() const;
	bool RestoreDrives();
	bool RefreshAfterReset();
	bool ChangeDisk(int index, const string& path, bool writeProtect);
	bool CanSnapshot() const;
	bool CanLoadLegacy() const;
	bool FlushRemoved(const Pc98DiskController& next);
	string MediaIdentity(const string& config, bool legacy = false) const;
	bool StreamMedia(Serializer& s, Pc98DiskController& pending, string& error);
	bool ExchangeMedia(Pc98DiskController& other);
};
