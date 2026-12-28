#pragma once
#include "Debugger/IDebugger.h"
#include "Debugger/ITraceLogger.h"
#include "Pc98/Pc98Types.h"
#include "Shared/BaseState.h"
#include <deque>

class Debugger;
class Pc98Machine;

struct Pc98CpuState final : BaseState
{
	Pc98Registers Registers = {};
};

class Pc98Debugger final : public IDebugger, public ITraceLogger
{
private:
	struct Entry
	{
		int64_t Id;
		TraceRow Row;
	};
	std::deque<Entry> _trace;
	Debugger* _debugger;
	Pc98Machine& _machine;
	Pc98CpuState _state;
	bool _executedInstruction = false;
	unique_ptr<BreakpointManager> _breakpoints;
	unique_ptr<CallstackManager> _callstack;

public:
	explicit Pc98Debugger(Debugger* debugger);
	~Pc98Debugger() override;
	void ProcessInstruction();
	bool EndFrame();
	void Step(int32_t count, StepType type) override;
	void Reset() override;
	void Run() override;
	uint64_t GetCpuCycleCount(bool = false) override;
	uint32_t GetProgramCounter(bool) override;
	void SetProgramCounter(uint32_t, bool) override {}
	BaseState& GetState() override;
	BreakpointManager* GetBreakpointManager() override { return _breakpoints.get(); }
	CallstackManager* GetCallstackManager() override { return _callstack.get(); }
	IAssembler* GetAssembler() override { return nullptr; }
	BaseEventManager* GetEventManager() override { return nullptr; }
	ITraceLogger* GetTraceLogger() override { return this; }
	int64_t GetRowId(uint32_t offset) override;
	void GetExecutionTrace(TraceRow& row, uint32_t offset) override;
	void Clear() override { _trace.clear(); }
	void SetOptions(TraceLoggerOptions options) override { SetEnabled(options.Enabled); }
	void SetEnabled(bool enabled) override;
};
