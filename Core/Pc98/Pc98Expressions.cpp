#include "pch.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Pc98/Pc98Debugger.h"

unordered_map<string, int64_t>& ExpressionEvaluator::GetPc98Tokens()
{
	static unordered_map<string, int64_t> tokens = {
		{ "eax", EvalValues::RegEAX },
		{ "ebx", EvalValues::RegEBX },
		{ "ecx", EvalValues::RegECX },
		{ "edx", EvalValues::RegEDX },
		{ "esi", EvalValues::RegESI },
		{ "edi", EvalValues::RegEDI },
		{ "esp", EvalValues::RegESP },
		{ "ebp", EvalValues::RegEBP },
		{ "eip", EvalValues::RegEIP },
		{ "cs", EvalValues::RegCS },
		{ "ds", EvalValues::RegDS },
		{ "es", EvalValues::RegES },
		{ "fs", EvalValues::RegFS },
		{ "gs", EvalValues::RegGS },
		{ "ss", EvalValues::RegSS },
		{ "eflags", EvalValues::RegEFLAGS },
		{ "cr0", EvalValues::RegCR0 },
		{ "pc", EvalValues::RegPC },
	};
	return tokens;
}

int64_t ExpressionEvaluator::GetPc98TokenValue(int64_t token)
{
	const auto& cpu = static_cast<Pc98CpuState&>(_cpuDebugger->GetState()).Registers;
	switch(token) {
		case EvalValues::RegEAX: return cpu.eax;
		case EvalValues::RegEBX: return cpu.ebx;
		case EvalValues::RegECX: return cpu.ecx;
		case EvalValues::RegEDX: return cpu.edx;
		case EvalValues::RegESI: return cpu.esi;
		case EvalValues::RegEDI: return cpu.edi;
		case EvalValues::RegESP: return cpu.esp;
		case EvalValues::RegEBP: return cpu.ebp;
		case EvalValues::RegEIP: return cpu.eip;
		case EvalValues::RegCS: return cpu.cs;
		case EvalValues::RegDS: return cpu.ds;
		case EvalValues::RegES: return cpu.es;
		case EvalValues::RegFS: return cpu.fs;
		case EvalValues::RegGS: return cpu.gs;
		case EvalValues::RegSS: return cpu.ss;
		case EvalValues::RegEFLAGS: return cpu.eflags;
		case EvalValues::RegCR0: return cpu.cr0;
		case EvalValues::RegPC: return cpu.csBase + cpu.eip;
		default: return 0;
	}
}
