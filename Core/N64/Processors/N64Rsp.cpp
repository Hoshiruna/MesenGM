// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "N64Cpu.h"
#include "N64Rsp.h"

namespace MesenN64
{
#include "N64RspDependencies.inl"
#include "N64RspDma.inl"
#include "N64RspRegisters.inl"
#include "N64RspDecode.inl"
#include "N64RspScalar.inl"
#include "N64RspCop0.inl"
#include "N64RspVector.inl"
#include "N64RspJit.inl"

	void N64Rsp::Run()
	{
		while(Thread::clock < 0) {
			if(status.halted) {
				return step(128);
			}
			Execute();
		}
	}

	void N64Rsp::Execute()
	{
		if constexpr(Accuracy::RSP::Recompiler) {
			if(UseJit) {
				recompiler.block(ipu.pc)->execute(*this);
				step(pipeline.clocks);
				return;
			}
		}
		Interpret();
		step(pipeline.clocks);
	}

	void N64Rsp::Interpret()
	{
		u32 instruction = imem.Read<Word>(ipu.pc);
		BeginInstruction(instruction);
		pipeline.begin();
		OpInfo op0 = DecodeEXECUTE(instruction);
		pipeline.issue(op0);
		InterpretEXECUTE();

		if(!pipeline.singleIssue && !op0.branch()) {
			u32 instruction = imem.Read<Word>(ipu.pc + 4);
			OpInfo op1 = DecodeEXECUTE(instruction);

			if(CanDualIssue(op0, op1)) {
				EndInstruction(0);
				BeginInstruction(instruction);
				pipeline.issue(op1);
				InterpretEXECUTE();
			}
		}

		pipeline.end();
		EndInstruction(0);
	}

	void N64Rsp::BeginInstruction(u32 instruction)
	{
		pipeline.address = ipu.pc;
		pipeline.instruction = instruction;
	}

	s32 N64Rsp::EndInstruction(u32 clocks)
	{
		if(UseJit) {
			step(clocks);
		}

		ipu.r[0].u32 = 0;

		switch(branch.state) {
			case Branch::Step: ipu.pc += 4; return status.halted;
			case Branch::Take:
				ipu.pc += 4;
				branch.DelaySlotActive();
				return status.halted;
			case Branch::DelaySlot:
				ipu.pc = branch.pc;
				branch.reset();
				pipeline.stall();
				if(branch.pc & 4) {
					pipeline.singleIssue = 1;
				}
				return 1;
		}

		std::abort();
	}

	void N64Rsp::Reset()
	{
		Thread::reset();
		dmem.Clear();
		imem.Clear();

		pipeline = {};
		dma = {};
		status.semaphore = 0;
		status.halted = 1;
		status.broken = 0;
		status.full = 0;
		status.singleStep = 0;
		status.interruptOnBreak = 0;
		for(auto& signal : status.signal) {
			signal = 0;
		}
		for(auto& r : ipu.r) {
			r.u32 = 0;
		}
		ipu.pc = 0;
		branch = {};
		for(auto& r : vpu.r) {
			r = zero;
		}
		vpu.acch = zero;
		vpu.accm = zero;
		vpu.accl = zero;
		vpu.vcoh = zero;
		vpu.vcol = zero;
		vpu.vcch = zero;
		vpu.vccl = zero;
		vpu.vce = zero;
		vpu.divin = 0;
		vpu.divout = 0;
		vpu.divdp = 0;

		reciprocals[0] = u16(~0);
		for(u16 index = 1; index < (512); index++) {
			u64 a = index + 512;
			u64 b = (u64(1) << 34) / a;
			reciprocals[index] = u16((b + 1) >> 8);
		}

		for(u16 index = 0; index < (512); index++) {
			u64 a = (index + 512) >> (index & 1);
			u64 b = 1 << 17;
			//find the largest b where b < 1.0 / sqrt(a)
			while(a * (b + 1) * (b + 1) < (u64(1) << 44)) {
				b++;
			}
			inverseSquareRoots[index] = u16(b >> 1);
		}

		if constexpr(Accuracy::RSP::Recompiler) {
			UseJit = true;
			recompiler.reset();
		}
	}

}
