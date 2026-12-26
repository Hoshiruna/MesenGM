// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#pragma once
#include "N64ProcessorContext.h"

namespace MesenN64
{
	//NEC VR4300

	class N64Cpu final : public Thread
	{
	public:
		bool UseJit = Accuracy::CPU::Recompiler;

		N64System& machine;
		explicit N64Cpu(N64System& system) : machine(system) {}

		u32 ReadDevice(N64Bus::Target target, u32 address, Thread& thread);
		void WriteDevice(N64Bus::Target target, u32 address, u32 data);
		template<u32 Size> u64 ReadPhysical(u32 address, Thread& thread);
		void Execute();
		void Interpret();
		void BeginInstruction(u32 instruction);
		s32 EndInstruction();

		void Reset(bool softReset);

		struct Pipeline
		{
			u64 address;
			u32 instruction;

		} pipeline;

		struct Branch
		{
			enum : u32
			{
				Step,
				Take,
				NotTaken,
				DelaySlotTaken,
				DelaySlotNotTaken,
				Exception,
				Discard
			};

			bool InDelaySlot() const { return state == DelaySlotTaken || state == DelaySlotNotTaken; }
			bool InTakenDelaySlot() const { return state == DelaySlotTaken; }
			void reset() { state = Step; }
			void take(u64 address)
			{
				state = Take;
				pc = address;
			}
			void notTaken() { state = NotTaken; }
			void DelaySlotActive(bool taken) { state = taken ? DelaySlotTaken : DelaySlotNotTaken; }
			void exception() { state = Exception; }
			void discard() { state = Discard; }

			u64 pc = 0;
			u32 state = Step;
		} branch;

		struct Context
		{
			N64Cpu& self;
			Context(N64Cpu& self) : self(self) {}

			enum Endian : bool
			{
				Little,
				Big
			};
			enum Mode : u32
			{
				Kernel,
				Supervisor,
				User
			};
			enum Segment : u32
			{
				Unused,
				Mapped,
				Cached,
				Direct,
				Cached32,
				Direct32,
				Kernel64,
				Supervisor64,
				User64
			};

			bool littleEndian() const { return endian == Endian::Little; }
			bool bigEndian() const { return endian == Endian::Big; }

			bool kernelMode() const { return mode == Mode::Kernel; }
			bool supervisorMode() const { return mode == Mode::Supervisor; }
			bool userMode() const { return mode == Mode::User; }

			void SetMode();

			bool endian;
			u64 physMask;
			u32 mode;
			u32 bits;
			u32 segment[8]; //512_MiB chunks
		} context { *this };

		struct InstructionCache
		{
			N64Cpu& self;
			struct Line;
			auto line(u32 vaddr) -> Line& { return lines[vaddr >> 5 & 0x1ff]; }

			//used by the recompiler to simulate instruction cache fetch timing
			void step(u32 vaddr, u32 address)
			{
				auto& line = this->line(vaddr);
				if(!line.hit(address)) {
					self.step(48 * 2);
					line.valid = 1;
					line.tag = address & ~0x0000'0fff;
				} else {
					self.step(1 * 2);
				}
			}

			//used by the interpreter to fully emulate the instruction cache
			u32 fetch(u32 vaddr, u32 address, N64Cpu& cpu)
			{
				auto& line = this->line(vaddr);
				if(!line.hit(address)) {
					line.fill(address, cpu);
				} else {
					cpu.step(1 * 2);
				}
				return line.read(address);
			}

			void power(bool reset)
			{
				u32 index = 0;
				for(auto& line : lines) {
					line.valid = 0;
					line.tag = 0;
					line.index = index++ << 5 & 0xfe0;
					for(auto& word : line.words) {
						word = 0;
					}
				}
			}

			//16KB
			struct Line
			{
				bool hit(u32 address) const { return valid && tag == (address & ~0x0000'0fff); }
				void fill(u32 address, N64Cpu& cpu)
				{
					cpu.step(48 * 2);
					valid = 1;
					tag = address & ~0x0000'0fff;
					cpu.busReadBurst<ICache>(tag | index, words);
				}

				void writeBack(N64Cpu& cpu)
				{
					cpu.step(48 * 2);
					cpu.busWriteBurst<ICache>(tag | index, words);
				}

				u32 read(u32 address) const { return words[address >> 2 & 7]; }

				bool valid;
				u32 tag;
				u16 index;
				u32 words[8];
			} lines[512];
		} icache { *this };

