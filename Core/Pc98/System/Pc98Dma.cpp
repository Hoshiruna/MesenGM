// DMA transfer and port logic derived from NP2kai io/dmac.c and mem/dmax86.c. See ../Licenses.
#include <compiler.h>
#include <io/dmac.h>
#include <cpucore.h>
#include <io/iocore.h>
#include <sound/sound.h>
#include <sound/cs4231.h>
#include <mem/dmax86.h>

void DMACCALL dma_dummyout(REG8)
{
}

REG8 DMACCALL dma_dummyin(void)
{
	return (0xff);
}

REG8 DMACCALL dma_dummyproc(REG8)
{
	return 0;
}

static const DMAPROC dmaproc[] = {
	{ dma_dummyout, dma_dummyin, dma_dummyproc }, // NONE
	{ fdc_datawrite, fdc_dataread, fdc_dmafunc }, // 2HD
	{ fdc_datawrite, fdc_dataread, fdc_dmafunc }, // 2DD
	{ dma_dummyout, dma_dummyin, dma_dummyproc }, // SASI
	{ dma_dummyout, dma_dummyin, dma_dummyproc }, // SCSI
	{ dma_dummyout, dma_dummyin, cs4231dmafunc }, // CS4231
	{ dma_dummyout, dma_dummyin, dma_dummyproc }, // Dummy
};

namespace
{
	class Pc98Dma final
	{
		_DMAC& _state;

		void Connect(UINT channel)
		{
			if(channel >= NELEMENTS(_state.dmach)) {
				return;
			}
			UINT selected = DMADEV_NONE;
			for(UINT i = 0; i < _state.devices; ++i) {
				if(_state.device[i].channel == channel) {
					selected = _state.device[i].device;
				}
			}
			_state.dmach[channel].proc = dmaproc[selected < NELEMENTS(dmaproc) ? selected : DMADEV_NONE];
		}

	public:
		explicit Pc98Dma(_DMAC& state) : _state(state) {}
		void Rebind()
		{
			for(UINT i = 0; i < NELEMENTS(_state.dmach); ++i) {
				Connect(i);
			}
		}
		void Detach(REG8 device)
		{
			for(UINT i = 0; i < _state.devices; ++i) {
				if(_state.device[i].device != device) {
					continue;
				}
				const UINT channel = _state.device[i].channel;
				--_state.devices;
				for(; i < _state.devices; ++i) {
					_state.device[i] = _state.device[i + 1];
				}
				Connect(channel);
				return;
			}
		}
		void Attach(REG8 device, REG8 channel)
		{
			Detach(device);
			if(channel >= NELEMENTS(_state.dmach) || _state.devices >= NELEMENTS(_state.device)) {
				return;
			}
			auto& entry = _state.device[_state.devices++];
			entry.device = device;
			entry.channel = channel;
			Connect(channel);
		}
		void Update()
		{
			bool changed = false;
			for(UINT i = 0; i < 4; ++i) {
				auto& channel = _state.dmach[i];
				const UINT bit = 1u << i;
				if(!(_state.mask & bit) && channel.ready) {
					if(_state.work & bit) {
						continue;
					}
					_state.work |= bit;
					if(channel.proc.extproc(DMAEXT_START)) {
						_state.stat &= ~bit;
						_state.working |= bit;
						changed = true;
					}
				} else if(_state.work & bit) {
					_state.work &= ~bit;
					_state.working &= ~bit;
					channel.proc.extproc(DMAEXT_BREAK);
					changed = true;
				}
			}
			if(changed) {
				nevent_forceexit();
			}
		}
		// The CPU calls this between instructions. A zero count encodes the final byte.
		void Step()
		{
			for(UINT i = 0; i < 4; i++) {
				const UINT bit = 1u << i;
				if(!(_state.working & bit)) {
					continue;
				}
				auto& channel = _state.dmach[i];
				if(!channel.leng.w) {
					_state.stat |= bit;
					_state.working &= ~bit;
					channel.proc.extproc(DMAEXT_END);
				}
				channel.leng.w--;
				switch(channel.mode & 0x0c) {
					case 0: channel.proc.inproc(); break;
					case 4: memp_write8(channel.adrs.d, channel.proc.inproc()); break;
					default: channel.proc.outproc(memp_read8(channel.adrs.d)); break;
				}
				channel.adrs.d += (channel.mode & 0x20) ? -1 : 1;
			}
		}

