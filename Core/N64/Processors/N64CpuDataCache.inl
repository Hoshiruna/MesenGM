// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
bool N64Cpu::DataCache::Line::hit(u32 address) const
{
	return valid && tag == (address & ~0x0000'0fff);
}

void N64Cpu::DataCache::Line::fill(u32 address, N64Cpu& owner)
{
	owner.step(40 * 2);
	valid = 1;
	dirty = 0;
	tag = address & ~0x0000'0fff;
	fillPc = owner.ipu.pc;
	owner.busReadBurst<DCache>(tag | index, words);
}

void N64Cpu::DataCache::Line::writeBack(N64Cpu& owner)
{
	owner.step(40 * 2);
	dirty = 0;
	owner.busWriteBurst<DCache>(tag | index, words);
}

auto N64Cpu::DataCache::line(u32 vaddr) -> Line&
{
	return lines[vaddr >> 4 & 0x1ff];
}

template<u32 Size>
u64 N64Cpu::DataCache::Line::read(u32 address) const
{
	if constexpr(Size == Byte) {
		return bytes[address >> 0 & 15 ^ 3];
	}
	if constexpr(Size == Half) {
		return halfs[address >> 1 & 7 ^ 1];
	}
	if constexpr(Size == Word) {
		return words[address >> 2 & 3 ^ 0];
	}
	if constexpr(Size == Dual) {
		u64 upper = words[address >> 2 & 2 | 0];
		u64 lower = words[address >> 2 & 2 | 1];
		return upper << 32 | lower << 0;
	}
}

template<u32 Size>
void N64Cpu::DataCache::Line::write(u32 address, u64 data, N64Cpu& owner)
{
	if constexpr(Size == Byte) {
		bytes[address >> 0 & 15 ^ 3] = static_cast<u8>(data);
	}
	if constexpr(Size == Half) {
		halfs[address >> 1 & 7 ^ 1] = static_cast<u16>(data);
	}
	if constexpr(Size == Word) {
		words[address >> 2 & 3 ^ 0] = static_cast<u32>(data);
	}
	if constexpr(Size == Dual) {
		words[address >> 2 & 2 | 0] = data >> 32;
		words[address >> 2 & 2 | 1] = data >> 0;
	}
	dirty |= ((1 << Size) - 1) << (address & 0xF);
	dirtyPc = owner.ipu.pc;
}

template<u32 Size>
u64 N64Cpu::DataCache::read(u32 vaddr, u32 address)
{
	auto& line = this->line(vaddr);
	if(!line.hit(address)) {
		if(line.valid && line.dirty) {
			line.writeBack(owner);
		}
		line.fill(address, owner);
	} else {
		owner.step(1 * 2);
	}
	return line.read<Size>(address);
}

template<u32 Size>
void N64Cpu::DataCache::write(u32 vaddr, u32 address, u64 data)
{
	auto& line = this->line(vaddr);
	if(!line.hit(address)) {
		if(line.valid && line.dirty) {
			line.writeBack(owner);
		}
		line.fill(address, owner);
	} else {
		owner.step(1 * 2);
	}
	line.write<Size>(address, data, owner);
}

void N64Cpu::DataCache::power(bool reset)
{
	u32 index = 0;
	for(auto& line : lines) {
		line.valid = 0;
		line.dirty = 0;
		line.tag = 0;
		line.index = index++ << 4 & 0xff0;
		for(auto& word : line.words) {
			word = 0;
		}
	}
}

template void N64Cpu::DataCache::Line::write<Byte>(u32 address, u64 data, N64Cpu& owner);
