// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
auto N64Cpu::Recompiler::pool(u32 address) -> Pool*
{
	auto& pool = pools[address >> 8 & 0x1fffff];
	if(!pool) {
		pool = &poolStorage.emplace_back();
	}
	return pool;
}

auto N64Cpu::Recompiler::block(u32 vaddr, u32 address, bool singleInstruction) -> Block*
{
	if(auto block = pool(address)->blocks[address >> 2 & 0x3f]) {
		return block;
	}
	auto block = emit(vaddr, address, singleInstruction);
	pool(address)->blocks[address >> 2 & 0x3f] = block;

	return block;
}

auto N64Cpu::Recompiler::FindBlock(u32 address) -> Block*
{
	auto& pool = pools[address >> 8 & 0x1fffff];
	if(pool) {
		return pool->blocks[address >> 2 & 0x3f];
	}
	return nullptr;
}

auto N64Cpu::Recompiler::emit(u32 vaddr, u32 address, bool singleInstruction) -> Block*
{
	if(IsFull()) {
		reset();
	}

	auto block = &codeBlocks.emplace_back();
	beginFunction(3);

	Thread thread {};
	bool hasBranched = 0;
	while(true) {
		u32 instruction = static_cast<u32>(self.ReadPhysical<Word>(address, thread));
		if(callInstructionPrologue) {
			mov32(reg(1), imm(instruction));
			call(&N64Cpu::BeginInstruction);
		}
		bool branched = EmitEXECUTE(instruction);
		if((instruction == 0x1000'ffff //beq 0,0,<pc>
				|| instruction == (2 << 26 | vaddr >> 2 & 0x3ff'ffff))) { //j <pc>
			//accelerate idle loops
			mov32(reg(1), imm(64 * 2));
			call(&N64Cpu::step);
		}
		call(&N64Cpu::EndInstruction);
		vaddr += 4;
		address += 4;
		if(hasBranched || (address & 0xfc) == 0 || singleInstruction) {
			break; //block boundary
		}
		hasBranched = branched;
		testJumpEpilog();
	}
	jumpEpilog();

	block->code = endFunction();

	return block;
}

#define Sa  (instruction >>  6 & 31)
#define Rdn (instruction >> 11 & 31)
#define Rtn (instruction >> 16 & 31)
#define Rsn (instruction >> 21 & 31)
#define Fdn (instruction >>  6 & 31)
#define Fsn (instruction >> 11 & 31)
#define Ftn (instruction >> 16 & 31)

#define IpuBase   offsetof(IPU, r[16])
#define IpuReg(r) sreg(1), offsetof(IPU, r) - IpuBase
#define Rd        IpuReg(r[0]) + Rdn * sizeof(r64)
#define Rt        IpuReg(r[0]) + Rtn * sizeof(r64)
#define Rt32      IpuReg(r[0].u32) + Rtn * sizeof(r64)
#define Rs        IpuReg(r[0]) + Rsn * sizeof(r64)
#define Rs32      IpuReg(r[0].u32) + Rsn * sizeof(r64)
#define Lo        IpuReg(lo)
#define Hi        IpuReg(hi)

#define FpuBase   offsetof(FPU, r[16])
#define FpuReg(r) sreg(2), offsetof(FPU, r) - FpuBase
#define Fd        FpuReg(r[0]) + Fdn * sizeof(r64)
#define Fs        FpuReg(r[0]) + Fsn * sizeof(r64)
#define Ft        FpuReg(r[0]) + Ftn * sizeof(r64)

#define i16 s16(instruction)
#define Immediate16 u16(instruction)
#define Immediate26 u32(instruction & 0x03ff'ffff)

bool N64Cpu::Recompiler::EmitEXECUTE(u32 instruction)
{
	switch(instruction >> 26) {
		//SPECIAL
		case 0x00: {
			return EmitSPECIAL(instruction);
		}

		//REGIMM
		case 0x01: {
			return EmitREGIMM(instruction);
		}

		//J Immediate26
		case 0x02: {
			mov32(reg(1), imm(Immediate26));
			call(&N64Cpu::J);
			return 1;
		}

		//JAL Immediate26
		case 0x03: {
			mov32(reg(1), imm(Immediate26));
			call(&N64Cpu::JAL);
			return 1;
		}

		//BEQ Rs,Rt,i16
		case 0x04: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::BEQ);
			return 1;
		}

		//BNE Rs,Rt,i16
		case 0x05: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::BNE);
			return 1;
		}

		//BLEZ Rs,i16
		case 0x06: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BLEZ);
			return 1;
		}

		//BGTZ Rs,i16
		case 0x07: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BGTZ);
			return 1;
		}

		//ADDI Rt,Rs,i16
		case 0x08: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::ADDI);
			return 0;
		}

		//ADDIU Rt,Rs,i16
		case 0x09: {
			add32(reg(0), mem(Rs32), imm(i16));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rt), reg(0));
			return 0;
		}

		//SLTI Rt,Rs,i16
		case 0x0a: {
			cmp64(mem(Rs), imm(i16), set_slt);
			mov64_f(mem(Rt), flag_slt);
			return 0;
		}

		//SLTIU Rt,Rs,i16
		case 0x0b: {
			cmp64(mem(Rs), imm(i16), set_ult);
			mov64_f(mem(Rt), flag_ult);
			return 0;
		}

		//ANDI Rt,Rs,Immediate16
		case 0x0c: {
			and64(mem(Rt), mem(Rs), imm(Immediate16));
			return 0;
		}

		//ORI Rt,Rs,Immediate16
		case 0x0d: {
			or64(mem(Rt), mem(Rs), imm(Immediate16));
			return 0;
		}

		//XORI Rt,Rs,Immediate16
		case 0x0e: {
			xor64(mem(Rt), mem(Rs), imm(Immediate16));
			return 0;
		}

		//LUI Rt,Immediate16
		case 0x0f: {
			mov64(mem(Rt), imm(s32(Immediate16 << 16)));
			return 0;
		}

		//SCC
		case 0x10: {
			return EmitSCC(instruction);
		}

		//FPU
		case 0x11: {
			return EmitFPU(instruction);
		}

		//COP2
		case 0x12: {
			return EmitCOP2(instruction);
		}

		//COP3
		case 0x13: {
			call(&N64Cpu::COP3);
			return 1;
		}

		//BEQL Rs,Rt,i16
		case 0x14: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::BEQL);
			return 1;
		}

		//BNEL Rs,Rt,i16
		case 0x15: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::BNEL);
			return 1;
		}

		//BLEZL Rs,i16
		case 0x16: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BLEZL);
			return 1;
		}

		//BGTZL Rs,i16
		case 0x17: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BGTZL);
			return 1;
		}

		//DADDI Rt,Rs,i16
		case 0x18: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::DADDI);
			return 0;
		}

		//DADDIU Rt,Rs,i16
		case 0x19: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::DADDIU);
			return 0;
		}

		//LDL Rt,Rs,i16
		case 0x1a: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LDL);
			return 0;
		}

		//LDR Rt,Rs,i16
		case 0x1b: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LDR);
			return 0;
		}

		//INVALID
		case 0x1c:
		case 0x1d:
		case 0x1e:
		case 0x1f: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//LB Rt,Rs,i16
		case 0x20: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LB);
			return 0;
		}

		//LH Rt,Rs,i16
		case 0x21: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LH);
			return 0;
		}

		//LWL Rt,Rs,i16
		case 0x22: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LWL);
			return 0;
		}

		//LW Rt,Rs,i16
		case 0x23: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LW);
			return 0;
		}

		//LBU Rt,Rs,i16
		case 0x24: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LBU);
			return 0;
		}

		//LHU Rt,Rs,i16
		case 0x25: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LHU);
			return 0;
		}

		//LWR Rt,Rs,i16
		case 0x26: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LWR);
			return 0;
		}

		//LWU Rt,Rs,i16
		case 0x27: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LWU);
			return 0;
		}

		//SB Rt,Rs,i16
		case 0x28: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SB);
			return 0;
		}

		//SH Rt,Rs,i16
		case 0x29: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SH);
			return 0;
		}

		//SWL Rt,Rs,i16
		case 0x2a: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SWL);
			return 0;
		}

		//SW Rt,Rs,i16
		case 0x2b: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SW);
			return 0;
		}

		//SDL Rt,Rs,i16
		case 0x2c: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SDL);
			return 0;
		}

		//SDR Rt,Rs,i16
		case 0x2d: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SDR);
			return 0;
		}

		//SWR Rt,Rs,i16
		case 0x2e: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SWR);
			return 0;
		}

		//CACHE op(offset),base
		case 0x2f: {
			mov32(reg(1), imm(instruction >> 16 & 31));
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::CACHE);
			return 0;
		}

		//LL Rt,Rs,i16
		case 0x30: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LL);
			return 0;
		}

		//LWC1 Ft,Rs,i16
		case 0x31: {
			mov32(reg(1), imm(Ftn));
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LWC1);
			return 0;
		}

		//LWC2
		case 0x32: {
			call(&N64Cpu::COP2INVALID);
			return 1;
		}

		//LWC3
		case 0x33: {
			call(&N64Cpu::COP3);
			return 1;
		}

		//LLD Rt,Rs,i16
		case 0x34: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LLD);
			return 0;
		}

		//LDC1 Ft,Rs,i16
		case 0x35: {
			mov32(reg(1), imm(Ftn));
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LDC1);
			return 0;
		}

		//LDC2
		case 0x36: {
			call(&N64Cpu::COP2INVALID);
			return 1;
		}

		//LD Rt,Rs,i16
		case 0x37: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::LD);
			return 0;
		}

		//SC Rt,Rs,i16
		case 0x38: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SC);
			return 0;
		}

		//SWC1 Ft,Rs,i16
		case 0x39: {
			mov32(reg(1), imm(Ftn));
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SWC1);
			return 0;
		}

		//SWC2
		case 0x3a: {
			call(&N64Cpu::COP2INVALID);
			return 1;
		}

		//SWC3
		case 0x3b: {
			call(&N64Cpu::COP3);
			return 1;
		}

		//SCD Rt,Rs,i16
		case 0x3c: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SCD);
			return 0;
		}

		//SDC1 Ft,Rs,i16
		case 0x3d: {
			mov32(reg(1), imm(Ftn));
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SDC1);
			return 0;
		}

		//SDC2
		case 0x3e: {
			call(&N64Cpu::COP2INVALID);
			return 1;
		}

		//SD Rt,Rs,i16
		case 0x3f: {
			lea(reg(1), Rt);
			lea(reg(2), Rs);
			mov32(reg(3), imm(i16));
			call(&N64Cpu::SD);
			return 0;
		}
	}

	return 0;
}

