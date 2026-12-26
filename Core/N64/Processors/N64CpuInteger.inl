// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#define PC ipu.pc
#define RA ipu.r[31]
#define LO ipu.lo
#define HI ipu.hi

void N64Cpu::ADD(r64& rd, cr64& rs, cr64& rt)
{
	if(~(rs.u32 ^ rt.u32) & (rs.u32 ^ rs.u32 + rt.u32) & 1 << 31) {
		return exception.arithmeticOverflow();
	}
	rd.u64 = s32(rs.u32 + rt.u32);
}

void N64Cpu::ADDI(r64& rt, cr64& rs, s16 imm)
{
	if(~(rs.u32 ^ imm) & (rs.u32 ^ rs.u32 + imm) & 1 << 31) {
		return exception.arithmeticOverflow();
	}
	rt.u64 = s32(rs.u32 + imm);
}

void N64Cpu::ADDIU(r64& rt, cr64& rs, s16 imm)
{
	rt.u64 = s32(rs.u32 + imm);
}

void N64Cpu::ADDU(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = s32(rs.u32 + rt.u32);
}

void N64Cpu::AND(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = rs.u64 & rt.u64;
}

void N64Cpu::ANDI(r64& rt, cr64& rs, u16 imm)
{
	rt.u64 = rs.u64 & imm;
}

