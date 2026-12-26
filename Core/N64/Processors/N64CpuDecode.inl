// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#define OP pipeline.instruction
#define RD ipu.r[RDn]
#define RT ipu.r[RTn]
#define RS ipu.r[RSn]

#define SA     (OP >>  6 & 31)
#define RDn    (OP >> 11 & 31)
#define RTn    (OP >> 16 & 31)
#define RSn    (OP >> 21 & 31)
#define FD     (OP >>  6 & 31)
#define FS     (OP >> 11 & 31)
#define FT     (OP >> 16 & 31)
#define IMMi16 s16(OP)
#define IMMu16 u16(OP)
#define IMMu26 (OP & 0x03ff'ffff)

void N64Cpu::DecodeEXECUTE()
{
	switch(OP >> 26) {
		case 0x00: return DecodeSPECIAL();
		case 0x01: return DecodeREGIMM();
		case 0x02: return J(IMMu26);
		case 0x03: return JAL(IMMu26);
		case 0x04: return BEQ(RS, RT, IMMi16);
		case 0x05: return BNE(RS, RT, IMMi16);
		case 0x06: return BLEZ(RS, IMMi16);
		case 0x07: return BGTZ(RS, IMMi16);
		case 0x08: return ADDI(RT, RS, IMMi16);
		case 0x09: return ADDIU(RT, RS, IMMi16);
		case 0x0a: return SLTI(RT, RS, IMMi16);
		case 0x0b: return SLTIU(RT, RS, IMMi16);
		case 0x0c: return ANDI(RT, RS, IMMu16);
		case 0x0d: return ORI(RT, RS, IMMu16);
		case 0x0e: return XORI(RT, RS, IMMu16);
		case 0x0f: return LUI(RT, IMMu16);
		case 0x10: return DecodeSCC();
		case 0x11: return DecodeFPU();
		case 0x12: return DecodeCOP2();
		case 0x13: return COP3();
		case 0x14: return BEQL(RS, RT, IMMi16);
		case 0x15: return BNEL(RS, RT, IMMi16);
		case 0x16: return BLEZL(RS, IMMi16);
		case 0x17: return BGTZL(RS, IMMi16);
		case 0x18: return DADDI(RT, RS, IMMi16);
		case 0x19: return DADDIU(RT, RS, IMMi16);
		case 0x1a: return LDL(RT, RS, IMMi16);
		case 0x1b: return LDR(RT, RS, IMMi16);
		case 0x1c: return INVALID();
		case 0x1d: return INVALID();
		case 0x1e: return INVALID();
		case 0x1f: return INVALID();
		case 0x20: return LB(RT, RS, IMMi16);
		case 0x21: return LH(RT, RS, IMMi16);
		case 0x22: return LWL(RT, RS, IMMi16);
		case 0x23: return LW(RT, RS, IMMi16);
		case 0x24: return LBU(RT, RS, IMMi16);
		case 0x25: return LHU(RT, RS, IMMi16);
		case 0x26: return LWR(RT, RS, IMMi16);
		case 0x27: return LWU(RT, RS, IMMi16);
		case 0x28: return SB(RT, RS, IMMi16);
		case 0x29: return SH(RT, RS, IMMi16);
		case 0x2a: return SWL(RT, RS, IMMi16);
		case 0x2b: return SW(RT, RS, IMMi16);
		case 0x2c: return SDL(RT, RS, IMMi16);
		case 0x2d: return SDR(RT, RS, IMMi16);
		case 0x2e: return SWR(RT, RS, IMMi16);
		case 0x2f: return CACHE(OP >> 16 & 31, RS, IMMi16);
		case 0x30: return LL(RT, RS, IMMi16);
		case 0x31: return LWC1(FT, RS, IMMi16);
		case 0x32: return DecodeCOP2(); //LWC2
		case 0x33: return COP3(); //LWC3
		case 0x34: return LLD(RT, RS, IMMi16);
		case 0x35: return LDC1(FT, RS, IMMi16);
		case 0x36: return DecodeCOP2(); //LDC2
		case 0x37: return LD(RT, RS, IMMi16);
		case 0x38: return SC(RT, RS, IMMi16);
		case 0x39: return SWC1(FT, RS, IMMi16);
		case 0x3a: return DecodeCOP2(); //SWC2
		case 0x3b: return COP3(); //SWC3
		case 0x3c: return SCD(RT, RS, IMMi16);
		case 0x3d: return SDC1(FT, RS, IMMi16);
		case 0x3e: return DecodeCOP2(); //SDC2
		case 0x3f: return SD(RT, RS, IMMi16);
	}
}