bool N64Cpu::Recompiler::EmitSPECIAL(u32 instruction)
{
	switch(instruction & 0x3f) {
		//SLL Rd,Rt,Sa
		case 0x00: {
			shl32(reg(0), mem(Rt32), imm(Sa));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//INVALID
		case 0x01: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//SRL Rd,Rt,Sa
		case 0x02: {
			lshr32(reg(0), mem(Rt32), imm(Sa));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//SRA Rd,Rt,Sa
		case 0x03: {
			ashr64(reg(0), mem(Rt), imm(Sa));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//SLLV Rd,Rt,Rs
		case 0x04: {
			mshl32(reg(0), mem(Rt32), mem(Rs32));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//INVALID
		case 0x05: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//SRLV Rd,Rt,RS
		case 0x06: {
			mlshr32(reg(0), mem(Rt32), mem(Rs32));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//SRAV Rd,Rt,Rs
		case 0x07: {
			and64(reg(1), mem(Rs), imm(31));
			ashr64(reg(0), mem(Rt), reg(1));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//JR Rs
		case 0x08: {
			lea(reg(1), Rs);
			call(&N64Cpu::JR);
			return 1;
		}

		//JALR Rd,Rs
		case 0x09: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			call(&N64Cpu::JALR);
			return 1;
		}

		//INVALID
		case 0xa:
		case 0xb: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//SYSCALL
		case 0x0c: {
			call(&N64Cpu::SYSCALL);
			return 1;
		}

		//BREAK
		case 0x0d: {
			call(&N64Cpu::BREAK);
			return 1;
		}

		//INVALID
		case 0x0e: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//SYNC
		case 0x0f: {
			call(&N64Cpu::SYNC);
			return 0;
		}

		//MFHI Rd
		case 0x10: {
			mov64(mem(Rd), mem(Hi));
			return 0;
		}

		//MTHI Rs
		case 0x11: {
			mov64(mem(Hi), mem(Rs));
			return 0;
		}

		//MFLO Rd
		case 0x12: {
			mov64(mem(Rd), mem(Lo));
			return 0;
		}

		//MTLO Rs
		case 0x13: {
			mov64(mem(Lo), mem(Rs));
			return 0;
		}

		//DSLLV Rd,Rt,Rs
		case 0x14: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			lea(reg(3), Rs);
			call(&N64Cpu::DSLLV);
			return 0;
		}

		//INVALID
		case 0x15: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//DSRLV Rd,Rt,Rs
		case 0x16: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			lea(reg(3), Rs);
			call(&N64Cpu::DSRLV);
			return 0;
		}

		//DSRAV Rd,Rt,Rs
		case 0x17: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			lea(reg(3), Rs);
			call(&N64Cpu::DSRAV);
			return 0;
		}

		//MULT Rs,Rt
		case 0x18: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::MULT);
			return 0;
		}

		//MULTU Rs,Rt
		case 0x19: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::MULTU);
			return 0;
		}

		//DIV Rs,Rt
		case 0x1a: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::DIV);
			return 0;
		}

		//DIVU Rs,Rt
		case 0x1b: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::DIVU);
			return 0;
		}

		//DMULT Rs,Rt
		case 0x1c: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::DMULT);
			return 0;
		}

		//DMULTU Rs,Rt
		case 0x1d: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::DMULTU);
			return 0;
		}

		//DDIV Rs,Rt
		case 0x1e: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::DDIV);
			return 0;
		}

		//DDIVU Rs,Rt
		case 0x1f: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::DDIVU);
			return 0;
		}

		//ADD Rd,Rs,Rt
		case 0x20: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			lea(reg(3), Rt);
			call(&N64Cpu::ADD);
			return 0;
		}

		//ADDU Rd,Rs,Rt
		case 0x21: {
			add32(reg(0), mem(Rs32), mem(Rt32));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//SUB Rd,Rs,Rt
		case 0x22: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			lea(reg(3), Rt);
			call(&N64Cpu::SUB);
			return 0;
		}

		//SUBU Rd,Rs,Rt
		case 0x23: {
			sub32(reg(0), mem(Rs32), mem(Rt32));
			mov64_s32(reg(0), reg(0));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//AND Rd,Rs,Rt
		case 0x24: {
			and64(mem(Rd), mem(Rs), mem(Rt));
			return 0;
		}

		//OR Rd,Rs,Rt
		case 0x25: {
			or64(mem(Rd), mem(Rs), mem(Rt));
			return 0;
		}

		//XOR Rd,Rs,Rt
		case 0x26: {
			xor64(mem(Rd), mem(Rs), mem(Rt));
			return 0;
		}

		//NOR Rd,Rs,Rt
		case 0x27: {
			or64(reg(0), mem(Rs), mem(Rt));
			xor64(reg(0), reg(0), imm(-1));
			mov64(mem(Rd), reg(0));
			return 0;
		}

		//INVALID
		case 0x28:
		case 0x29: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//SLT Rd,Rs,Rt
		case 0x2a: {
			cmp64(mem(Rs), mem(Rt), set_slt);
			mov64_f(mem(Rd), flag_slt);
			return 0;
		}

		//SLTU Rd,Rs,Rt
		case 0x2b: {
			cmp64(mem(Rs), mem(Rt), set_ult);
			mov64_f(mem(Rd), flag_ult);
			return 0;
		}

		//DADD Rd,Rs,Rt
		case 0x2c: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			lea(reg(3), Rt);
			call(&N64Cpu::DADD);
			return 0;
		}

		//DADDU Rd,Rs,Rt
		case 0x2d: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			lea(reg(3), Rt);
			call(&N64Cpu::DADDU);
			return 0;
		}

		//DSUB Rd,Rs,Rt
		case 0x2e: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			lea(reg(3), Rt);
			call(&N64Cpu::DSUB);
			return 0;
		}

		//DSUBU Rd,Rs,Rt
		case 0x2f: {
			lea(reg(1), Rd);
			lea(reg(2), Rs);
			lea(reg(3), Rt);
			call(&N64Cpu::DSUBU);
			return 0;
		}

		//TGE Rs,Rt
		case 0x30: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::TGE);
			return 0;
		}

		//TGEU Rs,Rt
		case 0x31: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::TGEU);
			return 0;
		}

		//TLT Rs,Rt
		case 0x32: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::TLT);
			return 0;
		}

		//TLTU Rs,Rt
		case 0x33: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::TLTU);
			return 0;
		}

		//TEQ Rs,Rt
		case 0x34: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::TEQ);
			return 0;
		}

		//INVALID
		case 0x35: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//TNE Rs,Rt
		case 0x36: {
			lea(reg(1), Rs);
			lea(reg(2), Rt);
			call(&N64Cpu::TNE);
			return 0;
		}

		//INVALID
		case 0x37: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//DSLL Rd,Rt,Sa
		case 0x38: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			mov32(reg(3), imm(Sa));
			call(&N64Cpu::DSLL);
			return 0;
		}

		//INVALID
		case 0x39: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//DSRL Rd,Rt,Sa
		case 0x3a: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			mov32(reg(3), imm(Sa));
			call(&N64Cpu::DSRL);
			return 0;
		}

		//DSRA Rd,Rt,Sa
		case 0x3b: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			mov32(reg(3), imm(Sa));
			call(&N64Cpu::DSRA);
			return 0;
		}

		//DSLL32 Rd,Rt,Sa
		case 0x3c: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			mov32(reg(3), imm(Sa + 32));
			call(&N64Cpu::DSLL);
			return 0;
		}

		//INVALID
		case 0x3d: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//DSRL32 Rd,Rt,Sa
		case 0x3e: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			mov32(reg(3), imm(Sa + 32));
			call(&N64Cpu::DSRL);
			return 0;
		}

		//DSRA32 Rd,Rt,Sa
		case 0x3f: {
			lea(reg(1), Rd);
			lea(reg(2), Rt);
			mov32(reg(3), imm(Sa + 32));
			call(&N64Cpu::DSRA);
			return 0;
		}
	}

	return 0;
}

