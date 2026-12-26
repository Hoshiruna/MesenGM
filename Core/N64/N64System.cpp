// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "pch.h"
#include "N64/N64System.h"
namespace
{
	struct FrameDevices final
	{
		N64System& machine;
		bool FrameComplete() const
		{
			return machine.Graphics.FrameReady;
		}

		int64_t ExecuteCpu()
		{
			return machine.Processors.ExecuteCpu();
		}

		void ClockPeripherals(int64_t clocks)
		{
			// Subtract first because a device can inspect another device's clock.
			machine.Graphics.DpClock -= clocks;
			machine.Graphics.AdvanceVi(clocks);
			machine.Ai.Advance(clocks);
			machine.Processors.AdvanceRsp(clocks);
			machine.Graphics.AdvanceRdp();
			if(machine.Pif.Advance(clocks)) {
				machine.Processors.RequestNmi();
			}
		}

		void Dispatch(N64Event event)
		{
			switch(event) {
				case N64Event::RspDma: return machine.Processors.CompleteRspDma();
				case N64Event::PiDmaRead:
				case N64Event::PiDmaWrite: return machine.Pi.FinishDma();
				case N64Event::PiBusWrite: return machine.Pi.FinishWrite();
				case N64Event::SiDmaRead:
				case N64Event::SiDmaWrite:
				case N64Event::SiBusWrite: return machine.Si.Complete(event);
			}
		}

		void ClockTimer(int64_t clocks)
		{
			machine.Processors.SetRcpInterrupt(machine.Bus.Interrupts.IsAsserted());
			machine.Processors.AdvanceTimer(static_cast<uint32_t>(clocks));
		}

		void EndFrame()
		{
			machine.Graphics.FrameReady = false;
		}
	};
}

uint32_t N64System::RunFrame()
{
	FrameDevices devices { *this };
	return RunFrame(devices);
}
