#include "pch.h"
#include "Pc98/Pc98DiskController.h"
#include "Pc98/System/Pc98Hardware.h"
#include "Utilities/VirtualFile.h"
#include "Shared/MessageManager.h"
#include "Utilities/Serializer.h"
#include <filesystem>

bool Pc98DiskController::Configure(const Pc98Startup& media, bool useOverlay, const string& storageId)
{
	if(!IsValidImage(3, media.HardDisk) || !IsValidImage(2, media.Cd)) {
		return false;
	}
	if(!media.Floppies[0].empty() && media.Floppies[0] == media.Floppies[1] && (!media.WriteProtect[0] || !media.WriteProtect[1])) {
		return false;
	}
	for(int i = 0; i < 2; i++) {
		if(!IsValidImage(i, media.Floppies[i])) {
			return false;
		}
		_drives[i] = { media.Floppies[i], media.WriteProtect[i] };
	}
	_drives[2] = { media.Cd, true };
	_useOverlay = useOverlay;
	_storageId = storageId;
	_hardDisk = !media.HardDisk.empty();
	_bootPath = _hardDisk ? media.HardDisk : media.Floppies[0];
	_history.Open(_bootPath, _hardDisk, media.WriteProtect[0], _storageId);
	return true;
}

void Pc98DiskController::CopyDrives(const Pc98DiskController& other, bool copyHistory)
{
	_bootPath = other._bootPath;
	_storageId = other._storageId;
	_hardDisk = other._hardDisk;
	_hardDiskReadOnly = other._hardDiskReadOnly;
	_hardDiskReady = other._hardDiskReady;
	_useOverlay = other._useOverlay;
	_drives = other._drives;
	if(copyHistory) {
		_history = other._history;
	}
	_cdDataPath = other._cdDataPath;
}

bool Pc98DiskController::OpenImages(bool loadPersistent)
{
	if(!_useOverlay) {
		return true;
	}
	return _images[0].Open(_drives[0].Path, _storageId, loadPersistent) && _images[1].Open(_drives[1].Path, _storageId, loadPersistent) &&
		(!_hardDisk || _images[2].Open(_bootPath, _storageId, loadPersistent, true));
}

bool Pc98DiskController::Flush()
{
	bool saved = Pc98FlushDisks() != 0;
	for(auto& image : _images) {
		saved &= image.Flush();
	}
	return saved;
}

bool Pc98DiskController::Mount(int index, const Drive& drive)
{
	const auto path = drive.Path.c_str();
	return index == 2 ? Pc98InsertCd(path) != 0 : Pc98InsertFloppy(index, path, drive.WriteProtect) != 0;
}

uint32_t Pc98DiskController::GetMountedDrives() const
{
	std::lock_guard<std::mutex> lock(_driveLock);
	uint32_t mask = _hardDisk && _hardDiskReady ? 8 : 0;
	for(size_t i = 0; i < _drives.size(); i++) {
		if(_drives[i].Valid && !_drives[i].Path.empty()) {
			mask |= 1U << i;
		}
	}
	return mask;
}

int Pc98DiskController::GetDriveInfo(int drive, string& path) const
{
	std::lock_guard<std::mutex> lock(_driveLock);
	bool readOnly;
	if(drive == 3 && !_hardDisk) {
		return 0;
	}
	if(drive == 3 && _hardDiskReady) {
		path = _bootPath;
		readOnly = _hardDiskReadOnly;
	} else if(drive >= 0 && drive < 3 && _drives[drive].Valid) {
		path = _drives[drive].Path;
		readOnly = _drives[drive].WriteProtect;
	} else {
		return -1;
	}
	if(path.empty() || readOnly) {
		return path.empty() ? 0 : 1;
	}
	return _useOverlay ? 2 : 3;
}

bool Pc98DiskController::RestoreDrives()
{
	std::lock_guard<std::mutex> lock(_driveLock);
	_hardDiskReady = !_hardDisk || Pc98HardDiskReady();
	_hardDiskReadOnly = _hardDisk && Pc98HardDiskProtected();
	for(int i = 0; i < 3; i++) {
		auto& drive = _drives[i];
		if(!drive.Path.empty() && !Mount(i, drive)) {
			return false;
		}
		if(i < 2 && !drive.Path.empty()) {
			drive.WriteProtect = Pc98FloppyProtected(i) != 0;
		}
		drive.Valid = true;
	}
	_cdDataPath = Pc98CdDataPath();
	for(int i = 0; i < 3; i++) {
		if(!_history.Remember(i, _drives[i].Path, _drives[i].WriteProtect, _cdDataPath)) {
			MessageManager::DisplayMessage("Error", "PC-98 disk history could not be saved. Reinsert this disk after restarting.");
		}
	}
	return true;
}