bool N64Cpu::Recompiler::EmitREGIMM(u32 instruction)
{
	switch(instruction >> 16 & 0x1f) {
		//BLTZ Rs,i16
		case 0x00: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BLTZ);
			return 0;
		}

		//BGEZ Rs,i16
		case 0x01: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BGEZ);
			return 0;
		}

		//BLTZL Rs,i16
		case 0x02: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BLTZL);
			return 0;
		}

		//BGEZL Rs,i16
		case 0x03: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BGEZL);
			return 0;
		}

		//INVALID
		case 0x4:
		case 0x5:
		case 0x6:
		case 0x7: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//TGEI Rs,i16
		case 0x08: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::TGEI);
			return 0;
		}

		//TGEIU Rs,i16
		case 0x09: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::TGEIU);
			return 0;
		}

		//TLTI Rs,i16
		case 0x0a: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::TLTI);
			return 0;
		}

		//TLTIU Rs,i16
		case 0x0b: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::TLTIU);
			return 0;
		}

		//TEQI Rs,i16
		case 0x0c: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::TEQI);
			return 0;
		}

		//INVALID
		case 0x0d: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//TNEI Rs,i16
		case 0x0e: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::TNEI);
			return 0;
		}

		//INVALID
		case 0x0f: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//BLTZAL Rs,i16
		case 0x10: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BLTZAL);
			return 0;
		}

		//BGEZAL Rs,i16
		case 0x11: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BGEZAL);
			return 0;
		}

		//BLTZALL Rs,i16
		case 0x12: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BLTZALL);
			return 0;
		}

		//BGEZALL Rs,i16
		case 0x13: {
			lea(reg(1), Rs);
			mov32(reg(2), imm(i16));
			call(&N64Cpu::BGEZALL);
			return 0;
		}

		//INVALID
		case 0x14:
		case 0x15:
		case 0x16:
		case 0x17:
		case 0x18:
		case 0x19:
		case 0x1a:
		case 0x1b:
		case 0x1c:
		case 0x1d:
		case 0x1e:
		case 0x1f: {
			call(&N64Cpu::INVALID);
			return 1;
		}
	}

	return 0;
}