		struct DataCache
		{
			N64Cpu& owner;
			struct Line;
			auto line(u32 vaddr) -> Line&;
			template<u32 Size> u64 read(u32 vaddr, u32 address);
			template<u32 Size> void write(u32 vaddr, u32 address, u64 data);
			void power(bool reset);

			//8KB
			struct Line
			{
				bool hit(u32 address) const;
				void fill(u32 address, N64Cpu& owner);
				void writeBack(N64Cpu& owner);
				template<u32 Size> u64 read(u32 address) const;
				template<u32 Size> void write(u32 address, u64 data, N64Cpu& owner);

				bool valid;
				u16 dirty;
				u32 tag;
				u16 index;
				u64 fillPc;
				u64 dirtyPc;
				union
				{
					u8 bytes[16];
					u16 halfs[8];
					u32 words[4];
				};
			} lines[512];
		} dcache { *this };

		//tlb.cpp: Translation Lookaside Buffer
		struct TLB
		{
			N64Cpu& self;
			TLB(N64Cpu& self) : self(self) {}
			static constexpr u32 Entries = 32;

			struct Match
			{
				explicit operator bool() const { return found; }

				bool found;
				bool cache;
				u32 address;
			};

			struct Entry
			{
				void synchronize();

				Register<1> global[2];
				Register<1> valid[2];
				Register<1> dirty[2];
				Register<3> cacheAlgorithm[2];
				Register<36> physicalAddress[2];
				Register<32> pageMask;
				Register<40> virtualAddress;
				Register<8> addressSpaceID;
				Register<2> region;
				//internal:
				Register<1> globals;
				Register<40> addressMaskHi;
				Register<40> addressMaskLo;
				Register<40> addressSelect;
			} entry[TLB::Entries];

			auto load(u64 vaddr, bool noExceptions = false) -> Match;
			auto load(u64 vaddr, const Entry& entry, bool noExceptions = false) -> std::optional<Match>;

			auto loadFast(u64 vaddr) -> Match;
			auto store(u64 vaddr) -> Match;
			auto store(u64 vaddr, const Entry& entry) -> std::optional<Match>;

			struct TlbCache
			{
				static constexpr int entries = 4;

				struct CachedTlbEntry
				{
					const Entry* entry;
					int frequency;
				} entry[entries];

				void insert(const Entry& entry)
				{
					this->entry[refresh()].entry = &entry;
				}

				int refresh()
				{
					CachedTlbEntry* leastUsed = &entry[0];
					int index = 0;

					for(auto n = 0; n < entries; n++) {
						if(entry[n].frequency < leastUsed->frequency) {
							index = n;
							leastUsed = &entry[n];
						}
					}

					leastUsed->entry = nullptr;
					leastUsed->frequency = 0;
					return index;
				}
			} tlbCache;

			u32 physicalAddress;
		} tlb { *this };

		auto kernelSegment32(u32 vaddr) const -> Context::Segment;
		auto supervisorSegment32(u32 vaddr) const -> Context::Segment;
		auto userSegment32(u32 vaddr) const -> Context::Segment;

		auto kernelSegment64(u64 vaddr) const -> Context::Segment;
		auto supervisorSegment64(u64 vaddr) const -> Context::Segment;
		auto userSegment64(u64 vaddr) const -> Context::Segment;

		auto segment(u64 vaddr) -> Context::Segment;
		auto Translate(u64 vaddr) -> std::optional<u64>;
		inline u64 TranslateFast(u64 vaddr);

		auto fetch(u64 vaddr) -> std::optional<u32>;
		template<u32 Size> void busWrite(u32 address, u64 data);
		template<u32 Size> u64 busRead(u32 address);
		template<u32 Size> void busWriteBurst(u32 address, u32* data);
		template<u32 Size> void busReadBurst(u32 address, u32* data);
		template<u32 Size> auto read(u64 vaddr) -> std::optional<u64>;
		template<u32 Size> bool write(u64 vaddr, u64 data, bool alignedError = true);
		template<u32 Size> bool AlignmentError(u64 vaddr, bool write);
		void AddressException(u64 vaddr);

