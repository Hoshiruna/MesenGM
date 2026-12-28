#include "pch.h"
#include "Pc98/Pc98Debugger.h"
#include "Pc98/Pc98Console.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/Debugger.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Shared/Emulator.h"
#include "Shared/MemoryOperationType.h"

Pc98Debugger::Pc98Debugger(Debugger* debugger) : IDebugger(debugger->GetEmulator()), _debugger(debugger), _machine(static_cast<Pc98Console*>(debugger->GetConsole())->GetMachine())
{
	_breakpoints = std::make_unique<BreakpointManager>(debugger, this, CpuType::I386, nullptr);
	_callstack = std::make_unique<CallstackManager>(debugger, this);
	Run();
}

Pc98Debugger::~Pc98Debugger() = default;

BaseState& Pc98Debugger::GetState()
{
	_state.Registers = _machine.ReadRegisters();
	return _state;
}

uint64_t Pc98Debugger::GetCpuCycleCount(bool)
{
	const auto registers = _machine.ReadRegisters();
	return registers.cycles;
}

uint32_t Pc98Debugger::GetProgramCounter(bool)
{
	const auto registers = _machine.ReadRegisters();
	return registers.csBase + registers.eip;
}

void Pc98Debugger::ProcessInstruction()
{
	_executedInstruction = true;
	_state.Registers = _machine.ReadRegisters();
	uint32_t pc = _state.Registers.csBase + _state.Registers.eip;
	AddressInfo absolute = { static_cast<int32_t>(pc), MemoryType::Pc98Memory };
	uint8_t opcode = _machine.ReadByte(pc);
	MemoryOperationInfo op(pc, opcode, MemoryOperationType::ExecOpCode, MemoryType::Pc98Memory);
	InstructionProgress.LastMemOperation = op;
	InstructionProgress.StartCycle = _state.Registers.cycles;
	if(_enabled) {
		TraceRow row = {};
		row.ProgramCounter = pc;
		row.Type = CpuType::I386;
		uint8_t bytes[15] = {};
		int size = _machine.Decode(pc, row.LogOutput, sizeof(row.LogOutput), bytes);
		row.ByteCodeSize = static_cast<uint8_t>(std::min(8, size));
		memcpy(row.ByteCode, bytes, row.ByteCodeSize);
		row.LogSize = static_cast<uint32_t>(strlen(row.LogOutput));
		_trace.push_front({ static_cast<int64_t>(NextRowId++), row });
		if(_trace.size() > 8192) {
			_trace.pop_back();
		}
	}
	_step->ProcessCpuExec();
	_debugger->ProcessBreakConditions(CpuType::I386, *_step, _breakpoints.get(), op, absolute);
}

bool Pc98Debugger::EndFrame()
{
	bool idle = !_executedInstruction;
	_executedInstruction = false;
	if(_step->Type == StepType::PpuFrame && _step->PpuStepCount > 0 && --_step->PpuStepCount == 0) {
		_step->Break(BreakSource::PpuStep);
		return true;
	}
	return idle;
}

void Pc98Debugger::Step(int32_t count, StepType type)
{
	StepRequest step(type);
	if(type == StepType::PpuFrame) {
		step.PpuStepCount = std::max(1, count);
	} else {
		step.StepCount = std::max(1, count);
	}
	_step = std::make_unique<StepRequest>(step);
}

void Pc98Debugger::Reset()
{
	Clear();
	Run();
}

void Pc98Debugger::Run()
{
	_step = std::make_unique<StepRequest>();
}

void Pc98Debugger::SetEnabled(bool enabled)
{
	DebugBreakHelper helper(_debugger);
	_enabled = enabled;
}

int64_t Pc98Debugger::GetRowId(uint32_t offset)
{
	return offset < _trace.size() ? _trace[offset].Id : -1;
}

void Pc98Debugger::GetExecutionTrace(TraceRow& row, uint32_t offset)
{
	if(offset < _trace.size()) {
		row = _trace[offset].Row;
	}
}
