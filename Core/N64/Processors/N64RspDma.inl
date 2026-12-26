// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
void N64Rsp::StartDma(void)
{
	if(dma.busy.any()) {
		return;
	}
	if(dma.full.any()) {
		dma.current = dma.pending;
		dma.busy = dma.full;
		dma.full = { 0, 0 };
		machine.Scheduler.Schedule(N64Event::RspDma, (dma.current.length + 8) / 8 * 3);
	}
}

void N64Rsp::CompleteDma()
{
	auto& region = !dma.current.pbusRegion ? dmem : imem;

	if(dma.busy.read) {
		if constexpr(Accuracy::RSP::Recompiler) {
			if(dma.current.pbusRegion) {
				recompiler.Invalidate(dma.current.pbusAddress, dma.current.length + 8);
			}
		}
		for(u32 i = 0; i <= dma.current.length; i += 8) {
			u64 data = machine.Bus.Ram.Read<Dual>(dma.current.dramAddress);
			region.Write<Dual>(dma.current.pbusAddress, data);
			dma.current.dramAddress += 8;
			dma.current.pbusAddress += 8;
		}
	}
	if(dma.busy.write) {
		for(u32 i = 0; i <= dma.current.length; i += 8) {
			u64 data = region.Read<Dual>(dma.current.pbusAddress);
			machine.Processors.InvalidateCode(dma.current.dramAddress, 8);
			machine.Bus.Ram.Write<Dual>(dma.current.dramAddress, data);
			dma.current.dramAddress += 8;
			dma.current.pbusAddress += 8;
		}
	}

	if(dma.current.count) {
		dma.current.count -= 1;
		dma.current.dramAddress += dma.current.skip;
		machine.Scheduler.Schedule(N64Event::RspDma, (dma.current.length + 8) / 8 * 3);
	} else {
		dma.busy = { 0, 0 };
		dma.current.length = 0xFF8;
		StartDma();
	}
}