		static UINT Transfer(_DMACH& channel, UINT8* buffer, UINT size)
		{
			UINT length = MIN(channel.leng.w, size);
			if(!length) {
				return 0;
			}
			UINT32 address = channel.adrs.d;
			const UINT32 step = channel.mode & 0x20 ? ~UINT32(0) : 1;
			for(UINT i = 0; i < length; ++i) {
				buffer[i] = MEMP_READ8(address);
				address += step;
			}
			channel.adrs.d = address;
			channel.leng.w -= length;
			if(!channel.leng.w) {
				channel.proc.extproc(DMAEXT_END);
			}
			return length;
		}
	};
}

void dmax86()
{
	Pc98Dma(pc98->io->dmac).Step();
}
void dmac_check()
{
	Pc98Dma(pc98->io->dmac).Update();
}
UINT dmac_getdatas(DMACH ch, UINT8* data, UINT size)
{
	return Pc98Dma::Transfer(*ch, data, size);
}
void dmac_procset()
{
	Pc98Dma(pc98->io->dmac).Rebind();
}
void dmac_attach(REG8 device, REG8 channel)
{
	Pc98Dma(pc98->io->dmac).Attach(device, channel);
}
void dmac_detach(REG8 device)
{
	Pc98Dma(pc98->io->dmac).Detach(device);
}

static void IOOUTCALL dmac_o01(UINT port, REG8 dat)
{
	DMACH dmach;
	int lh;

	dmach = pc98->io->dmac.dmach + ((port >> 2) & 3);
	lh = pc98->io->dmac.lh;
	pc98->io->dmac.lh = (UINT8)(lh ^ 1);
	dmach->adrs.b[lh + DMA32_LOW] = dat;
	dmach->adrsorg.b[lh] = dat;
	dmach->startaddr = dmach->adrs.d;
}

static void IOOUTCALL dmac_o03(UINT port, REG8 dat)
{
	int ch;
	DMACH dmach;
	int lh;

	ch = (port >> 2) & 3;
	dmach = pc98->io->dmac.dmach + ch;
	lh = pc98->io->dmac.lh;
	pc98->io->dmac.lh = lh ^ 1;
	dmach->leng.b[lh] = dat;
	dmach->lengorg.b[lh] = dat;
	pc98->io->dmac.stat &= ~(1 << ch);
	dmach->startcount = dmach->leng.w;
	dmach->lastaddr = dmach->startaddr + dmach->leng.w;
}

static void IOOUTCALL dmac_o13(UINT port, REG8 dat)
{
	pc98->io->dmac.dmach[dat & 3].sreq = dat;
	dmac_check();
	(void)port;
}

static void IOOUTCALL dmac_o15(UINT port, REG8 dat)
{
	if(dat & 4) {
		pc98->io->dmac.mask |= (1 << (dat & 3));
	} else {
		pc98->io->dmac.mask &= ~(1 << (dat & 3));
	}
	dmac_check();
	(void)port;
}

static void IOOUTCALL dmac_o17(UINT port, REG8 dat)
{
	pc98->io->dmac.dmach[dat & 3].mode = dat;
	(void)port;
}

static void IOOUTCALL dmac_o19(UINT port, REG8 dat)
{
	pc98->io->dmac.lh = DMA16_LOW;
	(void)port;
	(void)dat;
}

static void IOOUTCALL dmac_o1b(UINT port, REG8 dat)
{
	pc98->io->dmac.mask = 0x0f;
	pc98->io->dmac.dmach[0].adrs.d = 0;
	pc98->io->dmac.dmach[0].leng.w = 0;
	pc98->io->dmac.dmach[1].adrs.d = 0;
	pc98->io->dmac.dmach[1].leng.w = 0;
	pc98->io->dmac.dmach[2].adrs.d = 0;
	pc98->io->dmac.dmach[2].leng.w = 0;
	pc98->io->dmac.dmach[3].adrs.d = 0;
	pc98->io->dmac.dmach[3].leng.w = 0;
	(void)port;
	(void)dat;
}

