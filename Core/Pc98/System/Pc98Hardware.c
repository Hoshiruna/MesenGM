#include "compiler.h"
#include "Pc98Hardware.h"
#include <Pc98Communication.h>
#include <dosio.h>
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <io/bmsio.h>
#include <keystat.h>
#include <diskimage/fddfile.h>
#include <diskimage/fd/fdd_d88.h>
#include <fdd/diskdrv.h>
#include <fdd/sxsi.h>
#include <diskimage/cddfile.h>
#include <fontmng.h>
#include <scrnmng.h>

void Pc98Terminate(void)
{
	keystat_allrelease();
	pccore_term();
	bmsio_setnumbanks(0);
	scrnmng_initialize(NULL);
}

void Pc98ResetHardware(void)
{
	pc98->system->status.hardwarereset = FALSE;
	pccore_cfgupdate();
	if(nevent_iswork(NEVENT_CDWAIT)) {
		nevent_forceexecute(NEVENT_CDWAIT);
	}
	pc98->floppy->formating = FALSE;
	pc98->floppy->formatpos = 0;
	pc98->mouseX = pc98->mouseY = 0;
	pc98->buttons = 0xA0;
	pc98->joystick = 0xFF;
	memset(pc98->pixels, 0, sizeof(pc98->pixels));
	pccore_reset();
	scrndraw_redraw();
}

int Pc98FlushFloppy(void)
{
	return !pc98->floppy->d88trk.write || fdd_flush_d88() == SUCCESS;
}

int Pc98FlushDisks(void)
{
	sxsi_allflash();
	return Pc98FlushFloppy();
}

int Pc98InsertFloppy(int drive, const char* path, int writeProtect)
{
	if(drive < 0 || drive > 1 || !path || strlen(path) >= MAX_PATH) {
		return 0;
	}
	if(!Pc98FlushFloppy()) {
		return 0;
	}
	diskdrv_setfdd(drive, NULL, 0);
	if(!*path) {
		return !fdd_diskready(drive);
	}
	diskdrv_readyfdd(drive, path, writeProtect);
	return fdd_diskready(drive);
}

static SXSIDEV BootHardDisk(void)
{
	return sxsi_getptr(*pc98->system->config.scsihdd[0] ? SXSIDRV_SCSI : SXSIDRV_SASI);
}

int Pc98HardDiskReady(void)
{
	SXSIDEV drive = BootHardDisk();
	return drive && (drive->flag & SXSIFLAG_READY);
}

int Pc98HardDiskProtected(void)
{
	SXSIDEV drive = BootHardDisk();
	return drive && drive->readOnly;
}

int Pc98FloppyProtected(int drive)
{
	return fdd_diskprotect(drive);
}

const char* Pc98CdDataPath(void)
{
	SXSIDEV drive = sxsi_getptr(2);
	if(drive && drive->devtype == SXSIDEV_CDROM && (drive->flag & SXSIFLAG_READY) && drive->hdl) {
		return ((CDINFO)drive->hdl)->path;
	}
	return "";
}

int Pc98InsertCd(const char* path)
{
	if(!path || strlen(path) >= MAX_PATH) {
		return 0;
	}
	sxsi_devclose(2);
	pc98->system->config.idecd[2][0] = 0;
	if(!*path) {
		return 1;
	}
	if(sxsi_devopen(2, path) != SUCCESS) {
		return 0;
	}
	file_cpyname(pc98->system->config.idecd[2], path, MAX_PATH);
	return 1;
}

int Pc98Initialize(const Pc98Boot* boot, Pc98Devices* devices)
{
	if(strlen(boot->firmware) + 32 >= MAX_PATH || strlen(boot->disk) >= MAX_PATH ||
		strlen(boot->midi) >= MAX_PATH) {
		return 0;
	}

	Pc98BindBoard(devices);
	pccore_setdefault();
	file_cpyname(pc98->system->config.biospath, boot->firmware, MAX_PATH);
	file_setseparator(pc98->system->config.biospath, MAX_PATH);
	milstr_ncpy(pc98->system->config.model, boot->model, sizeof(pc98->system->config.model));
	pc98->system->config.usebios = 1;
	pc98->system->config.baseclock = boot->baseClock20 ? PCBASECLOCK20 : PCBASECLOCK25;
	pc98->system->config.multiple = boot->multiplier;
	pc98->system->config.EXTMEM = (UINT16)boot->memory;
	pc98->system->config.SOUND_SW = (UINT8)boot->sound;
	pc98->system->config.samplingrate = Pc98Rate;
	pc98->system->config.idetype[0] = SXSIDEV_HDD;
	pc98->system->config.idetype[2] = SXSIDEV_CDROM;
	int scsi = boot->hardDisk && !file_cmpname(file_getext(boot->disk), "hdd");
	if(scsi) {
		file_cpyname(pc98->system->config.scsihdd[0], boot->disk, MAX_PATH);
	} else if(boot->hardDisk) {
		file_cpyname(pc98->system->config.sasihdd[0], boot->disk, MAX_PATH);
	}
	if(*boot->midi) {
		pc98->system->config.mpuenable = 1;
		pc98->communication->mpu.port = COMPORT_MIDI;
		file_cpyname(pc98->communication->MIDIDEV[0], boot->midi, MAX_PATH);
		file_cpyname(pc98->communication->mpu.mout, cmmidi_midiout_device, MAX_PATH);
	}
	if(fontmng_init() != SUCCESS) {
		pc98 = NULL;
		return 0;
	}
	keystat_initialize();
	scrnmng_initialize(devices);
	commng_initialize();
	pccore_init();
	pccore_reset();
	scrndraw_redraw();
	if(boot->hardDisk && !Pc98HardDiskReady()) {
		Pc98Terminate();
		return 0;
	}
	return 1;
}

void Pc98SendKey(uint8_t key, int pressed)
{
	keystat_senddataraw((REG8)(key | (pressed ? 0 : 0x80)));
}