void N64Cpu::BEQ(cr64& rs, cr64& rt, s16 imm)
{
	if(rs.u64 == rt.u64) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BEQL(cr64& rs, cr64& rt, s16 imm)
{
	if(rs.u64 == rt.u64) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BGEZ(cr64& rs, s16 imm)
{
	if(rs.s64 >= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BGEZAL(cr64& rs, s16 imm)
{
	bool InDelaySlot = branch.InDelaySlot();
	if(rs.s64 >= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
	RA.u64 = s32(InDelaySlot ? branch.pc + 4 : PC + 8);
}

void N64Cpu::BGEZALL(cr64& rs, s16 imm)
{
	if(rs.s64 >= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
	RA.u64 = s32(PC + 8);
}

void N64Cpu::BGEZL(cr64& rs, s16 imm)
{
	if(rs.s64 >= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BGTZ(cr64& rs, s16 imm)
{
	if(rs.s64 > 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BGTZL(cr64& rs, s16 imm)
{
	if(rs.s64 > 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BLEZ(cr64& rs, s16 imm)
{
	if(rs.s64 <= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BLEZL(cr64& rs, s16 imm)
{
	if(rs.s64 <= 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BLTZ(cr64& rs, s16 imm)
{
	if(rs.s64 < 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BLTZAL(cr64& rs, s16 imm)
{
	RA.u64 = s32(PC + 8);
	if(rs.s64 < 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BLTZALL(cr64& rs, s16 imm)
{
	RA.u64 = s32(PC + 8);
	if(rs.s64 < 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BLTZL(cr64& rs, s16 imm)
{
	if(rs.s64 < 0) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BNE(cr64& rs, cr64& rt, s16 imm)
{
	if(rs.u64 != rt.u64) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.notTaken();
	}
}

void N64Cpu::BNEL(cr64& rs, cr64& rt, s16 imm)
{
	if(rs.u64 != rt.u64) {
		branch.take(PC + 4 + (int64_t(imm) * 4));
	} else {
		branch.discard();
	}
}

void N64Cpu::BREAK()
{
	exception.breakpoint();
}

void N64Cpu::CACHE(u8 operation, cr64& rs, s16 imm)
{
	u32 address;
	if(auto phys = Translate(rs.u64 + imm)) {
		address = static_cast<u32>(*phys);
	} else {
		return;
	}

	switch(operation) {
		case 0x00: { //icache index Invalidate
			auto& line = icache.line(address);
			line.valid = 0;
			break;
		}

		case 0x04: { //icache load tag
			auto& line = icache.line(address);
			scc.tagLo.primaryCacheState = line.valid << 1;
			scc.tagLo.physicalAddress = line.tag;
			break;
		}

		case 0x08: { //icache store tag
			auto& line = icache.line(address);
			line.valid = scc.tagLo.primaryCacheState.bit(1);
			line.tag = scc.tagLo.physicalAddress;
			if(scc.tagLo.primaryCacheState == 0b01) {
			}
			if(scc.tagLo.primaryCacheState == 0b11) {
			}
			break;
		}

		case 0x10: { //icache hit Invalidate
			auto& line = icache.line(address);
			if(line.hit(address)) {
				line.valid = 0;
			}
			break;
		}

		case 0x14: { //icache fill
			auto& line = icache.line(address);
			line.fill(address, *this);
			break;
		}

		case 0x18: { //icache hit write back
			auto& line = icache.line(address);
			if(line.hit(address)) {
				line.writeBack(*this);
			}
			break;
		}

		case 0x01: { //dcache index write back Invalidate
			auto& line = dcache.line(address);
			if(line.valid && line.dirty) {
				line.writeBack(*this);
			}
			line.valid = 0;
			break;
		}

		case 0x05: { //dcache index load tag
			auto& line = dcache.line(address);
			scc.tagLo.primaryCacheState = line.valid << 1 | line.dirty << 0;
			scc.tagLo.physicalAddress = line.tag;
			break;
		}

		case 0x09: { //dcache index store tag
			auto& line = dcache.line(address);
			line.valid = scc.tagLo.primaryCacheState.bit(1);
			line.dirty = scc.tagLo.primaryCacheState.bit(0);
			line.tag = scc.tagLo.physicalAddress;
			if(scc.tagLo.primaryCacheState == 0b01) {
			}
			if(scc.tagLo.primaryCacheState == 0b10) {
			}
			break;
		}

		case 0x0d: { //dcache create dirty exclusive
			auto& line = dcache.line(address);
			if(!line.hit(address) && line.dirty) {
				line.writeBack(*this);
			}
			line.tag = address & ~0xfff;
			line.valid = 1;
			line.dirty = 1;
			break;
		}

		case 0x11: { //dcache hit Invalidate
			auto& line = dcache.line(address);
			if(line.hit(address)) {
				line.valid = 0;
				line.dirty = 0;
			}
			break;
		}

		case 0x15: { //dcache hit write back Invalidate
			auto& line = dcache.line(address);
			if(line.hit(address)) {
				if(line.dirty) {
					line.writeBack(*this);
				}
				line.valid = 0;
			}
			break;
		}

		case 0x19: { //dcache hit write back
			auto& line = dcache.line(address);
			if(line.hit(address)) {
				if(line.dirty) {
					line.writeBack(*this);
				}
			}
			break;
		}
	}
}

void N64Cpu::DADD(r64& rd, cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(~(rs.u64 ^ rt.u64) & (rs.u64 ^ rs.u64 + rt.u64) & 1ull << 63) {
		return exception.arithmeticOverflow();
	}
	rd.u64 = rs.u64 + rt.u64;
}

void N64Cpu::DADDI(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(~(rs.u64 ^ imm) & (rs.u64 ^ rs.u64 + imm) & 1ull << 63) {
		return exception.arithmeticOverflow();
	}
	rt.u64 = rs.u64 + imm;
}

void N64Cpu::DADDIU(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rt.u64 = rs.u64 + imm;
}

void N64Cpu::DADDU(r64& rd, cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rs.u64 + rt.u64;
}

void N64Cpu::DDIV(cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(rt.s64) {
#if defined(_MSC_VER) || !defined(__SIZEOF_INT128__)
		if(rs.s64 != (-1LL << 63) || rt.s64 != -1LL) {
			LO.u64 = rs.s64 / rt.s64;
			HI.u64 = rs.s64 % rt.s64;
		} else {
			LO.u64 = rs.s64;
			HI.u64 = 0;
		}
#else
		//cast to i128 to prevent exception on INT64_MIN / -1
		LO.u64 = s128(rs.s64) / s128(rt.s64);
		HI.u64 = s128(rs.s64) % s128(rt.s64);
#endif
	} else {
		LO.u64 = rs.s64 < 0 ? +1 : -1;
		HI.u64 = rs.s64;
	}
	step((69 - 1) * 2);
}

void N64Cpu::DDIVU(cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(rt.u64) {
		LO.u64 = rs.u64 / rt.u64;
		HI.u64 = rs.u64 % rt.u64;
	} else {
		LO.u64 = -1;
		HI.u64 = rs.u64;
	}
	step((69 - 1) * 2);
}

void N64Cpu::DIV(cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(rt.s32) {
		//cast to s64 to prevent exception on INT32_MIN / -1
		LO.u64 = s32(s64(rs.s32) / s64(rt.s32));
		HI.u64 = s32(s64(rs.s32) % s64(rt.s32));
	} else {
		LO.u64 = rs.s32 < 0 ? +1 : -1;
		HI.u64 = rs.s32;
	}
	step((37 - 1) * 2);
}

void N64Cpu::DIVU(cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(rt.u32) {
		LO.u64 = s32(rs.u32 / rt.u32);
		HI.u64 = s32(rs.u32 % rt.u32);
	} else {
		LO.u64 = -1;
		HI.u64 = rs.s32;
	}
	step((37 - 1) * 2);
}

void N64Cpu::DMULT(cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
#if defined(COMPILER_MICROSOFT) && (defined(ARCHITECTURE_AMD64) || defined(ARCHITECTURE_ARM64))
	#if defined(ARCHITECTURE_AMD64)
	LO.s64 = _mul128(rs.s64, rt.s64, &HI.s64);
	#else
	LO.s64 = rs.s64 * rt.s64;
	HI.s64 = __mulh(rs.s64, rt.s64);
	#endif
#else
	#if defined(__SIZEOF_INT128__)
	u128 result = s128(rs.s64) * s128(rt.s64);
	#else
	u128 result = u128(rs.u64) * u128(rt.u64);
	if(rs.s64 < 0) {
		result -= u128(rt.u64) << 64;
	}
	if(rt.s64 < 0) {
		result -= u128(rs.u64) << 64;
	}
	#endif
	LO.u64 = result >> 0;
	HI.u64 = result >> 64;
#endif
	step((8 - 1) * 2);
}

void N64Cpu::DMULTU(cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
#if defined(COMPILER_MICROSOFT) && (defined(ARCHITECTURE_AMD64) || defined(ARCHITECTURE_ARM64))
	#if defined(ARCHITECTURE_AMD64)
	LO.u64 = _umul128(rs.u64, rt.u64, &HI.u64);
	#else
	LO.u64 = rs.u64 * rt.u64;
	HI.u64 = __umulh(rs.u64, rt.u64);
	#endif
#else
	u128 result = u128(rs.u64) * u128(rt.u64);
	LO.u64 = result >> 0;
	HI.u64 = result >> 64;
#endif
	step((8 - 1) * 2);
}

void N64Cpu::DSLL(r64& rd, cr64& rt, u8 sa)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rt.u64 << sa;
}

void N64Cpu::DSLLV(r64& rd, cr64& rt, cr64& rs)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rt.u64 << (rs.u32 & 63);
}

void N64Cpu::DSRA(r64& rd, cr64& rt, u8 sa)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rt.s64 >> sa;
}

void N64Cpu::DSRAV(r64& rd, cr64& rt, cr64& rs)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rt.s64 >> (rs.u32 & 63);
}

void N64Cpu::DSRL(r64& rd, cr64& rt, u8 sa)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rt.u64 >> sa;
}

void N64Cpu::DSRLV(r64& rd, cr64& rt, cr64& rs)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rt.u64 >> (rs.u32 & 63);
}

void N64Cpu::DSUB(r64& rd, cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if((rs.u64 ^ rt.u64) & (rs.u64 ^ rs.u64 - rt.u64) & 1ull << 63) {
		return exception.arithmeticOverflow();
	}
	rd.u64 = rs.u64 - rt.u64;
}

void N64Cpu::DSUBU(r64& rd, cr64& rs, cr64& rt)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	rd.u64 = rs.u64 - rt.u64;
}

void N64Cpu::J(u32 imm)
{
	if(branch.InTakenDelaySlot()) {
		return;
	}
	branch.take((PC + 4 & 0xffff'ffff'f000'0000) | (int64_t(imm) * 4));
}

void N64Cpu::JAL(u32 imm)
{
	RA.u64 = branch.InTakenDelaySlot() ? branch.pc + 4 : PC + 8;
	if(!branch.InTakenDelaySlot()) {
		branch.take((PC + 4 & 0xffff'ffff'f000'0000) | (int64_t(imm) * 4));
	} else if(!branch.InDelaySlot()) {
		branch.notTaken();
	}
}

void N64Cpu::JALR(r64& rd, cr64& rs)
{
	u64 tgt = rs.u64;
	rd.u64 = branch.InTakenDelaySlot() ? branch.pc + 4 : PC + 8;
	if(!branch.InTakenDelaySlot()) {
		branch.take(tgt);
	} else if(!branch.InDelaySlot()) {
		branch.notTaken();
	}
}

void N64Cpu::JR(cr64& rs)
{
	if(!branch.InTakenDelaySlot()) {
		branch.take(rs.u64);
	} else if(!branch.InDelaySlot()) {
		branch.notTaken();
	}
}

void N64Cpu::LB(r64& rt, cr64& rs, s16 imm)
{
	if(auto data = read<Byte>(rs.u64 + imm)) {
		rt.u64 = s8(*data);
	}
}

void N64Cpu::LBU(r64& rt, cr64& rs, s16 imm)
{
	if(auto data = read<Byte>(rs.u64 + imm)) {
		rt.u64 = u8(*data);
	}
}

void N64Cpu::LD(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(auto data = read<Dual>(rs.u64 + imm)) {
		rt.u64 = *data;
	}
}

void N64Cpu::LDL(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	u64 vaddr = rs.u64 + imm;
	u64 data = rt.u64;

	if(context.littleEndian()) {
		switch(vaddr & 7) {
			case 0:
				data &= 0x00ffffffffffffffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 7)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				break;
			case 1:
				data &= 0x0000ffffffffffffull;
				if(auto half = read<Half>(vaddr & ~7 | 6)) {
					data |= (*half) << 48;
				} else {
					return;
				}
				break;
			case 2:
				data &= 0x000000ffffffffffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 5)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 6)) {
					data |= (*half) << 40;
				} else {
					return;
				}
				break;
			case 3:
				data &= 0x00000000ffffffffull;
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 32;
				} else {
					return;
				}
				break;
			case 4:
				data &= 0x0000000000ffffffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 3)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 24;
				} else {
					return;
				}
				break;
			case 5:
				data &= 0x000000000000ffffull;
				if(auto half = read<Half>(vaddr & ~7 | 2)) {
					data |= (*half) << 48;
				} else {
					return;
				}
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 16;
				} else {
					return;
				}
				break;
			case 6:
				data &= 0x00000000000000ffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 1)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 2)) {
					data |= (*half) << 40;
				} else {
					return;
				}
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 8;
				} else {
					return;
				}
				break;
			case 7:
				data &= 0x0000000000000000ull;
				if(auto dual = read<Dual>(vaddr & ~7 | 0)) {
					data |= (*dual) << 0;
				} else {
					return;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 7) {
			case 0:
				data &= 0x0000000000000000ull;
				if(auto dual = read<Dual>(vaddr & ~7 | 0)) {
					data |= (*dual) << 0;
				} else {
					return;
				}
				break;
			case 1:
				data &= 0x00000000000000ffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 1)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 2)) {
					data |= (*half) << 40;
				} else {
					return;
				}
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 8;
				} else {
					return;
				}
				break;
			case 2:
				data &= 0x000000000000ffffull;
				if(auto half = read<Half>(vaddr & ~7 | 2)) {
					data |= (*half) << 48;
				} else {
					return;
				}
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 16;
				} else {
					return;
				}
				break;
			case 3:
				data &= 0x0000000000ffffffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 3)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 24;
				} else {
					return;
				}
				break;
			case 4:
				data &= 0x00000000ffffffffull;
				if(auto word = read<Word>(vaddr & ~7 | 4)) {
					data |= (*word) << 32;
				} else {
					return;
				}
				break;
			case 5:
				data &= 0x000000ffffffffffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 5)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 6)) {
					data |= (*half) << 40;
				} else {
					return;
				}
				break;
			case 6:
				data &= 0x0000ffffffffffffull;
				if(auto half = read<Half>(vaddr & ~7 | 6)) {
					data |= (*half) << 48;
				} else {
					return;
				}
				break;
			case 7:
				data &= 0x00ffffffffffffffull;
				if(auto byte = read<Byte>(vaddr & ~7 | 7)) {
					data |= (*byte) << 56;
				} else {
					return;
				}
				break;
		}
	}

	rt.u64 = data;
}