bool N64Cpu::Recompiler::EmitSCC(u32 instruction)
{
	switch(instruction >> 21 & 0x1f) {
		//MFC0 Rt,Rd
		case 0x00: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::MFC0);
			return 0;
		}

		//DMFC0 Rt,Rd
		case 0x01: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::DMFC0);
			return 0;
		}

		//INVALID
		case 0x2:
		case 0x3: {
			call(&N64Cpu::INVALID);
			return 1;
		}

		//MTC0 Rt,Rd
		case 0x04: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::MTC0);
			return 0;
		}

		//DMTC0 Rt,Rd
		case 0x05: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::DMTC0);
			return 0;
		}

		//INVALID
		case 0x6:
		case 0x7:
		case 0x8:
		case 0x9:
		case 0xa:
		case 0xb:
		case 0xc:
		case 0xd:
		case 0xe:
		case 0xf: {
			call(&N64Cpu::INVALID);
			return 1;
		}
	}

	switch(instruction & 0x3f) {
		//TLBR
		case 0x01: {
			call(&N64Cpu::TLBR);
			return 0;
		}

		//TLBWI
		case 0x02: {
			call(&N64Cpu::TLBWI);
			return 0;
		}

		//TLBWR
		case 0x06: {
			call(&N64Cpu::TLBWR);
			return 0;
		}

		//TLBP
		case 0x08: {
			call(&N64Cpu::TLBP);
			return 0;
		}

		//ERET
		case 0x18: {
			call(&N64Cpu::ERET);
			return 1;
		}
	}

	return 0;
}