		struct Exception
		{
			N64Cpu& self;
			Exception(N64Cpu& self) : self(self) {}

			void trigger(u32 code, u32 coprocessor = 0, bool tlbMiss = 0);

			void interrupt();
			void tlbModification();
			void tlbLoadInvalid();
			void tlbLoadMiss();
			void tlbStoreInvalid();
			void tlbStoreMiss();
			void addressLoad();
			void addressStore();
			void busInstruction();
			void busData();
			void systemCall();
			void breakpoint();
			void reservedInstruction();
			void reservedInstructionCop2();
			void coprocessor0();
			void coprocessor1();
			void coprocessor2();
			void coprocessor3();
			void arithmeticOverflow();
			void trap();
			void floatingPoint();
			void watchAddress();
			void nmi();
		} exception { *this };

		enum Interrupt : u32
		{
			Software0 = 0,
			Software1 = 1,
			RCP = 2,
			Cartridge = 3,
			ResetLine = 4,
			ReadRDB = 5,
			WriteRDB = 6,
			Timer = 7,
		};

		union r64
		{
			struct
			{
				int32_t order_msb2(s32h, s32);
			};
			struct
			{
				uint32_t order_msb2(u32h, u32);
			};
			struct
			{
				float order_msb2(f32h, f32);
			};
			struct
			{
				int64_t s64;
			};
			struct
			{
				uint64_t u64;
			};
			struct
			{
				double f64;
			};
		};
		using cr64 = const r64;

		struct IPU
		{
			enum Register : u32
			{
				R0, //zero (read-only)
				AT, //assembler temporary
				V0,
				V1, //arithmetic values
				A0,
				A1,
				A2,
				A3, //subroutine parameters
				T0,
				T1,
				T2,
				T3,
				T4,
				T5,
				T6,
				T7, //temporary registers
				S0,
				S1,
				S2,
				S3,
				S4,
				S5,
				S6,
				S7, //saved registers
				T8,
				T9, //temporary registers
				K0,
				K1, //kernel registers
				GP, //global pointer
				SP, //stack pointer
				S8, //saved register
				RA, //return address
			};

			r64 r[32];
			r64 lo;
			r64 hi;
			u64 pc; //program counter
		} ipu;

		template<typename T> auto roundNearest(f32 f) -> T;
		template<typename T> auto roundNearest(f64 f) -> T;
		template<typename T> auto roundCeil(f32 f) -> T;
		template<typename T> auto roundCeil(f64 f) -> T;
		template<typename T> auto roundCurrent(f32 f) -> T;
		template<typename T> auto roundCurrent(f64 f) -> T;
		template<typename T> auto roundFloor(f32 f) -> T;
		template<typename T> auto roundFloor(f64 f) -> T;
		template<typename T> auto roundTrunc(f32 f) -> T;
		template<typename T> auto roundTrunc(f64 f) -> T;
		f32 squareRoot(f32 f);
		f64 squareRoot(f64 f);

