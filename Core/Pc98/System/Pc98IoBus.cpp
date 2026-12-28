// PC-98 port decoding derived from NP2kai io/iocore.c. See ../Licenses.
#include "compiler.h"
#include "Pc98Debug.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <cbus/ideio.h>
#include <cbus/mpu98ii.h>
#include <cbus/smpu98.h>
#include <io/iocore16.tbl>

namespace
{
	class Pc98IoBus final
	{
		Pc98PortState& _io;
		void Wait() const { CPU_REMCLOCK -= _io.dispatch.busclock; }
		UINT Termination(UINT port) const { return port & 0xc00 ? 0 : _io.termination[port & 255]; }
		IOFUNC Page(UINT port) const { return _io.dispatch.base[(port >> 8) & 255]; }
		UINT8 Input(UINT port) const { return Page(port)->ioinp[port & 255](port); }
		void Output(UINT port, UINT8 data) const { Page(port)->ioout[port & 255](port, data); }
		UINT16 ReadWord(UINT port) const
		{
			Wait();
			if(port >= 0xcfc && port <= 0xcff) {
				return pcidev_r16_0xcfc(port);
			}
			if(port == 0x640) {
				return ideio_r16(port);
			}
			auto& midi = pc98->smpu->smpu98;
			const UINT index = port - midi.port;
			if(midi.enable && index < 16 && smpu98_io16inpfunc[index]) {
				return smpu98_io16inpfunc[index](port);
			}
			if((port & 0xfffc) == 0x5c) {
				return artic_r16(port);
			}
			const UINT mode = Termination(port);
			if(mode == TERM_WORD) {
				return WORD_TERMINATE;
			}
			const UINT low = Input(port);
			switch(mode) {
				case TERM_ACTIVE: return (CPU_AX & 0xff00) | low;
				case TERM_PLUS: return 0xff00 | low;
				case TERM_MINUS: return low;
				case TERM_EXT08: return 0x0800 | low;
				default: return low | (Input((port + 1) & 0xffff) << 8);
			}
		}
		void WriteWord(UINT port, UINT16 data) const
		{
			Wait();
			if(port >= 0xcfc && port <= 0xcff) {
				return pcidev_w16_0xcfc(port, data);
			}
			if(port == 0x640) {
				return ideio_w16(port, data);
			}
			auto& midi = pc98->smpu->smpu98;
			const UINT index = port - midi.port;
			if(midi.enable && index < 16 && smpu98_io16outfunc[index]) {
				return smpu98_io16outfunc[index](port, data);
			}
			if((port & 0xfff1) == 0x4a0) {
				return egc_w16(port, data);
			}
			const UINT mode = Termination(port);
			if(mode == TERM_WORD) {
				return;
			}
			Output(port, UINT8(data));
			if(!mode) {
				Output((port + 1) & 0xffff, UINT8(data >> 8));
			}
		}

	public:
		explicit Pc98IoBus(Pc98PortState& io) : _io(io) {}
		// Split dwords retain the original bus waits, with one debugger event per CPU access.
		UINT32 Read(UINT port, int width) const
		{
			UINT32 value;
			if(width == 2) {
				value = ReadWord(port);
			} else {
				Wait();
				if(width == 1) {
					value = Input(port);
				} else if((port & 0xfffb) == 0xcf8) {
					value = pcidev_r32(port);
				} else {
					value = ReadWord(port);
					value |= UINT32(ReadWord((port + 2) & 0xffff)) << 16;
				}
			}
			if(pc98->hooks) {
				Pc98Bus(port, value, width, 0, 1);
			}
			return value;
		}
		void Write(UINT port, UINT32 data, int width) const
		{
			if(pc98->hooks) {
				Pc98Bus(port, data, width, 1, 1);
			}
			if(width == 2) {
				return WriteWord(port, UINT16(data));
			}
			Wait();
			if(width == 1) {
				return Output(port, UINT8(data));
			}
			if((port & 0xfffb) == 0xcf8) {
				return pcidev_w32(port, data);
			}
			WriteWord(port, UINT16(data));
			WriteWord((port + 2) & 0xffff, UINT16(data >> 16));
		}
	};
}

REG8 IOINPCALL iocore_inp8(UINT port)
{
	return Pc98IoBus(*pc98->io).Read(port, 1);
}
REG16 IOINPCALL iocore_inp16(UINT port)
{
	return Pc98IoBus(*pc98->io).Read(port, 2);
}
UINT32 IOINPCALL iocore_inp32(UINT port)
{
	return Pc98IoBus(*pc98->io).Read(port, 4);
}
void IOOUTCALL iocore_out8(UINT port, REG8 data)
{
	Pc98IoBus(*pc98->io).Write(port, data, 1);
}
void IOOUTCALL iocore_out16(UINT port, REG16 data)
{
	Pc98IoBus(*pc98->io).Write(port, data, 2);
}
void IOOUTCALL iocore_out32(UINT port, UINT32 data)
{
	Pc98IoBus(*pc98->io).Write(port, data, 4);
}
