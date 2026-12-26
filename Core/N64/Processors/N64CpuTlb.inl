// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.

auto N64Cpu::TLB::load(u64 vaddr, const Entry& entry, bool noExceptions) -> std::optional<Match>
{
	if(!entry.globals && entry.addressSpaceID != self.scc.tlb.addressSpaceID) {
		return std::nullopt;
	}
	if((vaddr & entry.addressMaskHi) != entry.virtualAddress) {
		return std::nullopt;
	}
	if(vaddr >> 62 != entry.region) {
		return std::nullopt;
	}
	bool lo = vaddr & entry.addressSelect;
	if(!entry.valid[lo]) {
		if(noExceptions) {
			return Match { false };
		}

		self.AddressException(vaddr);

		self.exception.tlbLoadInvalid();
		return Match { false };
	}
	physicalAddress = static_cast<u32>(entry.physicalAddress[lo] + (vaddr & entry.addressMaskLo));

	return Match { true, entry.cacheAlgorithm[lo] != 2, physicalAddress };
}

auto N64Cpu::TLB::load(u64 vaddr, bool noExceptions) -> Match
{
	for(auto& entry : this->tlbCache.entry) {
		if(!entry.entry) {
			continue;
		}
		if(auto match = load(vaddr, *entry.entry, noExceptions)) {
			entry.frequency++;
			return *match;
		}
	}

	for(auto& entry : this->entry) {
		if(auto match = load(vaddr, entry, noExceptions)) {
			this->tlbCache.insert(entry);
			return *match;
		}
	}

	if(noExceptions) {
		return { false };
	}

	self.AddressException(vaddr);

	self.exception.tlbLoadMiss();
	return { false };
}

// Fast(er) version of load for recompiler icache lookups
// avoids exceptions/debug checks
auto N64Cpu::TLB::loadFast(u64 vaddr) -> Match
{
	for(auto& entry : this->entry) {
		if(!entry.globals && entry.addressSpaceID != self.scc.tlb.addressSpaceID) {
			continue;
		}
		if((vaddr & entry.addressMaskHi) != entry.virtualAddress) {
			continue;
		}
		if(vaddr >> 62 != entry.region) {
			continue;
		}
		bool lo = vaddr & entry.addressSelect;
		if(!entry.valid[lo]) {
			return { false, 0, 0 };
		}
		physicalAddress = static_cast<u32>(entry.physicalAddress[lo] + (vaddr & entry.addressMaskLo));
		return { true, entry.cacheAlgorithm[lo] != 2, physicalAddress };
	}

	return { false, 0, 0 };
}

auto N64Cpu::TLB::store(u64 vaddr, const Entry& entry) -> std::optional<Match>
{
	if(!entry.globals && entry.addressSpaceID != self.scc.tlb.addressSpaceID) {
		return std::nullopt;
	}
	if((vaddr & entry.addressMaskHi) != entry.virtualAddress) {
		return std::nullopt;
	}
	if(vaddr >> 62 != entry.region) {
		return std::nullopt;
	}
	bool lo = vaddr & entry.addressSelect;
	if(!entry.valid[lo]) {
		self.AddressException(vaddr);

		self.exception.tlbStoreInvalid();
		return Match { false };
	}
	if(!entry.dirty[lo]) {
		self.AddressException(vaddr);

		self.exception.tlbModification();
		return Match { false };
	}
	physicalAddress = static_cast<u32>(entry.physicalAddress[lo] + (vaddr & entry.addressMaskLo));

	return Match { true, entry.cacheAlgorithm[lo] != 2, physicalAddress };
}

auto N64Cpu::TLB::store(u64 vaddr) -> Match
{
	for(auto& entry : this->tlbCache.entry) {
		if(!entry.entry) {
			continue;
		}
		if(auto match = store(vaddr, *entry.entry)) {
			entry.frequency++;
			return *match;
		}
	}

	for(auto& entry : this->entry) {
		if(auto match = store(vaddr, entry)) {
			this->tlbCache.insert(entry);
			return *match;
		}
	}

	self.AddressException(vaddr);

	self.exception.tlbStoreMiss();
	return { false };
}

void N64Cpu::TLB::Entry::synchronize()
{
	pageMask = pageMask & (0b101010101010 << 13);
	pageMask |= pageMask >> 1;
	globals = global[0] && global[1];
	addressMaskHi = ~(Register<40>)(pageMask | 0x1fff);
	addressMaskLo = (pageMask | 0x1fff) >> 1;
	addressSelect = addressMaskLo + 1;
	physicalAddress[0] &= 0xffff'ffff;
	physicalAddress[1] &= 0xffff'ffff;
	virtualAddress &= addressMaskHi;
	global[0] = global[1] = globals;
}
