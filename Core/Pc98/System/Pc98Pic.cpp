// Dual 8259 interrupt controllers. Derived from NP2kai io/pic.c, see ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>

namespace
{
	class Pc98Pic final
	{
		_PICITEM& _master;
		_PICITEM& _slave;

		static UINT Priority(const _PICITEM& chip, UINT pending)
		{
			// A higher priority interrupt already being serviced blocks lower ones.
			if(!(chip.ocw3 & 0x20)) {
				pending |= chip.isr;
			}
			UINT line = chip.pry & 7;
			while(!(pending & (1u << line))) {
				line = (line + 1) & 7;
			}
			return line;
		}

		static void Acknowledge(_PICITEM& chip, UINT bit)
		{
			chip.isr |= bit;
			chip.irr &= ~bit;
		}

	public:
		explicit Pc98Pic(_PIC& pic) : _master(pic.pi[0]), _slave(pic.pi[1]) {}
		void Dispatch()
		{
			if(!CPU_isEI) {
				return;
			}
			const UINT secondary = _slave.irr & ~_slave.imr;
			const UINT cascade = 1u << (_slave.icw[2] & 7);
			const UINT primary = (_master.irr | (secondary ? cascade : 0)) & ~_master.imr;
			if(!primary) {
				return;
			}

			UINT line = Priority(_master, primary);
			const bool cascaded = (_master.icw[2] & (1u << line)) != 0;
			if(cascaded) {
				if(!secondary) {
					return;
				}
				line = Priority(_slave, secondary);
			}
			auto& chip = cascaded ? _slave : _master;
			const UINT bit = 1u << line;
			if(chip.isr & bit) {
				return;
			}
			if(cascaded) {
				Acknowledge(_master, cascade);
			} else if(line == 0) {
				nevent_reset(NEVENT_PICMASK);
			}
			Acknowledge(chip, bit);
			CPU_INTERRUPT((chip.icw[1] & 0xf8) | line, 0);
		}

		void Raise(UINT irq)
		{
			const UINT bit = 1u << (irq & 7);
			if(irq & 8) {
				_slave.irr |= bit;
				return;
			}
			_master.irr |= bit;
			const auto& timer = pc98->io->pit.ch[0];
			if((bit & _master.imr & PIC_SYSTEMTIMER) && (timer.ctrl & 0x0c) == 4) {
				const UINT period = timer.value > 8 ? timer.value : 65536;
				nevent_set(NEVENT_PICMASK, period * pc98->system->timing.multiple / 4, picmask, NEVENT_ABSOLUTE);
			}
			if(bit & _master.isr & PIC_CRTV) {
				_master.irr &= ~PIC_CRTV;
				pc98->io->gdc.vsyncint = 1;
			}
		}

		static void IOOUTCALL Command(UINT port, REG8 data)
		{
			auto& chip = pc98->io->pic.pi[(port >> 3) & 1];
			chip.writeicw = 0;
			switch(data & 0x18) {
				case 0: {
					// OCW2 can either name a line or end the highest priority service.
					if(!(data & 0x40) && !chip.isr) {
						return;
					}
					UINT line = data & 0x40 ? data & 7 : Priority(chip, chip.isr);
					if(data & 0x80) {
						chip.pry = (line + 1) & 7;
					}
					if(data & 0x20) {
						chip.isr &= ~(1u << line);
					}
					nevent_forceexit();
					break;
				}
				case 8:
					if(!(data & 2)) {
						data = (data & 1) | (chip.ocw3 & 1);
					}
					if(!(data & 0x40)) {
						data = (data & ~0x20) | (chip.ocw3 & 0x20);
					}
					chip.ocw3 = data;
					break;
				default:
					chip.icw[0] = data;
					chip.imr = chip.irr = chip.ocw3 = chip.pry = 0;
					chip.writeicw = 1;
			}
		}

		static void IOOUTCALL WriteMask(UINT port, REG8 data)
		{
			auto& chip = pc98->io->pic.pi[(port >> 3) & 1];
			if(chip.writeicw && chip.writeicw < 4) {
				chip.icw[chip.writeicw++] = data;
				if(chip.writeicw >= 3 + (chip.icw[0] & 1)) {
					chip.writeicw = 0;
				}
			} else {
				UINT enabled = chip.imr & ~data;
				chip.imr = data;
				if(CPU_isDI || !(chip.irr & enabled)) {
					return;
				}
			}
			nevent_forceexit();
		}
		static REG8 IOINPCALL ReadStatus(UINT port)
		{
			const auto& chip = pc98->io->pic.pi[(port >> 3) & 1];
			return chip.ocw3 & 1 ? chip.isr : chip.irr;
		}
		static REG8 IOINPCALL ReadMask(UINT port) { return pc98->io->pic.pi[(port >> 3) & 1].imr; }
	};
}

void pic_irq()
{
	Pc98Pic(pc98->io->pic).Dispatch();
}
void pic_setirq(REG8 irq)
{
	Pc98Pic(pc98->io->pic).Raise(irq);
}
void pic_resetirq(REG8 irq)
{
	pc98->io->pic.pi[(irq >> 3) & 1].irr &= ~(1u << (irq & 7));
}
void picmask(NEVENTITEM item)
{
	if(item->flag & NEVENT_SETEVENT) {
		auto& master = pc98->io->pic.pi[0];
		master.irr &= ~(master.imr & PIC_SYSTEMTIMER);
	}
}
void pic_reset(const NP2CFG*)
{
	pc98->io->pic.pi[0] = { { 0x11, 0x08, 0x80, 0x1d }, 0x7d };
	pc98->io->pic.pi[1] = { { 0x11, 0x10, 0x07, 0x09 }, 0x71 };
}
void pic_bind()
{
	static const IOOUT outputs[4] = { Pc98Pic::Command, Pc98Pic::WriteMask };
	static const IOINP inputs[4] = { Pc98Pic::ReadStatus, Pc98Pic::ReadMask };
	iocore_attachsysoutex(0, 0x0cf1, outputs, 4);
	iocore_attachsysinpex(0, 0x0cf1, inputs, 4);
}