		void ADD(r64& rd, cr64& rs, cr64& rt);
		void ADDI(r64& rt, cr64& rs, s16 imm);
		void ADDIU(r64& rt, cr64& rs, s16 imm);
		void ADDU(r64& rd, cr64& rs, cr64& rt);
		void AND(r64& rd, cr64& rs, cr64& rt);
		void ANDI(r64& rt, cr64& rs, u16 imm);
		void BEQ(cr64& rs, cr64& rt, s16 imm);
		void BEQL(cr64& rs, cr64& rt, s16 imm);
		void BGEZ(cr64& rs, s16 imm);
		void BGEZAL(cr64& rs, s16 imm);
		void BGEZALL(cr64& rs, s16 imm);
		void BGEZL(cr64& rs, s16 imm);
		void BGTZ(cr64& rs, s16 imm);
		void BGTZL(cr64& rs, s16 imm);
		void BLEZ(cr64& rs, s16 imm);
		void BLEZL(cr64& rs, s16 imm);
		void BLTZ(cr64& rs, s16 imm);
		void BLTZAL(cr64& rs, s16 imm);
		void BLTZALL(cr64& rs, s16 imm);
		void BLTZL(cr64& rs, s16 imm);
		void BNE(cr64& rs, cr64& rt, s16 imm);
		void BNEL(cr64& rs, cr64& rt, s16 imm);
		void BREAK();
		void CACHE(u8 operation, cr64& rs, s16 imm);
		void DADD(r64& rd, cr64& rs, cr64& rt);
		void DADDI(r64& rt, cr64& rs, s16 imm);
		void DADDIU(r64& rt, cr64& rs, s16 imm);
		void DADDU(r64& rd, cr64& rs, cr64& rt);
		void DDIV(cr64& rs, cr64& rt);
		void DDIVU(cr64& rs, cr64& rt);
		void DIV(cr64& rs, cr64& rt);
		void DIVU(cr64& rs, cr64& rt);
		void DMULT(cr64& rs, cr64& rt);
		void DMULTU(cr64& rs, cr64& rt);
		void DSLL(r64& rd, cr64& rt, u8 sa);
		void DSLLV(r64& rd, cr64& rt, cr64& rs);
		void DSRA(r64& rd, cr64& rt, u8 sa);
		void DSRAV(r64& rd, cr64& rt, cr64& rs);
		void DSRL(r64& rd, cr64& rt, u8 sa);
		void DSRLV(r64& rd, cr64& rt, cr64& rs);
		void DSUB(r64& rd, cr64& rs, cr64& rt);
		void DSUBU(r64& rd, cr64& rs, cr64& rt);
		void J(u32 imm);
		void JAL(u32 imm);
		void JALR(r64& rd, cr64& rs);
		void JR(cr64& rs);
		void LB(r64& rt, cr64& rs, s16 imm);
		void LBU(r64& rt, cr64& rs, s16 imm);
		void LD(r64& rt, cr64& rs, s16 imm);
		void LDL(r64& rt, cr64& rs, s16 imm);
		void LDR(r64& rt, cr64& rs, s16 imm);
		void LH(r64& rt, cr64& rs, s16 imm);
		void LHU(r64& rt, cr64& rs, s16 imm);
		void LUI(r64& rt, u16 imm);
		void LL(r64& rt, cr64& rs, s16 imm);
		void LLD(r64& rt, cr64& rs, s16 imm);
		void LW(r64& rt, cr64& rs, s16 imm);
		void LWL(r64& rt, cr64& rs, s16 imm);
		void LWR(r64& rt, cr64& rs, s16 imm);
		void LWU(r64& rt, cr64& rs, s16 imm);
		void MFHI(r64& rd);
		void MFLO(r64& rd);
		void MTHI(cr64& rs);
		void MTLO(cr64& rs);
		void MULT(cr64& rs, cr64& rt);
		void MULTU(cr64& rs, cr64& rt);
		void NOR(r64& rd, cr64& rs, cr64& rt);
		void OR(r64& rd, cr64& rs, cr64& rt);
		void ORI(r64& rt, cr64& rs, u16 imm);
		void SB(cr64& rt, cr64& rs, s16 imm);
		void SC(r64& rt, cr64& rs, s16 imm);
		void SD(cr64& rt, cr64& rs, s16 imm);
		void SCD(r64& rt, cr64& rs, s16 imm);
		void SDL(cr64& rt, cr64& rs, s16 imm);
		void SDR(cr64& rt, cr64& rs, s16 imm);
		void SH(cr64& rt, cr64& rs, s16 imm);
		void SLL(r64& rd, cr64& rt, u8 sa);
		void SLLV(r64& rd, cr64& rt, cr64& rs);
		void SLT(r64& rd, cr64& rs, cr64& rt);
		void SLTI(r64& rt, cr64& rs, s16 imm);
		void SLTIU(r64& rt, cr64& rs, s16 imm);
		void SLTU(r64& rd, cr64& rs, cr64& rt);
		void SRA(r64& rd, cr64& rt, u8 sa);
		void SRAV(r64& rd, cr64& rt, cr64& rs);
		void SRL(r64& rd, cr64& rt, u8 sa);
		void SRLV(r64& rd, cr64& rt, cr64& rs);
		void SUB(r64& rd, cr64& rs, cr64& rt);
		void SUBU(r64& rd, cr64& rs, cr64& rt);
		void SW(cr64& rt, cr64& rs, s16 imm);
		void SWL(cr64& rt, cr64& rs, s16 imm);
		void SWR(cr64& rt, cr64& rs, s16 imm);
		void SYNC();
		void SYSCALL();
		void TEQ(cr64& rs, cr64& rt);
		void TEQI(cr64& rs, s16 imm);
		void TGE(cr64& rs, cr64& rt);
		void TGEI(cr64& rs, s16 imm);
		void TGEIU(cr64& rs, s16 imm);
		void TGEU(cr64& rs, cr64& rt);
		void TLT(cr64& rs, cr64& rt);
		void TLTI(cr64& rs, s16 imm);
		void TLTIU(cr64& rs, s16 imm);
		void TLTU(cr64& rs, cr64& rt);
		void TNE(cr64& rs, cr64& rt);
		void TNEI(cr64& rs, s16 imm);
		void XOR(r64& rd, cr64& rs, cr64& rt);
		void XORI(r64& rt, cr64& rs, u16 imm);

