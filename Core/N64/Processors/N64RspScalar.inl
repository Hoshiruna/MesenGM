// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#define PC ipu.pc
#define RA ipu.r[31]

void N64Rsp::ADDIU(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = s32(rs.u32 + imm);
}

void N64Rsp::ADDU(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = s32(rs.u32 + rt.u32);
}

void N64Rsp::AND(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = rs.u32 & rt.u32;
}

void N64Rsp::ANDI(r32& rt, cr32& rs, u16 imm)
{
	rt.u32 = rs.u32 & imm;
}

void N64Rsp::BEQ(cr32& rs, cr32& rt, s16 imm)
{
	if(rs.u32 == rt.u32) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
}

void N64Rsp::BGEZ(cr32& rs, s16 imm)
{
	if(rs.s32 >= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
}

void N64Rsp::BGEZAL(cr32& rs, s16 imm)
{
	if(rs.s32 >= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
	RA.u32 = Register<12>(PC + 8);
}

void N64Rsp::BGTZ(cr32& rs, s16 imm)
{
	if(rs.s32 > 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
}

void N64Rsp::BLEZ(cr32& rs, s16 imm)
{
	if(rs.s32 <= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
}

void N64Rsp::BLTZ(cr32& rs, s16 imm)
{
	if(rs.s32 < 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
}

void N64Rsp::BLTZAL(cr32& rs, s16 imm)
{
	if(rs.s32 < 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
	RA.u32 = Register<12>(PC + 8);
}

void N64Rsp::BNE(cr32& rs, cr32& rt, s16 imm)
{
	if(rs.u32 != rt.u32) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	}
}

void N64Rsp::BREAK()
{
	status.halted = 1;
	status.broken = 1;
	if(status.interruptOnBreak) {
		machine.Bus.Interrupts.Raise(N64InterruptController::Source::SP);
		machine.Processors.SetRcpInterrupt(machine.Bus.Interrupts.IsAsserted());
	}
}

void N64Rsp::J(u32 imm)
{
	branch.take(int64_t(imm) * 4);
}

void N64Rsp::JAL(u32 imm)
{
	RA.u32 = Register<12>(PC + 8);
	branch.take(int64_t(imm) * 4);
}

void N64Rsp::JALR(r32& rd, cr32& rs)
{
	branch.take(rs.u32);
	rd.u32 = Register<12>(PC + 8);
}

void N64Rsp::JR(cr32& rs)
{
	branch.take(rs.u32);
}

void N64Rsp::LB(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = s8(dmem.Read<Byte>(rs.u32 + imm));
}

void N64Rsp::LBU(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = u8(dmem.Read<Byte>(rs.u32 + imm));
}

void N64Rsp::LH(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = s16(dmem.ReadUnaligned<Half>(rs.u32 + imm));
}

void N64Rsp::LHU(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = u16(dmem.ReadUnaligned<Half>(rs.u32 + imm));
}

void N64Rsp::LUI(r32& rt, u16 imm)
{
	rt.u32 = s32(imm << 16);
}

void N64Rsp::LW(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = dmem.ReadUnaligned<Word>(rs.u32 + imm);
}

void N64Rsp::LWU(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = dmem.ReadUnaligned<Word>(rs.u32 + imm);
}

void N64Rsp::NOR(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = ~(rs.u32 | rt.u32);
}

void N64Rsp::OR(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = rs.u32 | rt.u32;
}

void N64Rsp::ORI(r32& rt, cr32& rs, u16 imm)
{
	rt.u32 = rs.u32 | imm;
}

void N64Rsp::SB(cr32& rt, cr32& rs, s16 imm)
{
	dmem.Write<Byte>(rs.u32 + imm, rt.u32);
}

void N64Rsp::SH(cr32& rt, cr32& rs, s16 imm)
{
	dmem.WriteUnaligned<Half>(rs.u32 + imm, rt.u32);
}

void N64Rsp::SLL(r32& rd, cr32& rt, u8 sa)
{
	rd.u32 = s32(rt.u32 << sa);
}

void N64Rsp::SLLV(r32& rd, cr32& rt, cr32& rs)
{
	rd.u32 = s32(rt.u32 << (rs.u32 & 31));
}

void N64Rsp::SLT(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = rs.s32 < rt.s32;
}

void N64Rsp::SLTI(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = rs.s32 < imm;
}

void N64Rsp::SLTIU(r32& rt, cr32& rs, s16 imm)
{
	rt.u32 = rs.u32 < uint32_t(imm);
}

void N64Rsp::SLTU(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = rs.u32 < rt.u32;
}

void N64Rsp::SRA(r32& rd, cr32& rt, u8 sa)
{
	rd.u32 = rt.s32 >> sa;
}

void N64Rsp::SRAV(r32& rd, cr32& rt, cr32& rs)
{
	rd.u32 = rt.s32 >> (rs.u32 & 31);
}

void N64Rsp::SRL(r32& rd, cr32& rt, u8 sa)
{
	rd.u32 = s32(rt.u32 >> sa);
}

void N64Rsp::SRLV(r32& rd, cr32& rt, cr32& rs)
{
	rd.u32 = s32(rt.u32 >> (rs.u32 & 31));
}

void N64Rsp::SUBU(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = s32(rs.u32 - rt.u32);
}

void N64Rsp::SW(cr32& rt, cr32& rs, s16 imm)
{
	dmem.WriteUnaligned<Word>(rs.u32 + imm, rt.u32);
}

void N64Rsp::XOR(r32& rd, cr32& rs, cr32& rt)
{
	rd.u32 = rs.u32 ^ rt.u32;
}

void N64Rsp::XORI(r32& rt, cr32& rs, u16 imm)
{
	rt.u32 = rs.u32 ^ imm;
}

#undef PC
#undef RA
