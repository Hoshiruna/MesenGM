// IA-32 execution and debugging. Timing derived from NP2kai pccore.c. See ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <io/iocore.h>
#include <cbus/ideio.h>

namespace
{
	class SuspendHooks final
	{
		Pc98Devices& _devices;
		const Pc98Hooks* _previous;

	public:
		SuspendHooks() : _devices(*pc98), _previous(_devices.hooks) { _devices.hooks = nullptr; }
		~SuspendHooks() { _devices.hooks = _previous; }
	};

	class Pc98Cpu final
	{
		static UINT64 TimestampCycles()
		{
			const auto& timing = pc98->system->timing;
			const auto cycles = static_cast<int64_t>(CPU_BASECLOCK) * timing.maxmultiple;
			return static_cast<UINT64>(cycles / timing.multiple);
		}

	public:
		static bool ExecuteSlice()
		{
			const auto scheduled = TimestampCycles();
			CPU_MSR_TSC += scheduled;
			pic_irq();
			if(CPU_RESETREQ) {
				CPU_RESETREQ = 0;
				ideio_basereset();
				pcidev_basereset();
				CPU_SHUT();
			}
			if(CPU_REMCLOCK > 0) {
				// Both 8086-compatible and protected modes use the IA-32 instruction dispatcher.
				ia32();
			}
			// I/O may have brought the next deadline forward during this slice.
			CPU_MSR_TSC = CPU_MSR_TSC - scheduled + TimestampCycles();
			nevent_progress();
			return pc98->system->status.screendispflag != 0;
		}
		static void Read(Pc98Registers* r)
		{
			r->eax = CPU_EAX;
			r->ebx = CPU_EBX;
			r->ecx = CPU_ECX;
			r->edx = CPU_EDX;
			r->esi = CPU_ESI;
			r->edi = CPU_EDI;
			r->esp = CPU_ESP;
			r->ebp = CPU_EBP;
			r->eip = CPU_EIP;
			r->cs = CPU_CS;
			r->ds = CPU_DS;
			r->es = CPU_ES;
			r->fs = CPU_FS;
			r->gs = CPU_GS;
			r->ss = CPU_SS;
			r->eflags = REAL_EFLAGREG;
			r->csBase = CPU_STAT_CS_BASE;
			r->cr0 = CPU_CR0;
			r->cycles = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
		}

		// Decode against the current CS descriptor and page tables without firing watchpoints.
		static int Decode(uint32_t address, char* text, int capacity, uint8_t* bytes)
		{
			disasm_context_t decoded = {};
			UINT32 offset = address - CPU_STAT_CS_BASE;
			if(capacity <= 0 || offset > CPU_STAT_CS_LIMIT) {
				return 0;
			}
			SuspendHooks pause;
			int result = disasm(&offset, &decoded);
			if(result != 0 || decoded.nopbytes <= 0 || decoded.nopbytes > 15) {
				return 0;
			}
			milstr_ncpy(text, decoded.str, capacity);
			memcpy(bytes, decoded.opbyte, decoded.nopbytes);
			return decoded.nopbytes;
		}
	};
}

int Pc98ExecuteSlice()
{
	return Pc98Cpu::ExecuteSlice();
}
void Pc98ReadRegisters(Pc98Registers* registers)
{
	Pc98Cpu::Read(registers);
}
int Pc98Decode(uint32_t address, char* text, int capacity, uint8_t* bytes)
{
	return Pc98Cpu::Decode(address, text, capacity, bytes);
}
void Pc98Bus(uint32_t address, uint32_t value, int width, int write, int port)
{
	const Pc98Hooks* hooks = pc98->hooks;
	SuspendHooks pause;
	hooks->access(hooks->context, address, value, width, write, port);
}