		struct SCC
		{
			//0
			struct Index
			{
				Register<6> tlbEntry;
				Register<1> probeFailure;
			} index;

			//1: Random
			//2: EntryLo0
			//3: EntryLo1
			//5: PageMask
			//10: EntryHi
			TLB::Entry tlb;

			//4
			struct Context
			{
				Register<19> badVirtualAddress;
				Register<41> pageTableEntryBase;
			} context;

			//6
			struct Wired
			{
				Register<6> index;
			} wired;

			//8
			Register<64> badVirtualAddress;

			//9
			Register<33> count; //32-bit; +1 to count half-cycles

			//11
			Register<33> compare;

			//12
			struct Status
			{
				Register<1> interruptEnable;
				Register<1> exceptionLevel;
				Register<1> errorLevel = 1;
				Register<2> privilegeMode;
				Register<1> userExtendedAddressing;
				Register<1> supervisorExtendedAddressing;
				Register<1> kernelExtendedAddressing;
				Register<8> interruptMask = 0xff;
				Register<1> de; //unused
				Register<1> ce; //unused
				Register<1> condition;
				Register<1> softReset = 1;
				Register<1> tlbShutdown;
				Register<1> vectorLocation = 1;
				Register<1> instructionTracing;
				Register<1> reverseEndian;
				Register<1> floatingPointMode = 1;
				Register<1> lowPowerMode;
				struct Enable
				{
					Register<1> coprocessor0 = 1;
					Register<1> coprocessor1 = 1;
					Register<1> coprocessor2;
					Register<1> coprocessor3;
				} enable;
			} status;

			//13
			struct Cause
			{
				Register<5> exceptionCode;
				Register<8> interruptPending;
				Register<2> coprocessorError;
				Register<1> branchDelay;
			} cause;

			//14: Exception Program Counter
			Register<64> epc;

			//15: Coprocessor Revision Identifier
			struct Coprocessor
			{
				static constexpr u8 revision = 0x22;
				static constexpr u8 implementation = 0x0b;
			} coprocessor;

			//16
			struct Configuration
			{
				Register<2> coherencyAlgorithmKSEG0;
				Register<2> cu; //reserved
				Register<1> bigEndian = 1;
				Register<2> sysadWritebackPattern;
				Register<3> systemClockRatio = 7;
			} configuration;

			//17: Load Linked Address
			Register<32> ll;
			Register<1> llbit;

			//18
			struct WatchLo
			{
				Register<1> trapOnWrite;
				Register<1> trapOnRead;
				Register<32> physicalAddress;
			} watchLo;

			//19
			struct WatchHi
			{
				Register<4> physicalAddressExtended; //unused; for R4000 compatibility only
			} watchHi;

			//20
			struct XContext
			{
				Register<27> badVirtualAddress;
				Register<2> region;
				Register<31> pageTableEntryBase;
			} xcontext;

			//26
			struct ParityError
			{
				Register<8> diagnostic; //unused; for R4000 compatibility only
			} parityError;