bool N64Cpu::Recompiler::EmitFPU(u32 instruction)
{
	switch(instruction >> 21 & 0x1f) {
		//MFC1 Rt,Fs
		case 0x00: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Fsn));
			call(&N64Cpu::MFC1);
			return 0;
		}

		//DMFC1 Rt,Fs
		case 0x01: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Fsn));
			call(&N64Cpu::DMFC1);
			return 0;
		}

		//CFC1 Rt,Rd
		case 0x02: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::CFC1);
			return 0;
		}

		//DCFC1 Rt,Rd
		case 0x03: {
			call(&N64Cpu::COP1UNIMPLEMENTED);
			return 1;
		}

		//MTC1 Rt,Fs
		case 0x04: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Fsn));
			call(&N64Cpu::MTC1);
			return 0;
		}

		//DMTC1 Rt,Fs
		case 0x05: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Fsn));
			call(&N64Cpu::DMTC1);
			return 0;
		}

		//CTC1 Rt,Rd
		case 0x06: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::CTC1);
			return 0;
		}

		//DCTC1 Rt,Rd
		case 0x07: {
			call(&N64Cpu::COP1UNIMPLEMENTED);
			return 1;
		}

		//BC1 offset
		case 0x08: {
			mov32(reg(1), imm(instruction >> 16 & 1));
			mov32(reg(2), imm(instruction >> 17 & 1));
			mov32(reg(3), imm(i16));
			call(&N64Cpu::BC1);
			return 1;
		}

		//INVALID
		case 0x9:
		case 0xa:
		case 0xb:
		case 0xc:
		case 0xd:
		case 0xe:
		case 0xf: {
			call(&N64Cpu::INVALID);
			return 1;
		}
	}

	if((instruction >> 21 & 31) == 16) {
		switch(instruction & 0x3f) {
			//FADD.S Fd,Fs,Ft
			case 0x00: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FADD_S);
				return 0;
			}

			//FSUB.S Fd,Fs,Ft
			case 0x01: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FSUB_S);
				return 0;
			}

			//FMUL.S Fd,Fs,Ft
			case 0x02: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FMUL_S);
				return 0;
			}

			//FDIV.S Fd,Fs,Ft
			case 0x03: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FDIV_S);
				return 0;
			}

			//FSQRT.S Fd,Fs
			case 0x04: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FSQRT_S);
				return 0;
			}

			//FABS.S Fd,Fs
			case 0x05: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FABS_S);
				return 0;
			}

			//FMOV.S Fd,Fs
			case 0x06: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FMOV_S);
				return 0;
			}

			//FNEG.S Fd,Fs
			case 0x07: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FNEG_S);
				return 0;
			}

			//FROUND.L.S Fd,Fs
			case 0x08: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FROUND_L_S);
				return 0;
			}

			//FTRUNC.L.S Fd,Fs
			case 0x09: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FTRUNC_L_S);
				return 0;
			}

			//FCEIL.L.S Fd,Fs
			case 0x0a: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCEIL_L_S);
				return 0;
			}

			//FFLOOR.L.S Fd,Fs
			case 0x0b: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FFLOOR_L_S);
				return 0;
			}

			//FROUND.W.S Fd,Fs
			case 0x0c: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FROUND_W_S);
				return 0;
			}

			//FTRUNC.W.S Fd,Fs
			case 0x0d: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FTRUNC_W_S);
				return 0;
			}

			//FCEIL.W.S Fd,Fs
			case 0x0e: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCEIL_W_S);
				return 0;
			}

			//FFLOOR.W.S Fd,Fs
			case 0x0f: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FFLOOR_W_S);
				return 0;
			}

			//FCVT.S.S Fd,Fs
			case 0x20: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_S_S);
				return 0;
			}

			//FCVT.D.S Fd,Fs
			case 0x21: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_D_S);
				return 0;
			}

			//FCVT.W.S Fd,Fs
			case 0x24: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_W_S);
				return 0;
			}

			//FCVT.L.S Fd,Fs
			case 0x25: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_L_S);
				return 0;
			}

			//FC.F.S Fs,Ft
			case 0x30: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_F_S);
				return 0;
			}

			//FC.UN.S Fs,Ft
			case 0x31: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_UN_S);
				return 0;
			}

			//FC.EQ.S Fs,Ft
			case 0x32: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_EQ_S);
				return 0;
			}

			//FC.UEQ.S Fs,Ft
			case 0x33: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_UEQ_S);
				return 0;
			}

			//FC.OLT.S Fs,Ft
			case 0x34: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_OLT_S);
				return 0;
			}

			//FC.ULT.S Fs,Ft
			case 0x35: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_ULT_S);
				return 0;
			}

			//FC.OLE.S Fs,Ft
			case 0x36: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_OLE_S);
				return 0;
			}

			//FC.ULE.S Fs,Ft
			case 0x37: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_ULE_S);
				return 0;
			}

			//FC.SF.S Fs,Ft
			case 0x38: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_SF_S);
				return 0;
			}

			//FC.NGLE.S Fs,Ft
			case 0x39: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGLE_S);
				return 0;
			}

			//FC.SEQ.S Fs,Ft
			case 0x3a: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_SEQ_S);
				return 0;
			}

			//FC.NGL.S Fs,Ft
			case 0x3b: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGL_S);
				return 0;
			}

			//FC.LT.S Fs,Ft
			case 0x3c: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_LT_S);
				return 0;
			}

			//FC.NGE.S Fs,Ft
			case 0x3d: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGE_S);
				return 0;
			}

			//FC.LE.S Fs,Ft
			case 0x3e: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_LE_S);
				return 0;
			}

			//FC.NGT.S Fs,Ft
			case 0x3f: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGT_S);
				return 0;
			}
		}
	}

	if((instruction >> 21 & 31) == 17) {
		switch(instruction & 0x3f) {
			//FADD.D Fd,Fs,Ft
			case 0x00: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FADD_D);
				return 0;
			}

			//FSUB.D Fd,Fs,Ft
			case 0x01: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FSUB_D);
				return 0;
			}

			//FMUL.D Fd,Fs,Ft
			case 0x02: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FMUL_D);
				return 0;
			}

			//FDIV.D Fd,Fs,Ft
			case 0x03: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				mov32(reg(3), imm(Ftn));
				call(&N64Cpu::FDIV_D);
				return 0;
			}

			//FSQRT.D Fd,Fs
			case 0x04: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FSQRT_D);
				return 0;
			}

			//FABS.D Fd,Fs
			case 0x05: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FABS_D);
				return 0;
			}

			//FMOV.D Fd,Fs
			case 0x06: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FMOV_D);
				return 0;
			}

			//FNEG.D Fd,Fs
			case 0x07: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FNEG_D);
				return 0;
			}

			//FROUND.L.D Fd,Fs
			case 0x08: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FROUND_L_D);
				return 0;
			}

			//FTRUNC.L.D Fd,Fs
			case 0x09: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FTRUNC_L_D);
				return 0;
			}

			//FCEIL.L.D Fd,Fs
			case 0x0a: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCEIL_L_D);
				return 0;
			}

			//FFLOOR.L.D Fd,Fs
			case 0x0b: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FFLOOR_L_D);
				return 0;
			}

			//FROUND.W.D Fd,Fs
			case 0x0c: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FROUND_W_D);
				return 0;
			}

			//FTRUNC.W.D Fd,Fs
			case 0x0d: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FTRUNC_W_D);
				return 0;
			}

			//FCEIL.W.D Fd,Fs
			case 0x0e: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCEIL_W_D);
				return 0;
			}

			//FFLOOR.W.D Fd,Fs
			case 0x0f: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FFLOOR_W_D);
				return 0;
			}

			//FCVT.S.D Fd,Fs
			case 0x20: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_S_D);
				return 0;
			}

			//FCVT.D.D Fd,Fs
			case 0x21: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_D_D);
				return 0;
			}

			//FCVT.W.D Fd,Fs
			case 0x24: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_W_D);
				return 0;
			}

			//FCVT.L.D Fd,Fs
			case 0x25: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_L_D);
				return 0;
			}

			//FC.F.D Fs,Ft
			case 0x30: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_F_D);
				return 0;
			}

			//FC.UN.D Fs,Ft
			case 0x31: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_UN_D);
				return 0;
			}

			//FC.EQ.D Fs,Ft
			case 0x32: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_EQ_D);
				return 0;
			}

			//FC.UEQ.D Fs,Ft
			case 0x33: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_UEQ_D);
				return 0;
			}

			//FC.OLT.D Fs,Ft
			case 0x34: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_OLT_D);
				return 0;
			}

			//FC.ULT.D Fs,Ft
			case 0x35: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_ULT_D);
				return 0;
			}

			//FC.OLE.D Fs,Ft
			case 0x36: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_OLE_D);
				return 0;
			}

			//FC.ULE.D Fs,Ft
			case 0x37: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_ULE_D);
				return 0;
			}

			//FC.SF.D Fs,Ft
			case 0x38: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_SF_D);
				return 0;
			}

			//FC.NGLE.D Fs,Ft
			case 0x39: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGLE_D);
				return 0;
			}

			//FC.SEQ.D Fs,Ft
			case 0x3a: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_SEQ_D);
				return 0;
			}

			//FC.NGL.D Fs,Ft
			case 0x3b: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGL_D);
				return 0;
			}

			//FC.LT.D Fs,Ft
			case 0x3c: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_LT_D);
				return 0;
			}

			//FC.NGE.D Fs,Ft
			case 0x3d: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGE_D);
				return 0;
			}

			//FC.LE.D Fs,Ft
			case 0x3e: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_LE_D);
				return 0;
			}

			//FC.NGT.D Fs,Ft
			case 0x3f: {
				mov32(reg(1), imm(Fsn));
				mov32(reg(2), imm(Ftn));
				call(&N64Cpu::FC_NGT_D);
				return 0;
			}
		}
	}

	if((instruction >> 21 & 31) == 20) {
		switch(instruction & 0x3f) {
			case 0x8:
			case 0x9:
			case 0xa:
			case 0xb:
			case 0xc:
			case 0xd:
			case 0xe:
			case 0xf: {
				call(&N64Cpu::COP1UNIMPLEMENTED);
				return 1;
			}

			case 0x24:
			case 0x25: {
				call(&N64Cpu::COP1UNIMPLEMENTED);
				return 1;
			}

			//FCVT.S.W Fd,Fs
			case 0x20: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_S_W);
				return 0;
			}

			//FCVT.D.W Fd,Fs
			case 0x21: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_D_W);
				return 0;
			}
		}
	}

	if((instruction >> 21 & 31) == 21) {
		switch(instruction & 0x3f) {
			case 0x8:
			case 0x9:
			case 0xa:
			case 0xb:
			case 0xc:
			case 0xd:
			case 0xe:
			case 0xf: {
				call(&N64Cpu::COP1UNIMPLEMENTED);
				return 1;
			}
			case 0x24:
			case 0x25: {
				call(&N64Cpu::COP1UNIMPLEMENTED);
				return 1;
			}

			//FCVT.S.L
			case 0x20: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_S_L);
				return 0;
			}

			//FCVT.D.L
			case 0x21: {
				mov32(reg(1), imm(Fdn));
				mov32(reg(2), imm(Fsn));
				call(&N64Cpu::FCVT_D_L);
				return 0;
			}
		}
	}

	return 0;
}

