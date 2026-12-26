// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64ProcessorContext.h"
#include "N64RspMemory.h"

namespace MesenN64
{
	//Reality Signal Processor

	class N64Rsp final : public Thread
	{
	public:
		bool UseJit = Accuracy::RSP::Recompiler;

		N64System& machine;
		explicit N64Rsp(N64System& system) : machine(system) {}

		N64RspMemory dmem, imem;
		void Run();

		void Execute();
		void Interpret();
		void BeginInstruction(u32 instruction);
		s32 EndInstruction(u32 clocks);

		void Reset();

		struct OpInfo
		{
			enum : u32
			{
				Load = 1 << 0,
				Store = 1 << 1,
				Branch = 1 << 2,
				Vector = 1 << 3,
				VNopGroup = 1 << 4, //dual issue conflicts with VNOP
			};

			u32 flags;
			u32 vfake; //only affects dual issue logic
			struct
			{
				u32 use, def;
			} r, v, vc;

			bool load() const { return flags & Load; }
			bool store() const { return flags & Store; }
			bool branch() const { return flags & Branch; }
			bool vector() const { return flags & Vector; }
		};

		static bool CanDualIssue(const OpInfo& op0, const OpInfo& op1)
		{
			return op0.vector() != op1.vector() //must be one SU and one VU
				&& !(op0.v.def & (op1.v.use | op1.v.def)) //second op cannot read/write vector registers written by the first
				&& !(op0.vc.def & (op1.vc.use | op1.vc.def)) //the same logic applies to vector control registers
				//certain instructions conflict due to "fake" uses from misinterpreted fields
				//such false conflicts only occur with VNOP if the preceding instruction is MTC2 or LTV
				&& !(((op0.flags | ~op1.flags) & OpInfo::VNopGroup) && (op0.v.def & op1.vfake));
		}

		struct Pipeline
		{
			u32 address;
			u32 instruction;
			u32 clocks;
			Register<1> singleIssue;

			struct Stage
			{
				Register<1> load;
				u32 rWrite;
				u32 vWrite;
			} previous[3];

			struct : Stage
			{
				Register<1> store;
				Register<1> branch;
				u32 rRead;
				u32 vRead;
			} current;

			u32 hash() const
			{
				// History affects dual issue. Hash explicit words so padding never enters the cache key.
				u32 key[10] = { singleIssue };
				u32 index = 1;
				for(const auto& stage : previous) {
					key[index++] = stage.load;
					key[index++] = stage.rWrite;
					key[index++] = stage.vWrite;
				}
				return XXH32(key, sizeof(key), 0);
			}

			void begin()
			{
				clocks = 0;
			}

			void end()
			{
				readGPR(current.rRead);
				readVR(current.vRead);
				if(current.store) {
					store();
				}
				singleIssue = current.branch;

				previous[2] = previous[1];
				previous[1] = previous[0];
				previous[0] = current;
				current = {};
				clocks += 3;
			}

			void stall()
			{
				previous[2] = previous[1];
				previous[1] = previous[0];
				previous[0] = {};
				clocks += 3;
			}

			void issue(const OpInfo& op)
			{
				current.rRead |= op.r.use;
				current.rWrite |= op.r.def & ~1; //zero register can't be written
				current.vRead |= op.v.use;
				current.vWrite |= op.v.def;
				current.load |= op.load();
				current.store |= op.store();
				current.branch |= op.branch();
			}

		private:
			auto readGPR(u32 mask) -> Pipeline&
			{
				if(mask & previous[0].rWrite) {
					stall(), stall();
				} else if(mask & previous[1].rWrite) {
					stall();
				}
				return *this;
			}

			auto readVR(u32 mask) -> Pipeline&
			{
				if(mask & previous[0].vWrite) {
					stall(), stall(), stall();
				} else if(mask & previous[1].vWrite) {
					stall(), stall();
				} else if(mask & previous[2].vWrite) {
					stall();
				}
				return *this;
			}

			void store()
			{
				while(previous[1].load) {
					stall();
				}
			}
		} pipeline;

		void StartDma();
		void CompleteDma();

		u32 readWord(u32 address, Thread& thread);
		void writeWord(u32 address, u32 data, Thread& thread);
		u32 ReadRegister(u32 address, Thread& thread);
		void WriteRegister(u32 address, u32 data, Thread& thread);

		struct DMA
		{
			struct Regs
			{
				Register<1> pbusRegion;
				Register<12> pbusAddress;
				Register<24> dramAddress;
				Register<12> length;
				Register<12> skip;
				Register<8> count;
				Register<64> originPc;
				Register<1> originCpu;

			} pending, current;

