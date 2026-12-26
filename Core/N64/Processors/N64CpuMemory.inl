// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
//32-bit segments

auto N64Cpu::kernelSegment32(u32 vaddr) const -> Context::Segment
{
	if(vaddr <= 0x7fff'ffff) {
		return Context::Segment::Mapped; //kuseg
	}
	if(vaddr <= 0x9fff'ffff) {
		return Context::Segment::Cached; //kseg0
	}
	if(vaddr <= 0xbfff'ffff) {
		return Context::Segment::Direct; //kseg1
	}
	if(vaddr <= 0xdfff'ffff) {
		return Context::Segment::Mapped; //ksseg
	}
	if(vaddr <= 0xffff'ffff) {
		return Context::Segment::Mapped; //kseg3
	}
	std::abort();
}

auto N64Cpu::supervisorSegment32(u32 vaddr) const -> Context::Segment
{
	if(vaddr <= 0x7fff'ffff) {
		return Context::Segment::Mapped; //suseg
	}
	if(vaddr <= 0xbfff'ffff) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xdfff'ffff) {
		return Context::Segment::Mapped; //sseg
	}
	if(vaddr <= 0xffff'ffff) {
		return Context::Segment::Unused;
	}
	std::abort();
}

auto N64Cpu::userSegment32(u32 vaddr) const -> Context::Segment
{
	if(vaddr <= 0x7fff'ffff) {
		return Context::Segment::Mapped; //useg
	}
	if(vaddr <= 0xffff'ffff) {
		return Context::Segment::Unused;
	}
	std::abort();
}

//64-bit segments

auto N64Cpu::kernelSegment64(u64 vaddr) const -> Context::Segment
{
	if(vaddr <= 0x0000'00ff'ffff'ffffull) {
		return Context::Segment::Mapped; //xkuseg
	}
	if(vaddr <= 0x3fff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0x4000'00ff'ffff'ffffull) {
		return Context::Segment::Mapped; //xksseg
	}
	if(vaddr <= 0x7fff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0x8000'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0x87ff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0x8800'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0x8fff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0x9000'0000'ffff'ffffull) {
		return Context::Segment::Direct32; //xkphys*
	}
	if(vaddr <= 0x97ff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0x9800'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0x9fff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xa000'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0xa7ff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xa800'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0xafff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xb000'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0xb7ff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xb800'0000'ffff'ffffull) {
		return Context::Segment::Cached32; //xkphys*
	}
	if(vaddr <= 0xbfff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xc000'00ff'7fff'ffffull) {
		return Context::Segment::Mapped; //xkseg
	}
	if(vaddr <= 0xffff'ffff'7fff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xffff'ffff'9fff'ffffull) {
		return Context::Segment::Cached; //ckseg0
	}
	if(vaddr <= 0xffff'ffff'bfff'ffffull) {
		return Context::Segment::Direct; //ckseg1
	}
	if(vaddr <= 0xffff'ffff'dfff'ffffull) {
		return Context::Segment::Mapped; //ckseg2
	}
	if(vaddr <= 0xffff'ffff'ffff'ffffull) {
		return Context::Segment::Mapped; //ckseg3
	}
	std::abort();
}

