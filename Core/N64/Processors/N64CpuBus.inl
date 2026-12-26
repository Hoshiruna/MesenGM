// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
// The CPU and the block decoder share physical address decoding. The
// decoder charges reads to its own clock to avoid advancing emulation.
u32 N64Cpu::ReadDevice(N64Bus::Target target, u32 address, Thread& thread)
{
	using Target = N64Bus::Target;
	if(target == Target::Unmapped || target == Target::InvalidDualRead) {
		scc.sysadFrozen = true;
		return 0;
	}
	thread.step(40);
	u32 delay = 0;
	u32 value = 0;
	auto& rsp = machine.Processors.GetRsp();
	switch(target) {
		case Target::RamRegisters: return machine.Bus.Ram.ReadRegister(address);
		case Target::Rsp: return rsp.readWord(address, thread);
		case Target::RspStatus: return rsp.status.readWord(address, thread);
		case Target::Rdp: return machine.Graphics.ReadDp(address, thread.clock);
		case Target::RdpSpan: return machine.Graphics.ReadSpan(address);
		case Target::Mi: return machine.Bus.Interrupts.Read(address);
		case Target::Vi: return machine.Graphics.ReadVi(address);
		case Target::Ai: return machine.Ai.Read(address);
		case Target::Pi: value = machine.Pi.Read(address, delay); break;
		case Target::Ri: value = machine.Ri.Read(address, delay); break;
		case Target::Si: return machine.Si.Read(address);
		default: scc.sysadFrozen = true; break;
	}
	thread.step(delay);
	return value;
}

void N64Cpu::WriteDevice(N64Bus::Target target, u32 address, u32 value)
{
	using Target = N64Bus::Target;
	auto& rsp = machine.Processors.GetRsp();
	switch(target) {
		case Target::RamRegisters: machine.Bus.Ram.WriteRegister(address, value); break;
		case Target::Rsp: rsp.writeWord(address, value, *this); break;
		case Target::RspStatus: rsp.status.writeWord(address, value, *this); break;
		case Target::Rdp: machine.Graphics.WriteDp(address, value, clock); break;
		case Target::RdpSpan: machine.Graphics.WriteSpan(address, value); break;
		case Target::Mi: machine.Bus.Interrupts.Write(address, value); break;
		case Target::Vi: machine.Graphics.WriteVi(address, value); break;
		case Target::Ai: machine.Ai.Write(address, value); break;
		case Target::Pi: machine.Pi.Write(address, value, [this](u32 start, u32 length) { machine.Processors.InvalidateCode(start, length); }); break;
		case Target::Ri: machine.Ri.Write(address, value); break;
		case Target::Si: machine.Si.Write(address, value); break;
		default: scc.sysadFrozen = true; break;
	}
	machine.Processors.SetRcpInterrupt(machine.Bus.Interrupts.IsAsserted());
}

template<u32 Size>
inline void N64Cpu::busWrite(u32 address, u64 data)
{
	if(UseJit) {
		recompiler.Invalidate(address);
		if constexpr(Size == Dual) {
			recompiler.Invalidate(address + 4);
		}
	}
	auto target = N64Bus::Decode(address, Size, true);
	if(target == N64Bus::Target::Ram) {
		return machine.Bus.Ram.Write<Size>(address, data);
	}
	// Uncached doubleword writes put only the high word on the RCP bus.
	if constexpr(Size == Dual) {
		data >>= 32;
	}
	if constexpr(Size < Word) {
		data <<= 8 * (~address & (Word - Size));
	}
	WriteDevice(target, address, static_cast<u32>(data));
}

template<u32 Size>
inline void N64Cpu::busWriteBurst(u32 address, u32* data)
{
	machine.Processors.InvalidateCode(address, Size);
	if(!machine.Bus.WriteBurst<Size>(address, data)) {
		scc.sysadFrozen = true;
	}
}

template<u32 Size>
inline u64 N64Cpu::ReadPhysical(u32 address, Thread& thread)
{
	auto target = N64Bus::Decode(address, Size, false);
	if(target == N64Bus::Target::Ram) {
		return machine.Bus.Ram.Read<Size>(address);
	}
	u32 data = ReadDevice(target, address, thread);
	if constexpr(Size < Word) {
		data >>= 8 * (~address & (Word - Size));
	}
	return data;
}

template<u32 Size>
inline u64 N64Cpu::busRead(u32 address)
{
	return ReadPhysical<Size>(address, *this);
}

template<u32 Size>
inline void N64Cpu::busReadBurst(u32 address, u32* data)
{
	if(!machine.Bus.ReadBurst<Size>(address, data)) {
		scc.sysadFrozen = true;
	}
}