			struct Status
			{
				Register<1> read;
				Register<1> write;

				auto any() -> Register<1> { return read | write; }
			} busy, full;
		} dma;

		struct Status
		{
			N64Rsp& self;
			Status(N64Rsp& self) : self(self) {}

			u32 readWord(u32 address, Thread& thread);
			void writeWord(u32 address, u32 data, Thread& thread);

			Register<1> semaphore;
			Register<1> halted = 1;
			Register<1> broken;
			Register<1> full;
			Register<1> singleStep;
			Register<1> interruptOnBreak;
			Register<1> signal[8];
		} status { *this };

		union r32
		{
			struct
			{
				int32_t s32;
			};
			struct
			{
				uint32_t u32;
			};
		};
		using cr32 = const r32;

		struct IPU
		{
			enum Register : u32
			{
				R0,
				AT,
				V0,
				V1,
				A0,
				A1,
				A2,
				A3,
				T0,
				T1,
				T2,
				T3,
				T4,
				T5,
				T6,
				T7,
				S0,
				S1,
				S2,
				S3,
				S4,
				S5,
				S6,
				S7,
				T8,
				T9,
				K0,
				K1,
				GP,
				SP,
				S8,
				RA,
			};

			r32 r[32];
			u16 pc; // previously Register<12>; now u16 for performance.
		} ipu;

		struct Branch
		{
			enum : u32
			{
				Step,
				Take,
				DelaySlot
			};

			bool InDelaySlot() const { return state == DelaySlot; }
			void reset() { state = Step; }
			void take(Register<12> address)
			{
				state = Take;
				pc = address;
			}
			void DelaySlotActive() { state = DelaySlot; }

			Register<12> pc = 0;
			u32 state = Step;
		} branch;

		void ADDIU(r32& rt, cr32& rs, s16 imm);
		void ADDU(r32& rd, cr32& rs, cr32& rt);
		void AND(r32& rd, cr32& rs, cr32& rt);
		void ANDI(r32& rt, cr32& rs, u16 imm);
		void BEQ(cr32& rs, cr32& rt, s16 imm);
		void BGEZ(cr32& rs, s16 imm);
		void BGEZAL(cr32& rs, s16 imm);
		void BGTZ(cr32& rs, s16 imm);
		void BLEZ(cr32& rs, s16 imm);
		void BLTZ(cr32& rs, s16 imm);
		void BLTZAL(cr32& rs, s16 imm);
		void BNE(cr32& rs, cr32& rt, s16 imm);
		void BREAK();
		void J(u32 imm);
		void JAL(u32 imm);
		void JALR(r32& rd, cr32& rs);
		void JR(cr32& rs);
		void LB(r32& rt, cr32& rs, s16 imm);
		void LBU(r32& rt, cr32& rs, s16 imm);
		void LH(r32& rt, cr32& rs, s16 imm);
		void LHU(r32& rt, cr32& rs, s16 imm);
		void LUI(r32& rt, u16 imm);
		void LW(r32& rt, cr32& rs, s16 imm);
		void LWU(r32& rt, cr32& rs, s16 imm);
		void NOR(r32& rd, cr32& rs, cr32& rt);
		void OR(r32& rd, cr32& rs, cr32& rt);
		void ORI(r32& rt, cr32& rs, u16 imm);
		void SB(cr32& rt, cr32& rs, s16 imm);
		void SH(cr32& rt, cr32& rs, s16 imm);
		void SLL(r32& rd, cr32& rt, u8 sa);
		void SLLV(r32& rd, cr32& rt, cr32& rs);
		void SLT(r32& rd, cr32& rs, cr32& rt);
		void SLTI(r32& rt, cr32& rs, s16 imm);
		void SLTIU(r32& rt, cr32& rs, s16 imm);
		void SLTU(r32& rd, cr32& rs, cr32& rt);
		void SRA(r32& rd, cr32& rt, u8 sa);
		void SRAV(r32& rd, cr32& rt, cr32& rs);
		void SRL(r32& rd, cr32& rt, u8 sa);
		void SRLV(r32& rd, cr32& rt, cr32& rs);
		void SUBU(r32& rd, cr32& rs, cr32& rt);
		void SW(cr32& rt, cr32& rs, s16 imm);
		void XOR(r32& rd, cr32& rs, cr32& rt);
		void XORI(r32& rt, cr32& rs, u16 imm);

		//scc.cpp: System Control Coprocessor
		void MFC0(r32& rt, u8 rd);
		void MTC0(cr32& rt, u8 rd);