bool Pc98DiskController::RefreshAfterReset()
{
	// NP2 reopens IDE and SCSI devices during a soft reset.
	std::lock_guard<std::mutex> lock(_driveLock);
	_hardDiskReady = !_hardDisk || Pc98HardDiskReady();
	_hardDiskReadOnly = _hardDisk && Pc98HardDiskProtected();
	_drives[2].Valid = _cdDataPath == Pc98CdDataPath();
	return _hardDiskReady && _drives[2].Valid;
}

bool Pc98DiskController::IsValidImage(int index, const string& path)
{
	if(path.empty()) {
		return true;
	}
	static const vector<string> hardDisks = { ".hdi", ".nhd", ".thd", ".hdd" };
	static const vector<string> cds = { ".iso", ".cue", ".ccd", ".mds", ".nrg" };
	static const vector<string> floppies = { ".d88", ".d98", ".fdi", ".hdm", ".2hd", ".xdf", ".nfd" };
	VirtualFile image(path);
	const auto& disks = index == 3 ? hardDisks : floppies;
	const auto& formats = index == 2 ? cds : disks;
	return !image.IsArchive() && std::find(formats.begin(), formats.end(), image.GetFileExtension()) != formats.end() &&
		image.IsValid() && image.GetSize() >= (index == 2 ? 1U : 512U);
}

bool Pc98DiskController::ChangeDisk(int index, const string& path, bool writeProtect)
{
	if(index < 0 || index >= 3 || !IsValidImage(index, path)) {
		return false;
	}

	Pc98DiskOverlay pending;
	if(index < 2) {
		if(!path.empty() && path == _drives[1 - index].Path && (!writeProtect || !_drives[1 - index].WriteProtect)) {
			return false;
		}
		if(!Pc98FlushFloppy() || !_images[index].Flush() || (_useOverlay && !pending.Open(path, _storageId))) {
			return false;
		}
		std::swap(_images[index], pending);
	}
	std::lock_guard<std::mutex> lock(_driveLock);
	auto& current = _drives[index];
	Drive next { path, index == 2 || writeProtect };
	if(!Mount(index, next)) {
		if(index < 2) {
			std::swap(_images[index], pending);
		}
		// A driver may already have ejected the old image before detecting a bad header.
		if(!Mount(index, current)) {
			current = { "", true, false };
		}
		return false;
	}
	if(index < 2 && !path.empty()) {
		next.WriteProtect = Pc98FloppyProtected(index) != 0;
	}
	current = std::move(next);
	_cdDataPath = Pc98CdDataPath();
	if(!_history.Remember(index, path, current.WriteProtect, _cdDataPath)) {
		MessageManager::DisplayMessage("Error", "PC-98 disk history could not be saved. Reinsert this disk after restarting.");
	}
	return true;
}

bool Pc98DiskController::CanSnapshot() const
{
	if(!_hardDiskReady || (_hardDisk && !_useOverlay && !_hardDiskReadOnly)) {
		return false;
	}
	for(const auto& drive : _drives) {
		if(!drive.Valid || (!_useOverlay && !drive.Path.empty() && !drive.WriteProtect)) {
			return false;
		}
	}
	return true;
}

bool Pc98DiskController::CanLoadLegacy() const
{
	return _storageId.empty() && !_hardDisk && _drives[2].Path.empty() &&
		(_drives[0].Path.empty() || _drives[0].WriteProtect) && (_drives[1].Path.empty() || _drives[1].WriteProtect) &&
		!_images[0].HasChanges() && !_images[1].HasChanges();
}

bool Pc98DiskController::FlushRemoved(const Pc98DiskController& next)
{
	for(int i = 0; i < 2; i++) {
		if(_drives[i].Path != next._drives[i].Path && !_images[i].Flush()) {
			return false;
		}
	}
	return true;
}

string Pc98DiskController::MediaIdentity(const string& config, bool legacy) const
{
	string id = config;
	if(!_storageId.empty()) {
		id += "/profile/" + _storageId;
	}
	auto append = [&](const string& path, const Pc98DiskOverlay* image = nullptr) {
		id += "\n" + path;
		if(path.empty()) {
			return true;
		}
		std::error_code error;
		auto file = std::filesystem::u8path(path);
		auto modified = std::filesystem::last_write_time(file, error);
		if(error) {
			return false;
		}
		id += "\n" + std::to_string(modified.time_since_epoch().count());
		if(!legacy) {
			auto size = std::filesystem::file_size(file, error);
			if(error || (_useOverlay && image && !image->MatchesSource(size, modified.time_since_epoch().count()))) {
				return false;
			}
			id += "/" + std::to_string(size);
		}
		return !error;
	};
	if(!legacy && _hardDisk && !append(_bootPath, &_images[2])) {
		return {};
	}
	for(size_t i = 0; i < _drives.size(); i++) {
		const auto& drive = _drives[i];
		if(!append(drive.Path, i < 2 ? &_images[i] : nullptr)) {
			return {};
		}
		if(!legacy && !drive.Path.empty()) {
			id += drive.WriteProtect ? "/ro" : "/rw";
		}
	}
	if(!legacy && !_cdDataPath.empty() && _cdDataPath != _drives[2].Path && !append(_cdDataPath)) {
		return {};
	}
	return id;
}