void N64Cpu::LDR(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	u64 vaddr = rs.u64 + imm;
	u64 data = rt.u64;

	if(context.littleEndian()) {
		switch(vaddr & 7) {
			case 0:
				data &= 0x0000000000000000ull;
				if(auto dual = read<Dual>(vaddr & ~7 | 0)) {
					data |= (*dual) << 0;
				} else {
					return;
				}
				break;
			case 1:
				data &= 0xff00000000000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 24;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 4)) {
					data |= (*half) << 8;
				} else {
					return;
				}
				if(auto byte = read<Byte>(vaddr & ~7 | 6)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 2:
				data &= 0xffff000000000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 16;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 4)) {
					data |= (*half) << 0;
				} else {
					return;
				}
				break;
			case 3:
				data &= 0xffffff0000000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 8;
				} else {
					return;
				}
				if(auto byte = read<Byte>(vaddr & ~7 | 4)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 4:
				data &= 0xffffffff00000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 0;
				} else {
					return;
				}
				break;
			case 5:
				data &= 0xffffffffff000000ull;
				if(auto half = read<Half>(vaddr & ~7 | 0)) {
					data |= (*half) << 8;
				} else {
					return;
				}
				if(auto byte = read<Byte>(vaddr & ~7 | 2)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 6:
				data &= 0xffffffffffff0000ull;
				if(auto half = read<Half>(vaddr & ~7 | 0)) {
					data |= (*half) << 0;
				} else {
					return;
				}
				break;
			case 7:
				data &= 0xffffffffffffff00ull;
				if(auto byte = read<Byte>(vaddr & ~7 | 0)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 7) {
			case 0:
				data &= 0xffffffffffffff00ull;
				if(auto byte = read<Byte>(vaddr & ~7 | 0)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 1:
				data &= 0xffffffffffff0000ull;
				if(auto half = read<Half>(vaddr & ~7 | 0)) {
					data |= (*half) << 0;
				} else {
					return;
				}
				break;
			case 2:
				data &= 0xffffffffff000000ull;
				if(auto half = read<Half>(vaddr & ~7 | 0)) {
					data |= (*half) << 8;
				} else {
					return;
				}
				if(auto byte = read<Byte>(vaddr & ~7 | 2)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 3:
				data &= 0xffffffff00000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 0;
				} else {
					return;
				}
				break;
			case 4:
				data &= 0xffffff0000000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 8;
				} else {
					return;
				}
				if(auto byte = read<Byte>(vaddr & ~7 | 4)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 5:
				data &= 0xffff000000000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 16;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 4)) {
					data |= (*half) << 0;
				} else {
					return;
				}
				break;
			case 6:
				data &= 0xff00000000000000ull;
				if(auto word = read<Word>(vaddr & ~7 | 0)) {
					data |= (*word) << 24;
				} else {
					return;
				}
				if(auto half = read<Half>(vaddr & ~7 | 4)) {
					data |= (*half) << 8;
				} else {
					return;
				}
				if(auto byte = read<Byte>(vaddr & ~7 | 6)) {
					data |= (*byte) << 0;
				} else {
					return;
				}
				break;
			case 7:
				data &= 0x0000000000000000ull;
				if(auto dual = read<Dual>(vaddr & ~7 | 0)) {
					data |= (*dual) << 0;
				} else {
					return;
				}
				break;
		}
	}

	rt.u64 = data;
}