		//vpu.cpp: Vector Processing Unit
		union r128
		{
			struct
			{
				u64 order_msb2(hi, lo);
			} u128;
#if ARCHITECTURE_SUPPORTS_SSE4_1
			struct
			{
				__m128i v128;
			};

			operator __m128i() const { return v128; }
			auto operator=(__m128i value) { v128 = value; }
#endif

			auto byte(u32 index) -> uint8_t& { return ((uint8_t*)&u128)[15 - index]; }
			auto byte(u32 index) const -> uint8_t { return ((uint8_t*)&u128)[15 - index]; }

			auto element(u32 index) -> uint16_t& { return ((uint16_t*)&u128)[7 - index]; }
			auto element(u32 index) const -> uint16_t { return ((uint16_t*)&u128)[7 - index]; }

			auto u8(u32 index) -> uint8_t& { return ((uint8_t*)&u128)[15 - index]; }
			auto u8(u32 index) const -> uint8_t { return ((uint8_t*)&u128)[15 - index]; }

			auto s16(u32 index) -> int16_t& { return ((int16_t*)&u128)[7 - index]; }
			auto s16(u32 index) const -> int16_t { return ((int16_t*)&u128)[7 - index]; }

			auto u16(u32 index) -> uint16_t& { return ((uint16_t*)&u128)[7 - index]; }
			auto u16(u32 index) const -> uint16_t { return ((uint16_t*)&u128)[7 - index]; }

			//VCx registers
			bool get(u32 index) const { return u16(index) != 0; }
			bool set(u32 index, bool value) { return u16(index) = 0 - value, value; }

			auto operator()(u32 index) const -> r128;
		};
		using cr128 = const r128;

		struct VU
		{
			r128 r[32];
			r128 acch, accm, accl;
			r128 vcoh, vcol; //16-bit little endian
			r128 vcch, vccl; //16-bit little endian
			r128 vce; // 8-bit little endian
			s16 divin;
			s16 divout;
			bool divdp;
		} vpu;

		static constexpr r128 zero { 0ull, 0ull };
		static constexpr r128 invert { ~0ull, ~0ull };

		u64 accumulatorGet(u32 index) const;
		void accumulatorSet(u32 index, u64 value);
		u16 accumulatorSaturate(u32 index, bool slice, u16 negative, u16 positive) const;