bool N64Cpu::Recompiler::EmitCOP2(u32 instruction)
{
	switch(instruction >> 21 & 0x1f) {
		//MFC2 Rt,Rd
		case 0x00: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::MFC2);
			return 0;
		}

		//DMFC2 Rt,Rd
		case 0x01: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::DMFC2);
			return 0;
		}

		//CFC2 Rt,Rd
		case 0x02: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::CFC2);
			return 0;
		}

		//INVALID
		case 0x03: {
			call(&N64Cpu::COP2INVALID);
			return 1;
		}

		//MTC0 Rt,Rd
		case 0x04: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::MTC2);
			return 0;
		}

		//DMTC2 Rt,Rd
		case 0x05: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::DMTC2);
			return 0;
		}

		//CTC2 Rt,Rd
		case 0x06: {
			lea(reg(1), Rt);
			mov32(reg(2), imm(Rdn));
			call(&N64Cpu::CTC2);
			return 0;
		}

		//INVALID
		case 0x7:
		case 0x8:
		case 0x9:
		case 0xa:
		case 0xb:
		case 0xc:
		case 0xd:
		case 0xe:
		case 0xf: {
			call(&N64Cpu::COP2INVALID);
			return 1;
		}
	}
	return 0;
}

#undef Sa
#undef Rdn
#undef Rtn
#undef Rsn
#undef Fdn
#undef Fsn
#undef Ftn
#undef IpuBase
#undef IpuReg
#undef Rd
#undef Rt
#undef Rt32
#undef Rs
#undef Rs32
#undef Lo
#undef Hi
#undef FpuBase
#undef FpuReg
#undef Fd
#undef Fs
#undef Ft
#undef i16
#undef Immediate16
#undef Immediate26