static void IOOUTCALL dmac_o1d(UINT port, REG8 dat)
{
	pc98->io->dmac.mask = 0;
	dmac_check();
	(void)port;
	(void)dat;
}

static void IOOUTCALL dmac_o1f(UINT port, REG8 dat)
{
	pc98->io->dmac.mask = dat;
	dmac_check();
	(void)port;
}

static void IOOUTCALL dmac_o21(UINT port, REG8 dat)
{ //バンク設定

	DMACH dmach;
	dmach = pc98->io->dmac.dmach + (((port >> 1) + 1) & 3);
	dmach->adrs.b[DMA32_HIGH + DMA16_LOW] = dat;
	dmach->adrs.b[DMA32_HIGH + DMA16_HIGH] = 0;
	dmach->startaddr = dmach->adrs.d;
	dmach->lastaddr |= UINT32(dat) << 16;
}

static void IOOUTCALL dmac_o29(UINT port, REG8 dat)
{
	DMACH dmach;

	dmach = pc98->io->dmac.dmach + (dat & 3);
	dmach->bound = (dat >> 2) & 3;
	(void)port;
}

static REG8 IOINPCALL dmac_i01(UINT port)
{
	DMACH dmach;
	int lh;

	dmach = pc98->io->dmac.dmach + ((port >> 2) & 3);
	lh = pc98->io->dmac.lh;
	pc98->io->dmac.lh = lh ^ 1;
	return (dmach->adrs.b[lh + DMA32_LOW]);
}

static REG8 IOINPCALL dmac_i03(UINT port)
{
	DMACH dmach;
	int lh;

	dmach = pc98->io->dmac.dmach + ((port >> 2) & 3);
	lh = pc98->io->dmac.lh;
	pc98->io->dmac.lh = lh ^ 1;
	return (dmach->leng.b[lh]);
}

static REG8 IOINPCALL dmac_i11(UINT port)
{
	REG8 ret = pc98->io->dmac.stat;
	pc98->io->dmac.stat &= 0xf0;
	return (ret); // ToDo!!
}
static void IOOUTCALL dmac_oe05(UINT port, REG8 dat)
{
	auto& channel = pc98->io->dmac.dmach[((port - 5) & 7) >> 1];
	channel.adrs.b[DMA32_HIGH + DMA16_HIGH] = dat;
	channel.startaddr = channel.adrs.d;
	channel.lastaddr |= UINT32(dat & 0x7f) << 24;
}

static const IOOUT dmaco00[16] = {
	dmac_o01,
	dmac_o03,
	dmac_o01,
	dmac_o03,
	dmac_o01,
	dmac_o03,
	dmac_o01,
	dmac_o03,
	NULL,
	dmac_o13,
	dmac_o15,
	dmac_o17,
	dmac_o19,
	dmac_o1b,
	dmac_o1d,
	dmac_o1f
};

static const IOINP dmaci00[16] = {
	dmac_i01,
	dmac_i03,
	dmac_i01,
	dmac_i03,
	dmac_i01,
	dmac_i03,
	dmac_i01,
	dmac_i03,
	dmac_i11,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL,
	NULL
};

static const IOOUT dmaco21[8] = {
	dmac_o21,
	dmac_o21,
	dmac_o21,
	dmac_o21,
	dmac_o29,
	NULL,
	NULL,
	NULL
};

void dmac_reset(const NP2CFG* pConfig)
{
	ZeroMemory(&pc98->io->dmac, sizeof(pc98->io->dmac));
	pc98->io->dmac.lh = DMA16_LOW;
	pc98->io->dmac.mask = 0xf;
	dmac_procset();
	(void)pConfig;
}

void dmac_bind(void)
{
	iocore_attachsysoutex(0x0001, 0x0ce1, dmaco00, 16);
	iocore_attachsysinpex(0x0001, 0x0ce1, dmaci00, 16);
	iocore_attachsysoutex(0x0021, 0x0cf1, dmaco21, 8);
	iocore_attachout(0x0e05, dmac_oe05); //DMA ch.0
	iocore_attachout(0x0e07, dmac_oe05); //DMA ch.1
	iocore_attachout(0x0e09, dmac_oe05); //DMA ch.2
	iocore_attachout(0x0e0b, dmac_oe05); //DMA ch.3
}