			//28
			struct TagLo
			{
				Register<2> primaryCacheState;
				Register<32> physicalAddress;
			} tagLo;

			//30: Error Exception Program Counter
			Register<64> epcError;

			//other
			Register<64> latch;
			Register<1> nmiPending;
			Register<1> sysadFrozen;
		} scc;

		u64 GetControlRegister(Register<5>);
		void SetControlRegister(Register<5>, Register<64>);
		u8 GetControlRandom();

		void DMFC0(r64& rt, u8 rd);
		void DMTC0(cr64& rt, u8 rd);
		void ERET();
		void MFC0(r64& rt, u8 rd);
		void MTC0(cr64& rt, u8 rd);
		void TLBP();
		void TLBR();
		void TLBWI();
		void TLBWR();

		struct FPU
		{
			void SetFloatingPointMode(bool);

			r64 r[32];

			struct Coprocessor
			{
				static constexpr u8 revision = 0x00;
				static constexpr u8 implementation = 0x0a;
			} coprocessor;

			struct ControlStatus
			{
				Register<2> roundMode = 0;
				struct Flag
				{
					Register<1> inexact = 0;
					Register<1> underflow = 0;
					Register<1> overflow = 0;
					Register<1> divisionByZero = 0;
					Register<1> invalidOperation = 0;
				} flag;
				struct Enable
				{
					Register<1> inexact = 0;
					Register<1> underflow = 0;
					Register<1> overflow = 0;
					Register<1> divisionByZero = 0;
					Register<1> invalidOperation = 0;
				} enable;
				struct Cause
				{
					Register<1> inexact = 0;
					Register<1> underflow = 0;
					Register<1> overflow = 0;
					Register<1> divisionByZero = 0;
					Register<1> invalidOperation = 0;
					Register<1> unimplementedOperation = 0;
				} cause;
				Register<1> compare = 0;
				Register<1> flushSubnormals = 0;
			} csr;
		} fpu;

		N64FloatEnvironment fenv;

		template<typename T> auto fgr_t(u32) -> T&;
		template<typename T> auto fgr_s(u32) -> T&;
		template<typename T> auto fgr_d(u32) -> T&;
		u32 GetControlRegisterFPU(Register<5>);
		void SetControlRegisterFPU(Register<5>, Register<32>);
		template<bool CVT> bool checkFPUExceptions();
		bool fpeDivisionByZero();
		bool fpeInexact();
		bool fpeUnderflow();
		bool fpeOverflow();
		bool fpeInvalidOperation();
		bool fpeUnimplemented();
		bool fpuCheckStart();
		template<typename T>
		bool fpuCheckInput(T& f);
		template<typename T>
		bool fpuCheckInputs(T& f1, T& f2);
		bool fpuCheckOutput(f32& f);
		bool fpuCheckOutput(f64& f);
		void fpuClearCause();
		template<typename DST, typename SF>
		bool fpuCheckInputConv(SF& f);