void N64Cpu::LH(r64& rt, cr64& rs, s16 imm)
{
	if(auto data = read<Half>(rs.u64 + imm)) {
		rt.u64 = s16(*data);
	}
}

void N64Cpu::LHU(r64& rt, cr64& rs, s16 imm)
{
	if(auto data = read<Half>(rs.u64 + imm)) {
		rt.u64 = u16(*data);
	}
}

void N64Cpu::LL(r64& rt, cr64& rs, s16 imm)
{
	if(auto address = Translate(rs.u64 + imm)) {
		if(auto data = read<Word>(rs.u64 + imm)) {
			rt.u64 = s32(*data);
			scc.ll = *address >> 4;
			scc.llbit = 1;
		}
	}
}

void N64Cpu::LLD(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(auto address = Translate(rs.u64 + imm)) {
		if(auto data = read<Dual>(rs.u64 + imm)) {
			rt.u64 = *data;
			scc.ll = *address >> 4;
			scc.llbit = 1;
		}
	}
}

void N64Cpu::LUI(r64& rt, u16 imm)
{
	rt.u64 = s32(imm << 16);
}

void N64Cpu::LW(r64& rt, cr64& rs, s16 imm)
{
	if(auto data = read<Word>(rs.u64 + imm)) {
		rt.u64 = s32(*data);
	}
}