void N64Cpu::DecodeSPECIAL()
{
	switch(OP & 0x3f) {
		case 0x00: return SLL(RD, RT, SA);
		case 0x01: return INVALID();
		case 0x02: return SRL(RD, RT, SA);
		case 0x03: return SRA(RD, RT, SA);
		case 0x04: return SLLV(RD, RT, RS);
		case 0x05: return INVALID();
		case 0x06: return SRLV(RD, RT, RS);
		case 0x07: return SRAV(RD, RT, RS);
		case 0x08: return JR(RS);
		case 0x09: return JALR(RD, RS);
		case 0x0a: return INVALID();
		case 0x0b: return INVALID();
		case 0x0c: return SYSCALL();
		case 0x0d: return BREAK();
		case 0x0e: return INVALID();
		case 0x0f: return SYNC();
		case 0x10: return MFHI(RD);
		case 0x11: return MTHI(RS);
		case 0x12: return MFLO(RD);
		case 0x13: return MTLO(RS);
		case 0x14: return DSLLV(RD, RT, RS);
		case 0x15: return INVALID();
		case 0x16: return DSRLV(RD, RT, RS);
		case 0x17: return DSRAV(RD, RT, RS);
		case 0x18: return MULT(RS, RT);
		case 0x19: return MULTU(RS, RT);
		case 0x1a: return DIV(RS, RT);
		case 0x1b: return DIVU(RS, RT);
		case 0x1c: return DMULT(RS, RT);
		case 0x1d: return DMULTU(RS, RT);
		case 0x1e: return DDIV(RS, RT);
		case 0x1f: return DDIVU(RS, RT);
		case 0x20: return ADD(RD, RS, RT);
		case 0x21: return ADDU(RD, RS, RT);
		case 0x22: return SUB(RD, RS, RT);
		case 0x23: return SUBU(RD, RS, RT);
		case 0x24: return AND(RD, RS, RT);
		case 0x25: return OR(RD, RS, RT);
		case 0x26: return XOR(RD, RS, RT);
		case 0x27: return NOR(RD, RS, RT);
		case 0x28: return INVALID();
		case 0x29: return INVALID();
		case 0x2a: return SLT(RD, RS, RT);
		case 0x2b: return SLTU(RD, RS, RT);
		case 0x2c: return DADD(RD, RS, RT);
		case 0x2d: return DADDU(RD, RS, RT);
		case 0x2e: return DSUB(RD, RS, RT);
		case 0x2f: return DSUBU(RD, RS, RT);
		case 0x30: return TGE(RS, RT);
		case 0x31: return TGEU(RS, RT);
		case 0x32: return TLT(RS, RT);
		case 0x33: return TLTU(RS, RT);
		case 0x34: return TEQ(RS, RT);
		case 0x35: return INVALID();
		case 0x36: return TNE(RS, RT);
		case 0x37: return INVALID();
		case 0x38: return DSLL(RD, RT, SA);
		case 0x39: return INVALID();
		case 0x3a: return DSRL(RD, RT, SA);
		case 0x3b: return DSRA(RD, RT, SA);
		case 0x3c: return DSLL(RD, RT, SA + 32);
		case 0x3d: return INVALID();
		case 0x3e: return DSRL(RD, RT, SA + 32);
		case 0x3f: return DSRA(RD, RT, SA + 32);
	}
}

void N64Cpu::DecodeREGIMM()
{
	switch(OP >> 16 & 0x1f) {
		case 0x00: return BLTZ(RS, IMMi16);
		case 0x01: return BGEZ(RS, IMMi16);
		case 0x02: return BLTZL(RS, IMMi16);
		case 0x03: return BGEZL(RS, IMMi16);
		case 0x04: return INVALID();
		case 0x05: return INVALID();
		case 0x06: return INVALID();
		case 0x07: return INVALID();
		case 0x08: return TGEI(RS, IMMi16);
		case 0x09: return TGEIU(RS, IMMi16);
		case 0x0a: return TLTI(RS, IMMi16);
		case 0x0b: return TLTIU(RS, IMMi16);
		case 0x0c: return TEQI(RS, IMMi16);
		case 0x0d: return INVALID();
		case 0x0e: return TNEI(RS, IMMi16);
		case 0x0f: return INVALID();
		case 0x10: return BLTZAL(RS, IMMi16);
		case 0x11: return BGEZAL(RS, IMMi16);
		case 0x12: return BLTZALL(RS, IMMi16);
		case 0x13: return BGEZALL(RS, IMMi16);
		case 0x14: return INVALID();
		case 0x15: return INVALID();
		case 0x16: return INVALID();
		case 0x17: return INVALID();
		case 0x18: return INVALID();
		case 0x19: return INVALID();
		case 0x1a: return INVALID();
		case 0x1b: return INVALID();
		case 0x1c: return INVALID();
		case 0x1d: return INVALID();
		case 0x1e: return INVALID();
		case 0x1f: return INVALID();
	}
}

