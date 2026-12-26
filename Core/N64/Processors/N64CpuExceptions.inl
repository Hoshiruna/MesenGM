// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
void N64Cpu::Exception::trigger(u32 code, u32 coprocessor, bool tlbMiss)
{
	u64 vectorBase = !self.scc.status.vectorLocation ? (s32)0x8000'0000 : (s32)0xbfc0'0200;

	u16 vectorOffset = 0x0180;
	if(tlbMiss) {
		//use special vector offset for TLB load/store miss exceptions when EXL=0
		if(!self.scc.status.exceptionLevel) {
			if(self.context.bits == 32) {
				vectorOffset = 0x0000;
			}
			if(self.context.bits == 64) {
				vectorOffset = 0x0080;
			}
		}
	}

	if(!self.scc.status.exceptionLevel) {
		self.scc.epc = self.ipu.pc;
		self.scc.status.exceptionLevel = 1;
		self.scc.cause.branchDelay = self.branch.InDelaySlot();
		if(self.scc.cause.branchDelay) {
			self.scc.epc -= 4;
		}
	}
	self.scc.cause.exceptionCode = code;
	self.scc.cause.coprocessorError = coprocessor;

	self.ipu.pc = vectorBase + vectorOffset;
	self.branch.exception();
	self.context.SetMode();
}

auto N64Cpu::Exception::interrupt() -> void
{ trigger(0); }
auto N64Cpu::Exception::tlbModification() -> void
{ trigger(1); }
auto N64Cpu::Exception::tlbLoadInvalid() -> void
{ trigger(2, 0, 0); }
auto N64Cpu::Exception::tlbLoadMiss() -> void
{ trigger(2, 0, 1); }
auto N64Cpu::Exception::tlbStoreInvalid() -> void
{ trigger(3, 0, 0); }
auto N64Cpu::Exception::tlbStoreMiss() -> void
{ trigger(3, 0, 1); }
auto N64Cpu::Exception::addressLoad() -> void
{ trigger(4); }
auto N64Cpu::Exception::addressStore() -> void
{ trigger(5); }
auto N64Cpu::Exception::busInstruction() -> void
{ trigger(6); }
auto N64Cpu::Exception::busData() -> void
{ trigger(7); }
auto N64Cpu::Exception::systemCall() -> void
{ trigger(8); }
auto N64Cpu::Exception::breakpoint() -> void
{ trigger(9); }
auto N64Cpu::Exception::reservedInstruction() -> void
{ trigger(10); }
void N64Cpu::Exception::reservedInstructionCop2()
{ trigger(10, 2); }
auto N64Cpu::Exception::coprocessor0() -> void
{ trigger(11, 0); }
auto N64Cpu::Exception::coprocessor1() -> void
{ trigger(11, 1); }
auto N64Cpu::Exception::coprocessor2() -> void
{ trigger(11, 2); }
auto N64Cpu::Exception::coprocessor3() -> void
{ trigger(11, 3); }
auto N64Cpu::Exception::arithmeticOverflow() -> void
{ trigger(12); }
auto N64Cpu::Exception::trap() -> void
{ trigger(13); }
auto N64Cpu::Exception::floatingPoint() -> void
{ trigger(15); }
auto N64Cpu::Exception::watchAddress() -> void
{ trigger(23); }

void N64Cpu::Exception::nmi()
{
	self.scc.status.vectorLocation = 1;
	self.scc.status.tlbShutdown = 0;
	self.scc.status.softReset = 0;
	self.scc.status.errorLevel = 1;
	self.scc.epcError = self.ipu.pc;
	self.ipu.pc = 0xffff'ffff'bfc0'0000;
}