		void BC1(bool value, bool likely, s16 imm);
		void CFC1(r64& rt, u8 rd);
		void CTC1(cr64& rt, u8 rd);
		void DCFC1(r64& rt, u8 rd);
		void DCTC1(cr64& rt, u8 rd);
		void DMFC1(r64& rt, u8 fs);
		void DMTC1(cr64& rt, u8 fs);
		void FABS_S(u8 fd, u8 fs);
		void FABS_D(u8 fd, u8 fs);
		void FADD_S(u8 fd, u8 fs, u8 ft);
		void FADD_D(u8 fd, u8 fs, u8 ft);
		void FCEIL_L_S(u8 fd, u8 fs);
		void FCEIL_L_D(u8 fd, u8 fs);
		void FCEIL_L_W(u8 fd, u8 fs);
		void FCEIL_L_L(u8 fd, u8 fs);
		void FCEIL_W_S(u8 fd, u8 fs);
		void FCEIL_W_D(u8 fd, u8 fs);
		void FCEIL_W_W(u8 fd, u8 fs);
		void FCEIL_W_L(u8 fd, u8 fs);
		void FC_EQ_S(u8 fs, u8 ft);
		void FC_EQ_D(u8 fs, u8 ft);
		void FC_F_S(u8 fs, u8 ft);
		void FC_F_D(u8 fs, u8 ft);
		void FC_LE_S(u8 fs, u8 ft);
		void FC_LE_D(u8 fs, u8 ft);
		void FC_LT_S(u8 fs, u8 ft);
		void FC_LT_D(u8 fs, u8 ft);
		void FC_NGE_S(u8 fs, u8 ft);
		void FC_NGE_D(u8 fs, u8 ft);
		void FC_NGL_S(u8 fs, u8 ft);
		void FC_NGL_D(u8 fs, u8 ft);
		void FC_NGLE_S(u8 fs, u8 ft);
		void FC_NGLE_D(u8 fs, u8 ft);
		void FC_NGT_S(u8 fs, u8 ft);
		void FC_NGT_D(u8 fs, u8 ft);
		void FC_OLE_S(u8 fs, u8 ft);
		void FC_OLE_D(u8 fs, u8 ft);
		void FC_OLT_S(u8 fs, u8 ft);
		void FC_OLT_D(u8 fs, u8 ft);
		void FC_SEQ_S(u8 fs, u8 ft);
		void FC_SEQ_D(u8 fs, u8 ft);
		void FC_SF_S(u8 fs, u8 ft);
		void FC_SF_D(u8 fs, u8 ft);
		void FC_UEQ_S(u8 fs, u8 ft);
		void FC_UEQ_D(u8 fs, u8 ft);
		void FC_ULE_S(u8 fs, u8 ft);
		void FC_ULE_D(u8 fs, u8 ft);
		void FC_ULT_S(u8 fs, u8 ft);
		void FC_ULT_D(u8 fs, u8 ft);
		void FC_UN_S(u8 fs, u8 ft);
		void FC_UN_D(u8 fs, u8 ft);
		void FCVT_S_S(u8 fd, u8 fs);
		void FCVT_S_D(u8 fd, u8 fs);
		void FCVT_S_W(u8 fd, u8 fs);
		void FCVT_S_L(u8 fd, u8 fs);
		void FCVT_D_S(u8 fd, u8 fs);
		void FCVT_D_D(u8 fd, u8 fs);
		void FCVT_D_W(u8 fd, u8 fs);
		void FCVT_D_L(u8 fd, u8 fs);
		void FCVT_L_S(u8 fd, u8 fs);
		void FCVT_L_D(u8 fd, u8 fs);
		void FCVT_L_W(u8 fd, u8 fs);
		void FCVT_L_L(u8 fd, u8 fs);
		void FCVT_W_S(u8 fd, u8 fs);
		void FCVT_W_D(u8 fd, u8 fs);
		void FCVT_W_W(u8 fd, u8 fs);
		void FCVT_W_L(u8 fd, u8 fs);
		void FDIV_S(u8 fd, u8 fs, u8 ft);
		void FDIV_D(u8 fd, u8 fs, u8 ft);
		void FFLOOR_L_S(u8 fd, u8 fs);
		void FFLOOR_L_D(u8 fd, u8 fs);
		void FFLOOR_L_W(u8 fd, u8 fs);
		void FFLOOR_L_L(u8 fd, u8 fs);
		void FFLOOR_W_S(u8 fd, u8 fs);
		void FFLOOR_W_D(u8 fd, u8 fs);
		void FFLOOR_W_W(u8 fd, u8 fs);
		void FFLOOR_W_L(u8 fd, u8 fs);
		void FMOV_S(u8 fd, u8 fs);
		void FMOV_D(u8 fd, u8 fs);
		void FMUL_S(u8 fd, u8 fs, u8 ft);
		void FMUL_D(u8 fd, u8 fs, u8 ft);
		void FNEG_S(u8 fd, u8 fs);
		void FNEG_D(u8 fd, u8 fs);
		void FROUND_L_S(u8 fd, u8 fs);
		void FROUND_L_D(u8 fd, u8 fs);
		void FROUND_L_W(u8 fd, u8 fs);
		void FROUND_L_L(u8 fd, u8 fs);
		void FROUND_W_S(u8 fd, u8 fs);
		void FROUND_W_D(u8 fd, u8 fs);
		void FROUND_W_W(u8 fd, u8 fs);
		void FROUND_W_L(u8 fd, u8 fs);
		void FSQRT_S(u8 fd, u8 fs);
		void FSQRT_D(u8 fd, u8 fs);
		void FSUB_S(u8 fd, u8 fs, u8 ft);
		void FSUB_D(u8 fd, u8 fs, u8 ft);
		void FTRUNC_L_S(u8 fd, u8 fs);
		void FTRUNC_L_D(u8 fd, u8 fs);
		void FTRUNC_L_W(u8 fd, u8 fs);
		void FTRUNC_L_L(u8 fd, u8 fs);
		void FTRUNC_W_S(u8 fd, u8 fs);
		void FTRUNC_W_D(u8 fd, u8 fs);
		void FTRUNC_W_W(u8 fd, u8 fs);
		void FTRUNC_W_L(u8 fd, u8 fs);
		void LDC1(u8 ft, cr64& rs, s16 imm);
		void LWC1(u8 ft, cr64& rs, s16 imm);
		void MFC1(r64& rt, u8 fs);
		void MTC1(cr64& rt, u8 fs);
		void SDC1(u8 ft, cr64& rs, s16 imm);
		void SWC1(u8 ft, cr64& rs, s16 imm);
		void COP1UNIMPLEMENTED();

