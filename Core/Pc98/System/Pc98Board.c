#include <compiler.h>
#include <Pc98Hardware.h>
#include <dosio.h>
#include <timemng.h>
#include <cpucore.h>
#include <Pc98AddressSpace.h>
#include <pccore.h>
#include <io/iocore.h>
#include <commng.h>
#include "Pc98Communication.h"
#include <cbus/cbuscore.h>
#include <cbus/cbuspnp.h>
#include <cbus/ideio.h>
#include <cbus/mpu98ii.h>
#include <cbus/pc9861k.h>
#include <cbus/scsiio.h>
#include <cbus/smpu98.h>
#include <bios/bios.h>
#include <cbus/amd98.h>
#include <cbus/board14.h>
#include <cbus/boardws.h>
#include <sound/sound.h>
#include <sound/fmboard.h>
#include <sound/soundrom.h>
#include <sound/beep.h>
#include <vram/maketext.h>
#include <vram/palettes.h>
#include <vram/vram.h>
#include <vram/scrndraw.h>
#include <vram/dispsync.h>
#include <diskimage/fddfile.h>
#include <fdd/fdd_mtr.h>
#include <fdd/sxsi.h>
#include <calendar.h>
#include <io/bmsio.h>
#include <keystat.h>

// The C drivers borrow pointers into one allocation owned by Pc98Machine.
// No driver owns the state of another device.
typedef struct
{
	Pc98Devices devices;
	Pc98Communication communication;
	struct Pc98PortState io;
	struct Pc98AddressSpace memory;
	struct Pc98ProcessorState cpu;
	struct Pc98System system;
	struct Pc98Storage storage;
	struct Pc98Floppy floppy;
	struct Pc98Ide ide;
	struct Pc98Scsi scsi;
	struct Pc98SoundBoard sound;
	struct Pc98Beeper beep;
	struct Pc98VideoMemory video;
	struct Pc98PaletteState palette;
	struct Pc98Display display;
	struct Pc98Keyboard keyboard;
	struct Pc98Calendar rtc;
	struct Pc98Mpu midi;
	struct Pc98Smpu smpu;
	struct Pc98DisplaySync sync;
	struct Pc98Text text;
	struct Pc98Bios bios;
	struct Pc98Mixer mixer;
	struct Pc98BankMemory bms;
	struct Pc98Motor motor;
	struct Pc98PlugAndPlay pnp;
	struct Pc98Serial serial;
	struct Pc98Amd98 amd;
	struct Pc98MusicGen music;
	struct Pc98WaveStar wave;
	struct Pc98SoundRom rom;
} Pc98Board;

Pc98Devices* Pc98AllocateBoard(void)
{
	Pc98Board* board = (Pc98Board*)calloc(1, sizeof(Pc98Board));
	return board ? &board->devices : NULL;
}

void Pc98FreeBoard(Pc98Devices* devices)
{
	free(devices);
}

void Pc98BindBoard(Pc98Devices* devices)
{
	Pc98Board* board = (Pc98Board*)devices;
	memset(board, 0, sizeof(*board));
	devices->communication = &board->communication;
	devices->memory = &board->memory;
	devices->io = &board->io;
	devices->cpu = &board->cpu;
	devices->system = &board->system;
	devices->storage = &board->storage;
	devices->floppy = &board->floppy;
	devices->ide = &board->ide;
	devices->scsi = &board->scsi;
	devices->sound = &board->sound;
	devices->beep = &board->beep;
	devices->video = &board->video;
	devices->palette = &board->palette;
	devices->display = &board->display;
	devices->keyboard = &board->keyboard;
	devices->rtc = &board->rtc;
	devices->midi = &board->midi;
	devices->smpu = &board->smpu;
	devices->sync = &board->sync;
	devices->text = &board->text;
	devices->bios = &board->bios;
	devices->mixer = &board->mixer;
	devices->bms = &board->bms;
	devices->motor = &board->motor;
	devices->pnp = &board->pnp;
	devices->serial = &board->serial;
	devices->amd = &board->amd;
	devices->music = &board->music;
	devices->wave = &board->wave;
	devices->rom = &board->rom;
	board->bms.bmsiocfg.port = 0xec;
	board->bms.bmsiocfg.portmask = 0xffff;
	board->bms.bmsiocfg.numbanks = 16;
	for(UINT i = 0; i < 16; i++) {
		board->palette.pal_monotable[i] = (i >> 2) & 1;
	}
	for(int i = 0; i < 4; i++) {
		devices->diskUnits[i] = i;
	}
	board->io.printing.lastData = 0xff;
	board->io.printing.prtIEEE_data = 0xff;
	board->io.printing.i14bData = 0xff;
	board->io.printing.i14eData = 0x01;
	board->ide.cdda.cdda_softvolumereg_L = 0xff;
	board->ide.cdda.cdda_softvolumereg_R = 0xff;
	board->wave.pnp_slot = -1;
	board->sound.codec.cs4231_DACvolume_L = 1024;
	board->sound.codec.cs4231_DACvolume_R = 1024;
	board->sound.codec.cs4231_DACvolumereg_L = 0xff;
	board->sound.codec.cs4231_DACvolumereg_R = 0xff;
	board->sound.board118.a460_soundid = 0x80;
	board->sound.board118.sound118 = 0x05;
	pc98 = devices;
	Pc98InitMapping();
}
