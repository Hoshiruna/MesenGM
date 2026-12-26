// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
void N64Rsp::MFC0(r32& rt, u8 rd)
{
	if((rd & 8) == 0) {
		rt.u32 = ReadRegister((rd & 7) << 2, *this);
	}
	if((rd & 8) != 0) {
		rt.u32 = machine.Graphics.ReadDp((rd & 7) << 2, clock);
	}
}

void N64Rsp::MTC0(cr32& rt, u8 rd)
{
	if((rd & 8) == 0) {
		WriteRegister((rd & 7) << 2, rt.u32, *this);
	}
	if((rd & 8) != 0) {
		machine.Graphics.WriteDp((rd & 7) << 2, rt.u32, clock);
	}
}
