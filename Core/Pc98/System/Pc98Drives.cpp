// Media binding and change interrupts derived from NP2kai fdd/diskdrv.c and fdd/fdd_mtr.c. See ../Licenses.
#include "compiler.h"
#include <dosio.h>
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <diskimage/fddfile.h>
#include <fdd/diskdrv.h>
#include <fdd/fdd_mtr.h>
#include <fdd/sxsi.h>

namespace
{
	constexpr UINT InsertDelay = 20;

	OEMCHAR* ImageName(REG8 drive)
	{
		const UINT unit = drive & 15;
		auto& config = pc98->system->config;
		if(drive & 0x20) {
			return unit < NELEMENTS(config.scsihdd) ? config.scsihdd[unit] : nullptr;
		}
		return unit < SASIHDD_MAX ? config.sasihdd[unit] : nullptr;
	}

	void OpenHardDisk(REG8 drive, const OEMCHAR* path)
	{
		sxsi_setdevtype(drive, SXSIDEV_HDD);
		if(sxsi_devopen(drive, path) != SUCCESS) {
			sxsi_setdevtype(drive, SXSIDEV_NC);
		}
	}

	void NotifyFloppy(REG8 drive, bool present)
	{
		auto& fdc = pc98->io->fdc;
		fdc.stat[drive] = FDCRLT_AI | (present ? 0 : FDCRLT_NR) | drive;
		fdc.us = drive;
		fdc_interrupt();
	}
}

void diskdrv_setsxsi(REG8 drive, const OEMCHAR* path)
{
	auto target = ImageName(drive);
	if(!target || (!(drive & 0x20) && sxsi_getdevtype(drive & 15) == SXSIDEV_CDROM)) {
		sxsi_devopen(drive, path);
	} else {
		file_cpyname(target, path ? path : "", MAX_PATH);
	}
}

const OEMCHAR* diskdrv_getsxsi(REG8 drive)
{
	auto path = ImageName(drive);
	return path ? path : sxsi_getfilename(drive);
}

void diskdrv_hddbind()
{
	auto& config = pc98->system->config;
	for(UINT i = 0; i < SASIHDD_MAX; i++) {
		sxsi_devclose(i);
	}
	for(UINT i = 0; i < SCSIHDD_MAX; i++) {
		sxsi_devclose(0x20 + i);
	}
	for(UINT i = 0; i < SASIHDD_MAX; i++) {
		if(config.idetype[i] == SXSIDEV_HDD) {
			OpenHardDisk(i, config.sasihdd[i]);
		} else {
			sxsi_setdevtype(i, config.idetype[i]);
			if(config.idetype[i] != SXSIDEV_CDROM) {
				continue;
			}
			auto cd = sxsi_getptr(i);
			if(cd && sxsicd_open(cd, config.idecd[i]) == SUCCESS) {
				file_cpyname(cd->fname, config.idecd[i], NELEMENTS(cd->fname));
				cd->flag = SXSIFLAG_READY | SXSIFLAG_FILEOPENED;
			}
		}
	}
	for(UINT i = 0; i < NELEMENTS(config.scsihdd); i++) {
		OpenHardDisk(0x20 + i, config.scsihdd[i]);
	}
}

void diskdrv_readyfddex(REG8 drive, const OEMCHAR* path, UINT type, int readOnly)
{
	auto& fdc = pc98->io->fdc;
	if(drive >= 4 || !(fdc.equip & (1u << drive)) || !path || !*path) {
		return;
	}
	if(fdd_set(drive, path, type, readOnly || (file_attr(path) & FILEATTR_READONLY)) != SUCCESS) {
		return;
	}
	if(!(fdc.chgreg & 4) || (fdc.ctrlreg & 8)) {
		NotifyFloppy(drive, true);
	}
}

void diskdrv_setfddex(REG8 drive, const OEMCHAR* path, UINT type, int readOnly)
{
	if(drive >= 4 || !(pc98->io->fdc.equip & (1u << drive))) {
		return;
	}
	auto& floppy = *pc98->floppy;
	auto& config = pc98->system->config;
	const bool present = fdd_diskready(drive) != 0;
	if(fdd_eject(drive) != SUCCESS) {
		return;
	}
	floppy.delay[drive] = 0;
	floppy.path[drive][0] = config.fddfile[drive][0] = 0;
	if(present) {
		NotifyFloppy(drive, false);
	}
	if(path && *path) {
		floppy.delay[drive] = InsertDelay;
		floppy.type[drive] = type;
		floppy.readOnly[drive] = readOnly || (file_attr(path) & FILEATTR_READONLY);
		file_cpyname(floppy.path[drive], path, NELEMENTS(floppy.path[drive]));
		file_cpyname(config.fddfile[drive], path, NELEMENTS(config.fddfile[drive]));
	}
}

void diskdrv_callback()
{
	auto& floppy = *pc98->floppy;
	for(REG8 i = 0; i < 4; i++) {
		if(floppy.delay[i] && !--floppy.delay[i]) {
			diskdrv_readyfddex(i, floppy.path[i], floppy.type[i], floppy.readOnly[i]);
			floppy.path[i][0] = 0;
		}
	}
}

// A BIOS seek remains busy until the drive event expires in emulated time.
void fdbiosout(NEVENTITEM)
{
	pc98->motor->busy = 0;
}

void fddmtr_initialize()
{
	auto& motor = *pc98->motor;
	motor.busy = 0;
	memset(motor.head, 42, sizeof(motor.head));
}

void fddmtr_seek(REG8 drive, REG8 cylinder, UINT size)
{
	auto& motor = *pc98->motor;
	auto& head = motor.head[drive & 3];
	const int distance = int(cylinder) - head;
	head = cylinder;
	if(!pc98->system->config.MOTOR) {
		if(size) {
			motor.busy = 1;
			nevent_set(NEVENT_FDBIOSBUSY, size * pc98->system->timing.multiple, fdbiosout, NEVENT_ABSOLUTE);
		}
		return;
	}

	constexpr UINT rotationMs = 166;
	UINT delay = size * rotationMs / (8 * 1024);
	if(distance >= 32 || distance <= -32) {
		delay += rotationMs;
	}
	if(delay) {
		motor.busy = 1;
		nevent_setbyms(NEVENT_FDBIOSBUSY, delay, fdbiosout, NEVENT_ABSOLUTE);
	}
}