		void CFC2(r32& rt, u8 rd);
		void CTC2(cr32& rt, u8 rd);
		template<u8 e> void LBV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LDV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LFV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LHV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LLV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LPV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LQV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LRV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LSV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LTV(u8 vt, cr32& rs, s8 imm);
		template<u8 e> void LUV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void LWV(r128& vt, cr32& rs, s8 imm);
		template<u8 e> void MFC2(r32& rt, cr128& vs);
		template<u8 e> void MTC2(cr32& rt, r128& vs);
		template<u8 e> void SBV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SDV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SFV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SHV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SLV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SPV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SQV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SRV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SSV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void STV(u8 vt, cr32& rs, s8 imm);
		template<u8 e> void SUV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void SWV(cr128& vt, cr32& rs, s8 imm);
		template<u8 e> void VABS(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VADD(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VADDC(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VAND(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VCH(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VCL(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VCR(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VEQ(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VGE(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VLT(r128& vd, cr128& vs, cr128& vt);
		template<bool U, u8 e>
		void VMACF(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMACF(r128& vd, cr128& vs, cr128& vt) { VMACF<0, e>(vd, vs, vt); }
		template<u8 e> void VMACU(r128& vd, cr128& vs, cr128& vt) { VMACF<1, e>(vd, vs, vt); }
		void VMACQ(r128& vd);
		template<u8 e> void VMADH(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMADL(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMADM(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMADN(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMOV(r128& vd, u8 de, cr128& vt);
		template<u8 e> void VMRG(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMUDH(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMUDL(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMUDM(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VMUDN(r128& vd, cr128& vs, cr128& vt);
		template<bool U, u8 e>
		void VMULF(r128& rd, cr128& vs, cr128& vt);
		template<u8 e> void VMULF(r128& rd, cr128& vs, cr128& vt) { VMULF<0, e>(rd, vs, vt); }
		template<u8 e> void VMULU(r128& rd, cr128& vs, cr128& vt) { VMULF<1, e>(rd, vs, vt); }
		template<u8 e> void VMULQ(r128& rd, cr128& vs, cr128& vt);
		template<u8 e> void VNAND(r128& rd, cr128& vs, cr128& vt);
		template<u8 e> void VNE(r128& vd, cr128& vs, cr128& vt);
		void VNOP();
		template<u8 e> void VNOR(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VNXOR(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VOR(r128& vd, cr128& vs, cr128& vt);
		template<bool L, u8 e>
		void VRCP(r128& vd, u8 de, cr128& vt);
		template<u8 e> void VRCP(r128& vd, u8 de, cr128& vt) { VRCP<0, e>(vd, de, vt); }
		template<u8 e> void VRCPL(r128& vd, u8 de, cr128& vt) { VRCP<1, e>(vd, de, vt); }
		template<u8 e> void VRCPH(r128& vd, u8 de, cr128& vt);
		template<bool D, u8 e>
		void VRND(r128& vd, u8 vs, cr128& vt);
		template<u8 e> void VRNDN(r128& vd, u8 vs, cr128& vt) { VRND<0, e>(vd, vs, vt); }
		template<u8 e> void VRNDP(r128& vd, u8 vs, cr128& vt) { VRND<1, e>(vd, vs, vt); }
		template<bool L, u8 e>
		void VRSQ(r128& vd, u8 de, cr128& vt);
		template<u8 e> void VRSQ(r128& vd, u8 de, cr128& vt) { VRSQ<0, e>(vd, de, vt); }
		template<u8 e> void VRSQL(r128& vd, u8 de, cr128& vt) { VRSQ<1, e>(vd, de, vt); }
		template<u8 e> void VRSQH(r128& vd, u8 de, cr128& vt);
		template<u8 e> void VSAR(r128& vd, cr128& vs);
		template<u8 e> void VSUB(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VSUBC(r128& vd, cr128& vs, cr128& vt);
		template<u8 e> void VXOR(r128& rd, cr128& vs, cr128& vt);
		template<u8 e> void VZERO(r128& rd, cr128& vs, cr128& vt);

		//unserialized:
		u16 reciprocals[512];
		u16 inverseSquareRoots[512];

		auto DecodeEXECUTE(u32 instruction) const -> OpInfo;
		auto DecodeSPECIAL(u32 instruction) const -> OpInfo;
		auto DecodeREGIMM(u32 instruction) const -> OpInfo;
		auto DecodeSCC(u32 instruction) const -> OpInfo;
		auto DecodeVU(u32 instruction) const -> OpInfo;
		auto DecodeLWC2(u32 instruction) const -> OpInfo;
		auto DecodeSWC2(u32 instruction) const -> OpInfo;

		void InterpretEXECUTE();
		void InterpretSPECIAL();
		void InterpretREGIMM();
		void InterpretSCC();
		void InterpretVU();
		void InterpretLWC2();
		void InterpretSWC2();

		void INVALID();

		struct Recompiler : N64Jit
		{
			N64Rsp& self;
			Recompiler(N64Rsp& self) : self(self) {}

			struct Block
			{
				void execute(N64Rsp& self)
				{
					self.pipeline = pipeline; //must be updated first so instructionEpilog() can handle taken branch
					((void (*)(N64Rsp*, IPU*, VU*))code)(&self, &self.ipu, &self.vpu);
				}

				u8* code;
				Register<12> size;
				Pipeline pipeline; //state at *end* of block excepting taken branch stall
			};

			void reset()
			{
				ClearCode();
				codeBlocks.clear();
				context.fill(nullptr);
				blocks.clear();
				dirty = 0;
			}

			void Invalidate(Register<12> address, Register<12> size = 1)
			{
				dirty |= mask(address, size);
			}

			auto measure(Register<12> address) -> Register<12>;
			u64 hash(Register<12> address, Register<12> size);

			auto block(Register<12> address) -> Block*;

			auto emit(Register<12> address) -> Block*;
			bool EmitEXECUTE(u32 instruction);
			bool EmitSPECIAL(u32 instruction);
			bool EmitREGIMM(u32 instruction);
			bool EmitSCC(u32 instruction);
			bool EmitVU(u32 instruction);
			bool EmitLWC2(u32 instruction);
			bool EmitSWC2(u32 instruction);

			bool isTerminal(u32 instruction);

			static u64 mask(Register<12> address, Register<12> size)
			{
				//1 bit per 64 bytes
				Register<6> s = address >> 6;
				Register<6> e = (address + size - 1) >> 6;
				u64 smask = ~0ull << s;
				u64 emask = ~0ull >> (63 - e);
				//handle wraparound
				if(!size) {
					return ~0ull;
				}
				return s <= e ? smask & emask : smask | emask;
			}

			bool callInstructionPrologue = false;
			Pipeline pipeline;
			std::deque<Block> codeBlocks;

			std::array<Block*, 1024> context = {};
			std::unordered_map<u64, Block*> blocks;
			u64 dirty;
		} recompiler { *this };
	};

}