void N64Cpu::LWL(r64& rt, cr64& rs, s16 imm)
{
	u64 vaddr = rs.u64 + imm;
	u32 data = rt.u32;
	auto mem = read<Word>(vaddr & ~3);
	if(!mem) {
		return;
	}

	if(context.littleEndian()) {
		switch(vaddr & 3) {
			case 0:
				data &= 0x00ffffff;
				*mem <<= 24;
				break;
			case 1:
				data &= 0x0000ffff;
				*mem <<= 16;
				break;
			case 2:
				data &= 0x000000ff;
				*mem <<= 8;
				break;
			case 3:
				data &= 0x00000000;
				*mem <<= 0;
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 3) {
			case 0:
				data &= 0x00000000;
				*mem <<= 0;
				break;
			case 1:
				data &= 0x000000ff;
				*mem <<= 8;
				break;
			case 2:
				data &= 0x0000ffff;
				*mem <<= 16;
				break;
			case 3:
				data &= 0x00ffffff;
				*mem <<= 24;
				break;
		}
	}

	data |= *mem;
	rt.s64 = (s32)data;
}

void N64Cpu::LWR(r64& rt, cr64& rs, s16 imm)
{
	u64 vaddr = rs.u64 + imm;
	u32 data = rt.u32;
	auto mem = read<Word>(vaddr & ~3);
	if(!mem) {
		return;
	}

	if(context.littleEndian()) {
		switch(vaddr & 3) {
			case 0:
				data &= 0x00000000;
				*mem >>= 0;
				data |= *mem;
				rt.s64 = (s32)data;
				break;
			case 1:
				data &= 0xff000000;
				*mem >>= 8;
				data |= *mem;
				if(context.bits == 32) {
					rt.u32 = data;
				}
				if(context.bits == 64) {
					rt.s64 = (s32)data;
				}
				break;
			case 2:
				data &= 0xffff0000;
				*mem >>= 16;
				data |= *mem;
				if(context.bits == 32) {
					rt.u32 = data;
				}
				if(context.bits == 64) {
					rt.s64 = (s32)data;
				}
				break;
			case 3:
				data &= 0xffffff00;
				*mem >>= 24;
				data |= *mem;
				if(context.bits == 32) {
					rt.u32 = data;
				}
				if(context.bits == 64) {
					rt.s64 = (s32)data;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 3) {
			case 0:
				data &= 0xffffff00;
				*mem >>= 24;
				data |= *mem;
				if(context.bits == 32) {
					rt.u32 = data;
				}
				if(context.bits == 64) {
					rt.s64 = (s32)data;
				}
				break;
			case 1:
				data &= 0xffff0000;
				*mem >>= 16;
				data |= *mem;
				if(context.bits == 32) {
					rt.u32 = data;
				}
				if(context.bits == 64) {
					rt.s64 = (s32)data;
				}
				break;
			case 2:
				data &= 0xff000000;
				*mem >>= 8;
				data |= *mem;
				if(context.bits == 32) {
					rt.u32 = data;
				}
				if(context.bits == 64) {
					rt.s64 = (s32)data;
				}
				break;
			case 3:
				data &= 0x00000000;
				*mem >>= 0;
				data |= *mem;
				rt.s64 = (s32)data;
				break;
		}
	}
}

void N64Cpu::LWU(r64& rt, cr64& rs, s16 imm)
{
	if(auto data = read<Word>(rs.u64 + imm)) {
		rt.u64 = u32(*data);
	}
}

void N64Cpu::MFHI(r64& rd)
{
	rd.u64 = HI.u64;
}

void N64Cpu::MFLO(r64& rd)
{
	rd.u64 = LO.u64;
}

void N64Cpu::MTHI(cr64& rs)
{
	HI.u64 = rs.u64;
}

void N64Cpu::MTLO(cr64& rs)
{
	LO.u64 = rs.u64;
}

void N64Cpu::MULT(cr64& rs, cr64& rt)
{
	u64 result = s64(rs.s32) * s64(rt.s32);
	LO.u64 = s32(result >> 0);
	HI.u64 = s32(result >> 32);
	step((5 - 1) * 2);
}

void N64Cpu::MULTU(cr64& rs, cr64& rt)
{
	u64 result = u64(rs.u32) * u64(rt.u32);
	LO.u64 = s32(result >> 0);
	HI.u64 = s32(result >> 32);
	step((5 - 1) * 2);
}

void N64Cpu::NOR(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = ~(rs.u64 | rt.u64);
}

void N64Cpu::OR(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = rs.u64 | rt.u64;
}

void N64Cpu::ORI(r64& rt, cr64& rs, u16 imm)
{
	rt.u64 = rs.u64 | imm;
}

void N64Cpu::SB(cr64& rt, cr64& rs, s16 imm)
{
	write<Byte>(rs.u64 + imm, rt.u32);
}

void N64Cpu::SC(r64& rt, cr64& rs, s16 imm)
{
	if(scc.llbit) {
		scc.llbit = 0;
		rt.u64 = write<Word>(rs.u64 + imm, rt.u32);
	} else {
		rt.u64 = 0;
	}
}

void N64Cpu::SCD(r64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	if(scc.llbit) {
		scc.llbit = 0;
		rt.u64 = write<Dual>(rs.u64 + imm, rt.u64);
	} else {
		rt.u64 = 0;
	}
}

void N64Cpu::SD(cr64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	write<Dual>(rs.u64 + imm, rt.u64);
}

void N64Cpu::SDL(cr64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	u64 vaddr = rs.u64 + imm;
	u64 data = rt.u64;

	if(context.littleEndian()) {
		switch(vaddr & 7) {
			case 0:
				if(!write<Byte>(vaddr & ~7 | 7, data >> 56)) {
					return;
				}
				break;
			case 1:
				if(!write<Half>(vaddr & ~7 | 6, data >> 48)) {
					return;
				}
				break;
			case 2:
				if(!write<Byte>(vaddr & ~7 | 5, data >> 56)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 6, data >> 40)) {
					return;
				}
				break;
			case 3:
				if(!write<Word>(vaddr & ~7 | 4, data >> 32)) {
					return;
				}
				break;
			case 4:
				if(!write<Byte>(vaddr & ~7 | 3, data >> 56)) {
					return;
				}
				if(!write<Word>(vaddr & ~7 | 4, data >> 24)) {
					return;
				}
				break;
			case 5:
				if(!write<Half>(vaddr & ~7 | 2, data >> 48)) {
					return;
				}
				if(!write<Word>(vaddr & ~7 | 4, data >> 16)) {
					return;
				}
				break;
			case 6:
				if(!write<Byte>(vaddr & ~7 | 1, data >> 56)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 2, data >> 40)) {
					return;
				}
				if(!write<Word>(vaddr & ~7 | 4, data >> 8)) {
					return;
				}
				break;
			case 7:
				if(!write<Dual>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 7) {
			case 0:
				if(!write<Dual>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 1:
				if(!write<Byte>(vaddr & ~7 | 1, data >> 56)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 2, data >> 40)) {
					return;
				}
				if(!write<Word>(vaddr & ~7 | 4, data >> 8)) {
					return;
				}
				break;
			case 2:
				if(!write<Half>(vaddr & ~7 | 2, data >> 48)) {
					return;
				}
				if(!write<Word>(vaddr & ~7 | 4, data >> 16)) {
					return;
				}
				break;
			case 3:
				if(!write<Byte>(vaddr & ~7 | 3, data >> 56)) {
					return;
				}
				if(!write<Word>(vaddr & ~7 | 4, data >> 24)) {
					return;
				}
				break;
			case 4:
				if(!write<Word>(vaddr & ~7 | 4, data >> 32)) {
					return;
				}
				break;
			case 5:
				if(!write<Byte>(vaddr & ~7 | 5, data >> 56)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 6, data >> 40)) {
					return;
				}
				break;
			case 6:
				if(!write<Half>(vaddr & ~7 | 6, data >> 48)) {
					return;
				}
				break;
			case 7:
				if(!write<Byte>(vaddr & ~7 | 7, data >> 56)) {
					return;
				}
				break;
		}
	}
}

