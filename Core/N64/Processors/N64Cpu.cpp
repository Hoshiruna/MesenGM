// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "N64Cpu.h"
#include "N64Rsp.h"

namespace MesenN64
{
#include "N64CpuContext.inl"
#include "N64CpuDataCache.inl"
#include "N64CpuTlb.inl"
#include "N64CpuBus.inl"
#include "N64CpuMemory.inl"
#include "N64CpuExceptions.inl"
#include "N64CpuFloatMath.inl"
#include "N64CpuDecode.inl"
#include "N64CpuInteger.inl"
#include "N64CpuCop0.inl"
#include "N64CpuFloat.inl"
#include "N64CpuCop2.inl"
#include "N64CpuJit.inl"

	void N64Cpu::Execute()
	{
		if(auto interrupts = scc.cause.interruptPending & scc.status.interruptMask) {
			if(scc.status.interruptEnable && !scc.status.exceptionLevel && !scc.status.errorLevel) {
				step(1 * 2);
				return exception.interrupt();
			}
		}
		if(scc.nmiPending) {
			step(1 * 2);
			return exception.nmi();
		}
		if(scc.sysadFrozen) {
			step(1 * 2);
			return;
		}

		if constexpr(Accuracy::CPU::Recompiler) {
			if(UseJit) {
				if(auto address = TranslateFast(ipu.pc)) {
					if(auto block = recompiler.FindBlock(static_cast<u32>(address))) {
						return block->execute(*this);
					}
				}
				if(auto address = Translate(ipu.pc)) {
					recompiler.block(static_cast<u32>(ipu.pc), static_cast<u32>(*address))->execute(*this);
				}
				return;
			}
		}
		Interpret();
	}

	void N64Cpu::Interpret()
	{
		auto data = fetch(ipu.pc);
		if(!data) {
			return;
		}
		BeginInstruction(*data);
		DecodeEXECUTE();
		EndInstruction();
	}

	void N64Cpu::BeginInstruction(u32 instruction)
	{
		pipeline.address = ipu.pc;
		pipeline.instruction = instruction;
	}

	s32 N64Cpu::EndInstruction()
	{
		if(UseJit) {
			//simulates timings without performing actual icache loads
			icache.step(static_cast<u32>(ipu.pc), static_cast<u32>(TranslateFast(ipu.pc)));
		}

		ipu.r[0].u64 = 0;

		switch(branch.state) {
			case Branch::Step: ipu.pc += 4; return 0;
			case Branch::Take:
				ipu.pc += 4;
				branch.DelaySlotActive(true);
				return 0;
			case Branch::NotTaken:
				ipu.pc += 4;
				branch.DelaySlotActive(false);
				return 0;
			case Branch::DelaySlotTaken:
				ipu.pc = branch.pc;
				branch.reset();
				return 1;
			case Branch::DelaySlotNotTaken:
				ipu.pc += 4;
				branch.reset();
				return 0;
			case Branch::Exception: branch.reset(); return 1;
			case Branch::Discard:
				ipu.pc += 8;
				branch.reset();
				return 1;
		}

		std::abort();
	}

	void N64Cpu::Reset(bool reset)
	{
		Thread::reset();

		pipeline = {};
		branch = {};
		context.endian = Context::Endian::Big;
		context.mode = Context::Mode::Kernel;
		context.bits = 64;
		for(auto& segment : context.segment) {
			segment = Context::Segment::Unused;
		}
		icache.power(reset);
		dcache.power(reset);
		for(auto& entry : tlb.entry) {
			entry = {}, entry.synchronize();
		}
		tlb.physicalAddress = 0;
		tlb.tlbCache = {};
		devirtualizeCache = {};
		for(auto& r : ipu.r) {
			r.u64 = 0;
		}
		ipu.lo.u64 = 0;
		ipu.hi.u64 = 0;
		ipu.r[29].u64 = 0xffff'ffff'a400'1ff0ull; //stack pointer
		ipu.pc = 0xffff'ffff'bfc0'0000ull;
		scc = {};
		for(auto& r : fpu.r) {
			r.u64 = 0;
		}
		fpu.csr = {};
		cop2 = {};
		fenv.setRound(N64FloatEnvironment::toNearest);
		context.SetMode();

		if constexpr(Accuracy::CPU::Recompiler) {
			UseJit = true;
			recompiler.reset();
		}
	}

}