void N64Cpu::DecodeSCC()
{
	switch(OP >> 21 & 0x1f) {
		case 0x00: return MFC0(RT, RDn);
		case 0x01: return DMFC0(RT, RDn);
		case 0x02: return INVALID(); //CFC0
		case 0x03: return INVALID();
		case 0x04: return MTC0(RT, RDn);
		case 0x05: return DMTC0(RT, RDn);
		case 0x06: return INVALID(); //CTC0
		case 0x07: return INVALID();
		case 0x08: return INVALID(); //BC0
		case 0x09: return INVALID();
		case 0x0a: return INVALID();
		case 0x0b: return INVALID();
		case 0x0c: return INVALID();
		case 0x0d: return INVALID();
		case 0x0e: return INVALID();
		case 0x0f: return INVALID();
	}

	switch(OP & 0x3f) {
		case 0x01: return TLBR();
		case 0x02: return TLBWI();
		case 0x06: return TLBWR();
		case 0x08: return TLBP();
		case 0x18: return ERET();
	}

	//undefined instructions do not throw a reserved instruction exception
}

void N64Cpu::DecodeFPU()
{
	switch(OP >> 21 & 0x1f) {
		case 0x00: return MFC1(RT, FS);
		case 0x01: return DMFC1(RT, FS);
		case 0x02: return CFC1(RT, RDn);
		case 0x03: return DCFC1(RT, RDn);
		case 0x04: return MTC1(RT, FS);
		case 0x05: return DMTC1(RT, FS);
		case 0x06: return CTC1(RT, RDn);
		case 0x07: return DCTC1(RT, RDn);
		case 0x08: return BC1(OP >> 16 & 1, OP >> 17 & 1, IMMi16);
		case 0x09: return INVALID();
		case 0x0a: return INVALID();
		case 0x0b: return INVALID();
		case 0x0c: return INVALID();
		case 0x0d: return INVALID();
		case 0x0e: return INVALID();
		case 0x0f: return INVALID();
	}

	if((OP >> 21 & 31) == 16) {
		switch(OP & 0x3f) {
			case 0x00: return FADD_S(FD, FS, FT);
			case 0x01: return FSUB_S(FD, FS, FT);
			case 0x02: return FMUL_S(FD, FS, FT);
			case 0x03: return FDIV_S(FD, FS, FT);
			case 0x04: return FSQRT_S(FD, FS);
			case 0x05: return FABS_S(FD, FS);
			case 0x06: return FMOV_S(FD, FS);
			case 0x07: return FNEG_S(FD, FS);
			case 0x08: return FROUND_L_S(FD, FS);
			case 0x09: return FTRUNC_L_S(FD, FS);
			case 0x0a: return FCEIL_L_S(FD, FS);
			case 0x0b: return FFLOOR_L_S(FD, FS);
			case 0x0c: return FROUND_W_S(FD, FS);
			case 0x0d: return FTRUNC_W_S(FD, FS);
			case 0x0e: return FCEIL_W_S(FD, FS);
			case 0x0f: return FFLOOR_W_S(FD, FS);
			case 0x20: return FCVT_S_S(FD, FS);
			case 0x21: return FCVT_D_S(FD, FS);
			case 0x24: return FCVT_W_S(FD, FS);
			case 0x25: return FCVT_L_S(FD, FS);
			case 0x30: return FC_F_S(FS, FT);
			case 0x31: return FC_UN_S(FS, FT);
			case 0x32: return FC_EQ_S(FS, FT);
			case 0x33: return FC_UEQ_S(FS, FT);
			case 0x34: return FC_OLT_S(FS, FT);
			case 0x35: return FC_ULT_S(FS, FT);
			case 0x36: return FC_OLE_S(FS, FT);
			case 0x37: return FC_ULE_S(FS, FT);
			case 0x38: return FC_SF_S(FS, FT);
			case 0x39: return FC_NGLE_S(FS, FT);
			case 0x3a: return FC_SEQ_S(FS, FT);
			case 0x3b: return FC_NGL_S(FS, FT);
			case 0x3c: return FC_LT_S(FS, FT);
			case 0x3d: return FC_NGE_S(FS, FT);
			case 0x3e: return FC_LE_S(FS, FT);
			case 0x3f: return FC_NGT_S(FS, FT);
		}
	}

	if((OP >> 21 & 31) == 17) {
		switch(OP & 0x3f) {
			case 0x00: return FADD_D(FD, FS, FT);
			case 0x01: return FSUB_D(FD, FS, FT);
			case 0x02: return FMUL_D(FD, FS, FT);
			case 0x03: return FDIV_D(FD, FS, FT);
			case 0x04: return FSQRT_D(FD, FS);
			case 0x05: return FABS_D(FD, FS);
			case 0x06: return FMOV_D(FD, FS);
			case 0x07: return FNEG_D(FD, FS);
			case 0x08: return FROUND_L_D(FD, FS);
			case 0x09: return FTRUNC_L_D(FD, FS);
			case 0x0a: return FCEIL_L_D(FD, FS);
			case 0x0b: return FFLOOR_L_D(FD, FS);
			case 0x0c: return FROUND_W_D(FD, FS);
			case 0x0d: return FTRUNC_W_D(FD, FS);
			case 0x0e: return FCEIL_W_D(FD, FS);
			case 0x0f: return FFLOOR_W_D(FD, FS);
			case 0x20: return FCVT_S_D(FD, FS);
			case 0x21: return FCVT_D_D(FD, FS);
			case 0x24: return FCVT_W_D(FD, FS);
			case 0x25: return FCVT_L_D(FD, FS);
			case 0x30: return FC_F_D(FS, FT);
			case 0x31: return FC_UN_D(FS, FT);
			case 0x32: return FC_EQ_D(FS, FT);
			case 0x33: return FC_UEQ_D(FS, FT);
			case 0x34: return FC_OLT_D(FS, FT);
			case 0x35: return FC_ULT_D(FS, FT);
			case 0x36: return FC_OLE_D(FS, FT);
			case 0x37: return FC_ULE_D(FS, FT);
			case 0x38: return FC_SF_D(FS, FT);
			case 0x39: return FC_NGLE_D(FS, FT);
			case 0x3a: return FC_SEQ_D(FS, FT);
			case 0x3b: return FC_NGL_D(FS, FT);
			case 0x3c: return FC_LT_D(FS, FT);
			case 0x3d: return FC_NGE_D(FS, FT);
			case 0x3e: return FC_LE_D(FS, FT);
			case 0x3f: return FC_NGT_D(FS, FT);
		}
	}

	if((OP >> 21 & 31) == 20) {
		switch(OP & 0x3f) {
			case 0x08: return FROUND_L_W(FD, FS);
			case 0x09: return FTRUNC_L_W(FD, FS);
			case 0x0a: return FCEIL_L_W(FD, FS);
			case 0x0b: return FFLOOR_L_W(FD, FS);
			case 0x0c: return FROUND_W_W(FD, FS);
			case 0x0d: return FTRUNC_W_W(FD, FS);
			case 0x0e: return FCEIL_W_W(FD, FS);
			case 0x0f: return FFLOOR_W_W(FD, FS);
			case 0x20: return FCVT_S_W(FD, FS);
			case 0x21: return FCVT_D_W(FD, FS);
			case 0x24: return FCVT_W_W(FD, FS);
			case 0x25: return FCVT_L_W(FD, FS);
		}
	}

	if((OP >> 21 & 31) == 21) {
		switch(OP & 0x3f) {
			case 0x08: return FROUND_L_L(FD, FS);
			case 0x09: return FTRUNC_L_L(FD, FS);
			case 0x0a: return FCEIL_L_L(FD, FS);
			case 0x0b: return FFLOOR_L_L(FD, FS);
			case 0x0c: return FROUND_W_L(FD, FS);
			case 0x0d: return FTRUNC_W_L(FD, FS);
			case 0x0e: return FCEIL_W_L(FD, FS);
			case 0x0f: return FFLOOR_W_L(FD, FS);
			case 0x20: return FCVT_S_L(FD, FS);
			case 0x21: return FCVT_D_L(FD, FS);
			case 0x24: return FCVT_W_L(FD, FS);
			case 0x25: return FCVT_L_L(FD, FS);
		}
	}

	//undefined instructions do not throw a reserved instruction exception
}

void N64Cpu::DecodeCOP2()
{
	switch(OP >> 21 & 0x1f) {
		case 0x00: return MFC2(RT, RDn);
		case 0x01: return DMFC2(RT, RDn);
		case 0x02: return CFC2(RT, RDn);
		case 0x04: return MTC2(RT, RDn);
		case 0x05: return DMTC2(RT, RDn);
		case 0x06: return CTC2(RT, RDn);
	}
	COP2INVALID();
}

void N64Cpu::COP3()
{
	exception.reservedInstruction();
}

void N64Cpu::INVALID()
{
	exception.reservedInstruction();
}

#undef SA
#undef RDn
#undef RTn
#undef RSn
#undef FD
#undef FS
#undef FT
#undef IMMi16
#undef IMMu16
#undef IMMu26

#undef OP
#undef RD
#undef RT
#undef RS