void N64Cpu::SDR(cr64& rt, cr64& rs, s16 imm)
{
	if(!context.kernelMode() && context.bits == 32) {
		return exception.reservedInstruction();
	}
	u64 vaddr = rs.u64 + imm;
	u64 data = rt.u64;

	if(context.littleEndian()) {
		switch(vaddr & 7) {
			case 0:
				if(!write<Dual>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 1:
				if(!write<Word>(vaddr & ~7 | 0, data >> 24)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 4, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~7 | 6, data >> 0)) {
					return;
				}
				break;
			case 2:
				if(!write<Word>(vaddr & ~7 | 0, data >> 16)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 4, data >> 0)) {
					return;
				}
				break;
			case 3:
				if(!write<Word>(vaddr & ~7 | 0, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~7 | 4, data >> 0)) {
					return;
				}
				break;
			case 4:
				if(!write<Word>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 5:
				if(!write<Half>(vaddr & ~7 | 0, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~7 | 2, data >> 0)) {
					return;
				}
				break;
			case 6:
				if(!write<Half>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 7:
				if(!write<Byte>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 7) {
			case 0:
				if(!write<Byte>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 1:
				if(!write<Half>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 2:
				if(!write<Half>(vaddr & ~7 | 0, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~7 | 2, data >> 0)) {
					return;
				}
				break;
			case 3:
				if(!write<Word>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
			case 4:
				if(!write<Word>(vaddr & ~7 | 0, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~7 | 4, data >> 0)) {
					return;
				}
				break;
			case 5:
				if(!write<Word>(vaddr & ~7 | 0, data >> 16)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 4, data >> 0)) {
					return;
				}
				break;
			case 6:
				if(!write<Word>(vaddr & ~7 | 0, data >> 24)) {
					return;
				}
				if(!write<Half>(vaddr & ~7 | 4, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~7 | 6, data >> 0)) {
					return;
				}
				break;
			case 7:
				if(!write<Dual>(vaddr & ~7 | 0, data >> 0)) {
					return;
				}
				break;
		}
	}
}

void N64Cpu::SH(cr64& rt, cr64& rs, s16 imm)
{
	write<Half>(rs.u64 + imm, rt.u32);
}

void N64Cpu::SLL(r64& rd, cr64& rt, u8 sa)
{
	rd.u64 = s32(rt.u32 << sa);
}

void N64Cpu::SLLV(r64& rd, cr64& rt, cr64& rs)
{
	rd.u64 = s32(rt.u32 << (rs.u32 & 31));
}

void N64Cpu::SLT(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = rs.s64 < rt.s64;
}

void N64Cpu::SLTI(r64& rt, cr64& rs, s16 imm)
{
	rt.u64 = rs.s64 < imm;
}

void N64Cpu::SLTIU(r64& rt, cr64& rs, s16 imm)
{
	rt.u64 = rs.u64 < imm;
}

void N64Cpu::SLTU(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = rs.u64 < rt.u64;
}

void N64Cpu::SRA(r64& rd, cr64& rt, u8 sa)
{
	rd.u64 = s32(rt.s64 >> sa);
}

void N64Cpu::SRAV(r64& rd, cr64& rt, cr64& rs)
{
	rd.u64 = s32(rt.s64 >> (rs.u32 & 31));
}

void N64Cpu::SRL(r64& rd, cr64& rt, u8 sa)
{
	rd.u64 = s32(rt.u32 >> sa);
}

void N64Cpu::SRLV(r64& rd, cr64& rt, cr64& rs)
{
	rd.u64 = s32(rt.u32 >> (rs.u32 & 31));
}

void N64Cpu::SUB(r64& rd, cr64& rs, cr64& rt)
{
	if((rs.u32 ^ rt.u32) & (rs.u32 ^ rs.u32 - rt.u32) & 1 << 31) {
		return exception.arithmeticOverflow();
	}
	rd.u64 = s32(rs.u32 - rt.u32);
}

void N64Cpu::SUBU(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = s32(rs.u32 - rt.u32);
}

void N64Cpu::SW(cr64& rt, cr64& rs, s16 imm)
{
	write<Word>(rs.u64 + imm, rt.u32);
}

void N64Cpu::SWL(cr64& rt, cr64& rs, s16 imm)
{
	u64 vaddr = rs.u64 + imm;
	u32 data = rt.u32;

	if(context.littleEndian()) {
		switch(vaddr & 3) {
			case 0:
				if(!write<Byte>(vaddr & ~3 | 3, data >> 24)) {
					return;
				}
				break;
			case 1:
				if(!write<Half>(vaddr & ~3 | 2, data >> 16)) {
					return;
				}
				break;
			case 2:
				if(!write<Byte>(vaddr & ~3 | 1, data >> 24)) {
					return;
				}
				if(!write<Half>(vaddr & ~3 | 2, data >> 8)) {
					return;
				}
				break;
			case 3:
				if(!write<Word>(vaddr & ~3 | 0, data >> 0)) {
					return;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 3) {
			case 0:
				if(!write<Word>(vaddr + 0, data >> 0)) {
					return;
				}
				break;
			case 1:
				if(!write<Byte>(vaddr + 0, data >> 24)) {
					return;
				}
				if(!write<Half>(vaddr + 1, data >> 8)) {
					return;
				}
				break;
			case 2:
				if(!write<Half>(vaddr + 0, data >> 16)) {
					return;
				}
				break;
			case 3:
				if(!write<Byte>(vaddr + 0, data >> 24)) {
					return;
				}
				break;
		}
	}
}

void N64Cpu::SWR(cr64& rt, cr64& rs, s16 imm)
{
	u64 vaddr = rs.u64 + imm;
	u32 data = rt.u32;

	if(context.littleEndian()) {
		switch(vaddr & 3) {
			case 0:
				if(!write<Word>(vaddr & ~3 | 0, data >> 0)) {
					return;
				}
				break;
			case 1:
				if(!write<Half>(vaddr & ~3 | 0, data >> 8)) {
					return;
				}
				if(!write<Byte>(vaddr & ~3 | 2, data >> 0)) {
					return;
				}
				break;
			case 2:
				if(!write<Half>(vaddr & ~3 | 0, data >> 0)) {
					return;
				}
				break;
			case 3:
				if(!write<Byte>(vaddr & ~3 | 0, data >> 0)) {
					return;
				}
				break;
		}
	}

	if(context.bigEndian()) {
		switch(vaddr & 3) {
			case 0:
				if(!write<Byte>(vaddr + 0, data >> 0, false)) {
					return;
				}
				break;
			case 1:
				if(!write<Half>(vaddr + 0, data >> 0, false)) {
					return;
				}
				break;
			case 2:
				if(!write<Byte>(vaddr + 0, data >> 0, false)) {
					return;
				}
				if(!write<Half>(vaddr - 2, data >> 8, false)) {
					return;
				}
				break;
			case 3:
				if(!write<Word>(vaddr + 0, data >> 0, false)) {
					return;
				}
				break;
		}
	}
}

void N64Cpu::SYNC()
{
	//no operation; for compatibility with R4000-series code
}

void N64Cpu::SYSCALL()
{
	exception.systemCall();
}

void N64Cpu::TEQ(cr64& rs, cr64& rt)
{
	if(rs.u64 == rt.u64) {
		exception.trap();
	}
}

void N64Cpu::TEQI(cr64& rs, s16 imm)
{
	if(rs.s64 == imm) {
		exception.trap();
	}
}

void N64Cpu::TGE(cr64& rs, cr64& rt)
{
	if(rs.s64 >= rt.s64) {
		exception.trap();
	}
}

void N64Cpu::TGEI(cr64& rs, s16 imm)
{
	if(rs.s64 >= imm) {
		exception.trap();
	}
}

void N64Cpu::TGEIU(cr64& rs, s16 imm)
{
	if(rs.u64 >= imm) {
		exception.trap();
	}
}

void N64Cpu::TGEU(cr64& rs, cr64& rt)
{
	if(rs.u64 >= rt.u64) {
		exception.trap();
	}
}

void N64Cpu::TLT(cr64& rs, cr64& rt)
{
	if(rs.s64 < rt.s64) {
		exception.trap();
	}
}

void N64Cpu::TLTI(cr64& rs, s16 imm)
{
	if(rs.s64 < imm) {
		exception.trap();
	}
}

void N64Cpu::TLTIU(cr64& rs, s16 imm)
{
	if(rs.u64 < imm) {
		exception.trap();
	}
}

void N64Cpu::TLTU(cr64& rs, cr64& rt)
{
	if(rs.u64 < rt.u64) {
		exception.trap();
	}
}

void N64Cpu::TNE(cr64& rs, cr64& rt)
{
	if(rs.u64 != rt.u64) {
		exception.trap();
	}
}

void N64Cpu::TNEI(cr64& rs, s16 imm)
{
	if(rs.s64 != imm) {
		exception.trap();
	}
}

void N64Cpu::XOR(r64& rd, cr64& rs, cr64& rt)
{
	rd.u64 = rs.u64 ^ rt.u64;
}

void N64Cpu::XORI(r64& rt, cr64& rs, u16 imm)
{
	rt.u64 = rs.u64 ^ imm;
}

#undef PC
#undef RA
#undef LO
#undef HI
