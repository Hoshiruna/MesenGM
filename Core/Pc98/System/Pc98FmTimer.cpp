// YM2608 timers and shared 86-PCM interrupt line, derived from NP2kai sound/opntimer.c.
// See ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <sound/fmboard.h>

namespace
{
	class Pc98FmTimer final
	{
		OPNA& _chip;
		bool _timerB;
		NEVENTID Id() const
		{
			if(&_chip == &pc98->sound->opna[1]) {
				return _timerB ? NEVENT_FMTIMER2B : NEVENT_FMTIMER2A;
			}
			return _timerB ? NEVENT_FMTIMERB : NEVENT_FMTIMERA;
		}

		void Schedule(NEVENTPOSITION position) const
		{
			const auto& reg = _chip.s.reg;
			const UINT period = _timerB ? 288 * (256 - reg[0x26]) : 18 * (1024 - ((reg[0x24] << 2) | (reg[0x25] & 3)));
			const auto& timing = pc98->system->timing;
			const UINT scale = (timing.cpumode & CPUMODE_8MHZ) ? 1248 : 1536;
			nevent_set(Id(), (period * scale / 625) * timing.multiple, _timerB ? fmport_b : fmport_a, position);
		}

	public:
		Pc98FmTimer(OPNA& chip, bool timerB) : _chip(chip), _timerB(timerB) {}

		void Enable(bool enabled) const
		{
			if(!enabled) {
				nevent_reset(Id());
			} else if(!nevent_iswork(Id())) {
				Schedule(NEVENT_ABSOLUTE);
			}
		}

		void Tick()
		{
			const UINT mask = _timerB ? 2 : 1;
			auto& state = _chip.s;
			const auto& pcm = pc98->sound->pcm86;
			bool request = false;
			if(pcm.irq == state.irq) {
				request = pcm86gen_intrq(1) || (!(state.status & mask) && pcm.irqflag);
			}
			if((state.reg[0x27] & (mask << 2)) && !(state.status & mask)) {
				state.status |= mask;
				request = true;
			}
			if(request && state.irq != 0xff) {
				pic_setirq(state.irq);
			}
			Schedule(NEVENT_RELATIVE);
			if(!_timerB && (state.reg[0x27] & 0xc0) == 0x80) {
				opngen_csm(&_chip.opngen);
			}
		}
	};

	void Expire(NEVENTITEM item, bool timerB)
	{
		if(item->userData && (item->flag & NEVENT_SETEVENT)) {
			Pc98FmTimer(*reinterpret_cast<POPNA>(item->userData), timerB).Tick();
		}
	}
}

void fmport_a(NEVENTITEM item)
{
	Expire(item, false);
}
void fmport_b(NEVENTITEM item)
{
	Expire(item, true);
}

void opna_timer(POPNA chip, UINT irq, NEVENTID timerA, NEVENTID timerB)
{
	static constexpr UINT8 lines[] = { 3, 13, 10, 12 };
	chip->s.intr = irq & 0xc0;
	if(irq & 0x10) {
		chip->s.irq = lines[(irq >> 6) & 3];
	}
	pc98->events.item[timerA].userData = reinterpret_cast<intptr_t>(chip);
	pc98->events.item[timerB].userData = reinterpret_cast<intptr_t>(chip);
}

void opna_settimer(POPNA chip, REG8 control)
{
	auto& state = chip->s;
	state.reg[0x27] &= ~(control & 0x30);
	state.status &= ~((control & 0x30) >> 4);
	Pc98FmTimer(*chip, false).Enable(control & 1);
	Pc98FmTimer(*chip, true).Enable(control & 2);
	const auto& pcm = pc98->sound->pcm86;
	if((!(control & 3) || (control & 0x30)) && state.irq != 0xff && (pcm.irq != state.irq || !pcm.irqflag)) {
		pic_resetirq(state.irq);
	}
}