		struct COP2
		{
			u64 latch;
		} cop2;

		void MFC2(r64& rt, u8 rd);
		void DMFC2(r64& rt, u8 rd);
		void CFC2(r64& rt, u8 rd);
		void MTC2(cr64& rt, u8 rd);
		void DMTC2(cr64& rt, u8 rd);
		void CTC2(cr64& rt, u8 rd);
		void COP2INVALID();

		void DecodeEXECUTE();
		void DecodeSPECIAL();
		void DecodeREGIMM();
		void DecodeSCC();
		void DecodeFPU();
		void DecodeCOP2();

		void COP3();
		void INVALID();

		struct Recompiler : N64Jit
		{
			N64Cpu& self;
			Recompiler(N64Cpu& self) : self(self) {}

			struct Block
			{
				void execute(N64Cpu& self)
				{
					((void (*)(N64Cpu*, r64*, r64*))code)(&self, &self.ipu.r[16], &self.fpu.r[16]);
				}

				u8* code;
			};

			struct Pool
			{
				Block* blocks[1 << 6];
			};

			void reset()
			{
				ClearCode();
				poolStorage.clear();
				codeBlocks.clear();
				for(u32 index = 0; index < (1 << 21); index++) {
					pools[index] = nullptr;
				}
			}

			void Invalidate(u32 address)
			{
				// Overlapping blocks share a pool. A write can affect more than one entry.
				InvalidatePool(address);
			}

			void InvalidatePool(u32 address)
			{
				pools[address >> 8 & 0x1fffff] = nullptr;
			}

			void InvalidateRange(u32 address, u32 length)
			{
				if(!length) {
					return;
				}
				uint32_t count = ((uint64_t(address & 255) + length - 1) >> 8) + 1;
				for(uint32_t i = 0; i < count; i++) {
					InvalidatePool(address + (i << 8));
				}
			}

			auto pool(u32 address) -> Pool*;
			auto block(u32 vaddr, u32 address, bool singleInstruction = false) -> Block*;
			auto FindBlock(u32 address) -> Block*;

			auto emit(u32 vaddr, u32 address, bool singleInstruction = false) -> Block*;
			bool EmitEXECUTE(u32 instruction);
			bool EmitSPECIAL(u32 instruction);
			bool EmitREGIMM(u32 instruction);
			bool EmitSCC(u32 instruction);
			bool EmitFPU(u32 instruction);
			bool EmitCOP2(u32 instruction);

			bool callInstructionPrologue = false;
			std::deque<Block> codeBlocks;
			std::deque<Pool> poolStorage;
			Pool* pools[1 << 21] = {}; //2_MiB * sizeof(void*) == 16_MiB
		} recompiler { *this };

		struct DevirtualizeCache
		{
			uint64_t vbase;
			uint64_t pbase;
		} devirtualizeCache;
	};

}
