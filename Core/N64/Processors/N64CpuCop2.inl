// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.

void N64Cpu::MFC2(r64& rt, u8 rd)
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	rt.u64 = s32(cop2.latch);
}

void N64Cpu::DMFC2(r64& rt, u8 rd)
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	rt.u64 = cop2.latch;
}

void N64Cpu::CFC2(r64& rt, u8 rd)
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	rt.u64 = s32(cop2.latch);
}

void N64Cpu::MTC2(cr64& rt, u8 rd)
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	cop2.latch = rt.u64;
}

void N64Cpu::DMTC2(cr64& rt, u8 rd)
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	cop2.latch = rt.u64;
}

void N64Cpu::CTC2(cr64& rt, u8 rd)
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	cop2.latch = rt.u64;
}

void N64Cpu::COP2INVALID()
{
	if(!scc.status.enable.coprocessor2) {
		return exception.coprocessor2();
	}
	exception.reservedInstructionCop2();
}