bool Pc98DiskController::StreamMedia(Serializer& s, Pc98DiskController& pending, string& error)
{
	if(!s.IsSaving()) {
		pending.CopyDrives(*this, false);
	}
	auto& media = s.IsSaving() ? *this : pending;
	if(!s.IsSaving() && (!s.ContainsKey("cdDataPath") || s.GetStoredSize("cdDataPath") > 65535)) {
		return false;
	}
	s.Stream(media._cdDataPath, "cdDataPath");
	for(int i = 0; i < 3; i++) {
		auto& drive = media._drives[i];
		uint8_t protect = drive.WriteProtect;
		s.PushNamePrefix("drive", i);
		bool complete = s.IsSaving() || (s.ContainsKey("path") && s.GetStoredSize("path") < 65536 && s.GetStoredSize("protected") == 1);
		if(!complete) {
			s.PopNamePrefix();
			return false;
		}
		s.Stream(drive.Path, "path");
		s.Stream(protect, "protected");
		s.PopNamePrefix();
		if(s.IsSaving()) {
			continue;
		}
		if(protect > 1 || (i == 2 && !protect)) {
			return false;
		}
		drive.WriteProtect = protect != 0;
		if(i == 2 && drive.Path.empty() != media._cdDataPath.empty()) {
			return false;
		}
		// A state must not introduce an arbitrary path or grant write access.
		bool current = drive.Path == _drives[i].Path && drive.WriteProtect == _drives[i].WriteProtect &&
			(i != 2 || media._cdDataPath == _cdDataPath);
		if(!drive.Path.empty() && !current && !_history.Contains(i, drive.Path, drive.WriteProtect, media._cdDataPath)) {
			string slot = i == 2 ? "CD" : "FDD " + std::to_string(i + 1);
			error = "Insert the original disk in PC-98 " + slot + " with the saved write protection setting.";
			return false;
		}
	}
	if(!media.CanSnapshot() ||
		(!media._drives[0].Path.empty() && media._drives[0].Path == media._drives[1].Path &&
			(!media._drives[0].WriteProtect || !media._drives[1].WriteProtect))) {
		return false;
	}
	if(!s.IsSaving() && !pending.OpenImages(false)) {
		error = "The original PC-98 disk image is unavailable.";
		return false;
	}
	size_t remaining = Pc98MaxDiskState;
	constexpr const char* fields[] = { "fdd1Delta", "fdd2Delta", "hddDelta" };
	for(int i = 0; i < 3; i++) {
		string data;
		if(s.IsSaving()) {
			if(!_images[i].Save(data, remaining)) {
				error = "PC-98 disk changes exceed the 128 MiB snapshot limit.";
				return false;
			}
		} else if(!s.ContainsKey(fields[i]) || s.GetStoredSize(fields[i]) > remaining) {
			return false;
		}
		s.Stream(data, fields[i]);
		remaining -= data.size();
		if(!s.IsSaving() && !pending._images[i].Load(data)) {
			return false;
		}
	}
	return !s.HasError();
}

bool Pc98DiskController::ExchangeMedia(Pc98DiskController& other)
{
	// Keep the objects at stable addresses for already open hard disk handles.
	std::lock_guard<std::mutex> lock(_driveLock);
	_images.swap(other._images);
	_drives.swap(other._drives);
	_cdDataPath.swap(other._cdDataPath);
	// Try every affected slot even if one fails, including during rollback.
	if(_drives[2].Path != other._drives[2].Path || _cdDataPath != other._cdDataPath) {
		_drives[2].Valid = Mount(2, _drives[2]) && _cdDataPath == Pc98CdDataPath();
	}
	for(int i = 0; i < 2; i++) {
		auto& drive = _drives[i];
		if(drive.Path == other._drives[i].Path && drive.WriteProtect == other._drives[i].WriteProtect &&
			!_images[i].HasChanges() && !other._images[i].HasChanges()) {
			continue;
		}
		// Re-read the image header in case a guest format changed the track map.
		drive.Valid = Mount(i, drive) && (drive.Path.empty() || drive.WriteProtect == (Pc98FloppyProtected(i) != 0));
	}
	return CanSnapshot();
}