auto N64Cpu::supervisorSegment64(u64 vaddr) const -> Context::Segment
{
	if(vaddr <= 0x0000'00ff'ffff'ffffull) {
		return Context::Segment::Mapped; //xsuseg
	}
	if(vaddr <= 0x3fff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0x4000'00ff'ffff'ffffull) {
		return Context::Segment::Mapped; //xsseg
	}
	if(vaddr <= 0xffff'ffff'bfff'ffffull) {
		return Context::Segment::Unused;
	}
	if(vaddr <= 0xffff'ffff'dfff'ffffull) {
		return Context::Segment::Mapped; //csseg
	}
	if(vaddr <= 0xffff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	std::abort();
}

auto N64Cpu::userSegment64(u64 vaddr) const -> Context::Segment
{
	if(vaddr <= 0x0000'00ff'ffff'ffffull) {
		return Context::Segment::Mapped; //xuseg
	}
	if(vaddr <= 0xffff'ffff'ffff'ffffull) {
		return Context::Segment::Unused;
	}
	std::abort();
}

//

auto N64Cpu::segment(u64 vaddr) -> Context::Segment
{
	auto segment = context.segment[vaddr >> 29 & 7];
	if((context.bits == 32)) {
		return (Context::Segment)segment;
	}
	switch(segment) {
		case Context::Segment::Kernel64:
			return kernelSegment64(vaddr);
		case Context::Segment::Supervisor64:
			return supervisorSegment64(vaddr);
		case Context::Segment::User64:
			return userSegment64(vaddr);
	}
	std::abort();
}

auto N64Cpu::Translate(u64 vaddr) -> std::optional<u64>
{
	if(AlignmentError<Word>(vaddr, false)) {
		return std::nullopt;
	}
	switch(segment(vaddr)) {
		case Context::Segment::Unused:
			AddressException(vaddr);
			exception.addressLoad();
			return std::nullopt;
		case Context::Segment::Mapped:
			if(auto match = tlb.load(vaddr)) {
				return match.address & context.physMask;
			}
			AddressException(vaddr);
			return std::nullopt;
		case Context::Segment::Cached:
		case Context::Segment::Direct:
			return vaddr & 0x1fff'ffff;
		case Context::Segment::Cached32:
		case Context::Segment::Direct32:
			return vaddr & 0xffff'ffff;
	}
	std::abort();
}

// Fast(er) version of Translate for icache lookups
// avoids handling unmapped regions/exceptions as these should have already
// been handled by instruction fetch, also ignores tlb match failure
u64 N64Cpu::TranslateFast(u64 vaddr)
{
	// Assume address space is mapped into pages that are 4kb in size
	// If we have a cached physical address for this page, use it
	// This cache is purged on any writes to the TLB so should never become stale
	auto vbase = vaddr >> 12;
	if(devirtualizeCache.vbase == vbase && devirtualizeCache.pbase) {
		auto offset = vaddr & 0xfff;
		return (devirtualizeCache.pbase & ~0xfff) + offset;
	}

	// Cache the physical address of this page for the next call
	devirtualizeCache.vbase = vaddr >> 12;

	switch(segment(vaddr)) {
		case Context::Segment::Mapped: {
			auto match = tlb.loadFast(vaddr);
			return devirtualizeCache.pbase = match.address & context.physMask;
		}
		case Context::Segment::Cached:
		case Context::Segment::Direct:
			return devirtualizeCache.pbase = vaddr & 0x1fff'ffff;
		case Context::Segment::Cached32:
		case Context::Segment::Direct32:
			return devirtualizeCache.pbase = vaddr & 0xffff'ffff;
	}
	return devirtualizeCache.pbase = 0;
}

auto N64Cpu::fetch(u64 vaddr) -> std::optional<u32>
{
	if(AlignmentError<Word>(vaddr, false)) {
		return std::nullopt;
	}
	switch(segment(vaddr)) {
		case Context::Segment::Unused:
			step(1 * 2);
			AddressException(vaddr);
			exception.addressLoad();
			return std::nullopt;
		case Context::Segment::Mapped:
			if(auto match = tlb.load(vaddr)) {
				if(match.cache) {
					return icache.fetch(static_cast<u32>(vaddr), static_cast<u32>(match.address & context.physMask), *this);
				}
				step(1 * 2);
				return static_cast<u32>(busRead<Word>(match.address & context.physMask));
			}
			step(1 * 2);
			AddressException(vaddr);
			return std::nullopt;
		case Context::Segment::Cached:
			return icache.fetch(static_cast<u32>(vaddr), static_cast<u32>(vaddr & 0x1fff'ffff), *this);
		case Context::Segment::Cached32:
			return icache.fetch(static_cast<u32>(vaddr), static_cast<u32>(vaddr & 0xffff'ffff), *this);
		case Context::Segment::Direct:
			step(1 * 2);
			return static_cast<u32>(busRead<Word>(vaddr & 0x1fff'ffff));
		case Context::Segment::Direct32:
			step(1 * 2);
			return static_cast<u32>(busRead<Word>(vaddr & 0xffff'ffff));
	}

	std::abort();
}

template<u32 Size>
auto N64Cpu::read(u64 vaddr) -> std::optional<u64>
{
	if(AlignmentError<Size>(vaddr, false)) {
		return std::nullopt;
	}

	switch(segment(vaddr)) {
		case Context::Segment::Unused:
			step(1 * 2);
			AddressException(vaddr);
			exception.addressLoad();
			return std::nullopt;
		case Context::Segment::Mapped:
			if(auto match = tlb.load(vaddr)) {
				if(match.cache) {
					return dcache.read<Size>(static_cast<u32>(vaddr), static_cast<u32>(match.address & context.physMask));
				}
				step(1 * 2);
				return busRead<Size>(match.address & context.physMask);
			}
			step(1 * 2);
			AddressException(vaddr);
			return std::nullopt;
		case Context::Segment::Cached:
			return dcache.read<Size>(static_cast<u32>(vaddr), static_cast<u32>(vaddr & 0x1fff'ffff));
		case Context::Segment::Cached32:
			return dcache.read<Size>(static_cast<u32>(vaddr), static_cast<u32>(vaddr & 0xffff'ffff));
		case Context::Segment::Direct:
			step(1 * 2);
			return busRead<Size>(vaddr & 0x1fff'ffff);
		case Context::Segment::Direct32:
			step(1 * 2);
			return busRead<Size>(vaddr & 0xffff'ffff);
	}

	std::abort();
}

template<u32 Size>
bool N64Cpu::write(u64 vaddr0, u64 data, bool alignedError)
{
	if(alignedError && AlignmentError<Size>(vaddr0, true)) {
		return false;
	}
	u64 vaddr = vaddr0 & ~((u64)Size - 1);

	switch(segment(vaddr)) {
		case Context::Segment::Unused:
			step(1 * 2);
			AddressException(vaddr0);
			exception.addressStore();
			return false;
		case Context::Segment::Mapped:
			if(auto match = tlb.store(vaddr)) {
				if(match.cache) {
					return dcache.write<Size>(static_cast<u32>(vaddr), static_cast<u32>(match.address & context.physMask), data), true;
				}
				step(1 * 2);
				return busWrite<Size>(match.address & context.physMask, data), true;
			}
			step(1 * 2);
			AddressException(vaddr0);
			return false;
		case Context::Segment::Cached:
			return dcache.write<Size>(static_cast<u32>(vaddr), static_cast<u32>(vaddr & 0x1fff'ffff), data), true;
		case Context::Segment::Cached32:
			return dcache.write<Size>(static_cast<u32>(vaddr), static_cast<u32>(vaddr & 0xffff'ffff), data), true;
		case Context::Segment::Direct:
			step(1 * 2);
			return busWrite<Size>(vaddr & 0x1fff'ffff, data), true;
		case Context::Segment::Direct32:
			step(1 * 2);
			return busWrite<Size>(vaddr & 0xffff'ffff, data), true;
	}

	std::abort();
}

template<u32 Size>
bool N64Cpu::AlignmentError(u64 vaddr, bool write)
{
	if constexpr(Accuracy::CPU::AddressErrors) {
		if((vaddr & Size - 1)) {
			step(1 * 2);
			AddressException(vaddr);
			if(write) {
				exception.addressStore();
			} else {
				exception.addressLoad();
			}
			return true;
		}
		if(context.bits == 32 && ((s32)vaddr != vaddr)) {
			step(1 * 2);
			AddressException(vaddr);
			if(write) {
				exception.addressStore();
			} else {
				exception.addressLoad();
			}
			return true;
		}
	}
	return false;
}

void N64Cpu::AddressException(u64 vaddr)
{
	scc.badVirtualAddress = vaddr;
	scc.tlb.virtualAddress.bit(13, 39) = vaddr >> 13;
	scc.tlb.region = vaddr >> 62;
	scc.context.badVirtualAddress = vaddr >> 13;
	scc.xcontext.badVirtualAddress = vaddr >> 13;
	scc.xcontext.region = vaddr >> 62;
}
