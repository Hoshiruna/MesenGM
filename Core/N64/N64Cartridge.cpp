#include "pch.h"
#include "N64/N64Cartridge.h"
#include "Shared/Interfaces/IConsole.h"
#include <string_view>

namespace
{
	constexpr size_t BootBlockSize = 0x1000;
	// The PI cartridge window ends where the PIF starts.
	constexpr size_t MaxRomSize = 0x1FC00000 - 0x10000000;
	constexpr std::string_view PalCountryCodes = "DFILPSUXY";

	uint32_t ReadWord(const uint8_t* data)
	{
		return (uint32_t(data[0]) << 24) | (uint32_t(data[1]) << 16) | (uint32_t(data[2]) << 8) | data[3];
	}

	string ReadTitle(const uint8_t* header)
	{
		string title;
		for(size_t i = 0x20; i < 0x34 && header[i]; i++) {
			if(header[i] < 0x20 || header[i] > 0x7E) {
				return {};
			}
			title += static_cast<char>(header[i]);
		}
		while(!title.empty() && title.back() == ' ') {
			title.pop_back();
		}
		return title;
	}

	// Adapted from ares v139, mia/medium/nintendo-64.cpp (ISC, Core/N64/LICENSE.ares).
	// IPL2 checks the 1008 words of IPL3 using the seed supplied by the cartridge CIC.
	uint32_t RotateLeft(uint32_t value, uint32_t shift)
	{
		shift &= 31;
		return (value << shift) | (value >> ((32 - shift) & 31));
	}

	uint32_t RotateRight(uint32_t value, uint32_t shift)
	{
		return RotateLeft(value, 32 - (shift & 31));
	}

	uint32_t Mix(uint32_t value, uint32_t multiplier, uint32_t fallback)
	{
		uint64_t product = uint64_t(value) * (multiplier ? multiplier : fallback);
		uint32_t difference = uint32_t(product >> 32) - uint32_t(product);
		return difference ? difference : value;
	}

	uint64_t Ipl2Checksum(const uint8_t* ipl3, uint32_t seed)
	{
		constexpr uint32_t WordCount = (BootBlockSize - 0x40) / 4;
		constexpr uint32_t Multiplier = 0x6C078965;
		uint32_t state[16];
		uint32_t word = ReadWord(ipl3);
		std::fill_n(state, 16, (Multiplier * seed + 1) ^ word);

		uint32_t next = word;
		for(uint32_t i = 1; i <= WordCount; i++) {
			uint32_t previous = word;
			word = next;
			state[0] += Mix(WordCount - 1 - i, word, i);
			state[1] = Mix(state[1], word, i);
			state[2] ^= word;
			state[3] += Mix(word + 5, Multiplier, i);
			state[4] += RotateRight(word, previous);
			state[5] += RotateLeft(word, previous >> 27);
			state[6] = word < state[6] ? (state[3] + state[6]) ^ (word + i) : (state[4] + word) ^ state[6];
			state[7] = Mix(state[7], RotateLeft(word, previous), i);
			state[8] = Mix(state[8], RotateRight(word, previous >> 27), i);
			state[9] = previous < word ? Mix(state[9], word, i) : state[9] + word;

			if(i == WordCount) {
				break;
			}
			next = ReadWord(ipl3 + i * 4);
			state[10] = Mix(state[10] + word, next, i);
			state[11] = Mix(state[11] ^ word, next, i);
			state[12] += state[8] ^ word;
			state[13] += RotateRight(word, word) + RotateRight(next, next);
			state[14] = Mix(Mix(state[14], RotateRight(word, previous), i), RotateRight(next, word), i);
			state[15] = Mix(Mix(state[15], RotateLeft(word, previous >> 27), i), RotateLeft(next, word >> 27), i);
		}

		uint32_t a = state[0], b = state[0], c = state[0], d = state[0];
		for(uint32_t i = 0; i < 16; i++) {
			word = state[i];
			a += RotateRight(word, word);
			b = word < a ? b + word : Mix(b, word, i);
			c = ((word >> 1) & 1) == (word & 1) ? c + word : Mix(c, word, i);
			d = (word & 1) ? d ^ word : Mix(d, word, i);
		}
		return (uint64_t(Mix(a, b, 16) & 0xFFFF) << 32) | (d ^ c);
	}
}

N64Cic N64Cartridge::DetectCic() const
{
	const uint8_t* ipl3 = Rom.data() + 0x40;
	N64Cic standard { IsPal ? "CIC-NUS-7101" : "CIC-NUS-6102", 0x3F, 0xA536C0F1D859 };
	switch(Ipl2Checksum(ipl3, 0x3F)) {
		case 0x45CC73EE317A: return { "CIC-NUS-6101", 0x3F, 0x45CC73EE317A };
		case 0x44160EC5D9AF: return { "CIC-NUS-7102", 0x3F, 0x44160EC5D9AF };
		case 0xA536C0F1D859: return standard;
	}
	if(Ipl2Checksum(ipl3, 0x78) == 0x586FD4709867) {
		return { IsPal ? "CIC-NUS-7103" : "CIC-NUS-6103", 0x78, 0x586FD4709867 };
	}
	if(Ipl2Checksum(ipl3, 0x91) == 0x8618A45BC2D3) {
		return { IsPal ? "CIC-NUS-7105" : "CIC-NUS-6105", 0x91, 0x8618A45BC2D3, true };
	}
	if(Ipl2Checksum(ipl3, 0x85) == 0x2BBAD4E6EB74) {
		return { IsPal ? "CIC-NUS-7106" : "CIC-NUS-6106", 0x85, 0x2BBAD4E6EB74 };
	}
	if(Ipl2Checksum(ipl3, 0xDD) == 0x083C6C77E0B1) {
		return { "CIC-NUS-5167", 0xDD, 0x083C6C77E0B1 };
	}
	// Match ares for unrecognized boot code, including homebrew.
	return standard;
}

N64SaveMemory N64Cartridge::DetectSaveMemory() const
{
	// Cartridge IDs and revision exceptions from ares v139, mia/medium/nintendo-64.cpp (ISC).
	// Retail headers identify the game, but don't describe its save chip.
	constexpr N64SaveMemory Eeprom4K { N64SaveType::Eeprom, ".eep", 512 };
	constexpr N64SaveMemory Eeprom16K { N64SaveType::Eeprom, ".eep", 2048 };
	constexpr N64SaveMemory Sram { N64SaveType::Sram, ".sra", 32 * 1024 };
	constexpr N64SaveMemory Flash { N64SaveType::Flash, ".fla", 128 * 1024 };
	static constexpr std::string_view FlashIds[] = {
		"CP2", "NAF", "NCC", "NCK", "NDA", "NDP", "NJF", "NKJ", "NM6", "NMQ", "NP3", "NPF", "NPN", "NPO", "NRH", "NSQ", "NT9", "NW4", "NZS"
	};
	static constexpr std::string_view SramIds[] = {
		"CFZ", "CPS", "CZL", "NA2", "NAL", "NB5", "NFZ", "NG6", "NGP", "NHY", "NIB", "NJ5", "NJG", "NKG", "NMF", "NOB", "NP4", "NP6", "NPA", "NPE", "NPM", "NPS", "NRE", "NRI", "NS4", "NSI", "NT3", "NTE", "NUM", "NUT", "NVB", "NVP", "NW2", "NWL", "NWX", "NYW", "NZL"
	};
	static constexpr std::string_view Eeprom16KIds[] = {
		"N3D", "NB7", "NCW", "NCZ", "ND2", "ND6", "NDO", "NEP", "NEV", "NFU", "NGC", "NGT", "NIM", "NM8", "NMV", "NMX", "NNB", "NPD", "NPP", "NR7", "NRZ", "NUB", "NYS"
	};
	static constexpr std::string_view Eeprom4KIds[] = {
		"CLB", "NAB", "NAD", "NAG", "NB6", "NBC", "NBD", "NBH", "NBK", "NBM", "NBN", "NBV", "NCG", "NCH", "NCR", "NCT", "NCU", "NCX", "NDQ", "NDR", "NDU", "NDY", "NEA", "NER", "NF2", "NFG", "NFH", "NFW", "NFX", "NFY", "NGE", "NGL", "NGU", "NGV", "NHA", "NHF", "NHP", "NIC", "NIJ", "NIR", "NJM", "NK2", "NKA", "NKI", "NKT", "NLB", "NLL", "NLR", "NMG", "NMI", "NML", "NMO", "NMR", "NMS", "NMU", "NMW", "NMZ", "NN6", "NNA", "NOS", "NP2", "NPG", "NPT", "NPW", "NPY", "NRA", "NRC", "NRS", "NS3", "NS6", "NSA", "NSC", "NSM", "NSN", "NSS", "NSU", "NSV", "NSW", "NT6", "NTB", "NTC", "NTJ", "NTM", "NTN", "NTP", "NTR", "NTW", "NTX", "NVL", "NVY", "NWC", "NWQ", "NWR", "NWU", "NXO", "NYK"
	};

	std::string_view id(reinterpret_cast<const char*>(Rom.data() + 0x3B), 3);
	bool japan = Rom[0x3E] == 'J';
	uint8_t revision = Rom[0x3F];
	if(id.substr(1) == "ED") {
		// Homebrew using the EverDrive header specifies the chip directly.
		switch(revision >> 4) {
			case 1: return Eeprom4K;
			case 2: return Eeprom16K;
			case 3: return Sram;
			case 5: return Flash;
			case 6: return { N64SaveType::Sram, ".sra", 128 * 1024 };
			default: return {};
		}
	}
	if(id == "NK4") {
		return japan && revision < 2 ? Sram : Eeprom16K;
	}
	if(std::binary_search(std::begin(FlashIds), std::end(FlashIds), id)) {
		return Flash;
	}
	if((japan && id == "N3H") || std::binary_search(std::begin(SramIds), std::end(SramIds), id)) {
		return Sram;
	}
	if((japan && (id == "ND3" || id == "ND4")) || std::binary_search(std::begin(Eeprom16KIds), std::end(Eeprom16KIds), id)) {
		return Eeprom16K;
	}
	if((japan && (id == "NDK" || id == "NWT")) || std::binary_search(std::begin(Eeprom4KIds), std::end(Eeprom4KIds), id)) {
		return Eeprom4K;
	}
	return {};
}

LoadRomResult N64Cartridge::Load(VirtualFile& file)
{
	if(file.GetSize() > MaxRomSize) {
		return LoadRomResult::Failure;
	}

	const auto& data = file.GetData();
	if(data.size() < 4) {
		return LoadRomResult::UnknownType;
	}

	size_t groupSize;
	switch(ReadWord(data.data())) {
		case 0x80371240: groupSize = 1; break; // Z64
		case 0x37804012: groupSize = 2; break; // V64
		case 0x40123780: groupSize = 4; break; // N64
		default: return LoadRomResult::UnknownType;
	}

	if(data.size() < BootBlockSize || data.size() > MaxRomSize || data.size() % groupSize != 0) {
		return LoadRomResult::Failure;
	}

	// Pad the last partial block without changing the bytes supplied by the loader.
	const size_t paddedSize = (data.size() + 7) & ~size_t(7);
	Rom.reserve(paddedSize);
	if(groupSize == 1) {
		Rom = data;
	} else {
		Rom.resize(data.size());
		// Reverse bytes within each pair (V64) or word (N64).
		for(size_t i = 0; i < data.size(); i++) {
			Rom[i] = data[i ^ (groupSize - 1)];
		}
	}
	Rom.resize(paddedSize, 0xFF);

	Title = ReadTitle(Rom.data());
	if(Title.empty()) {
		Title = file.GetFileName();
	}
	IsPal = PalCountryCodes.find(static_cast<char>(Rom[0x3E])) != std::string_view::npos;
	Cic = DetectCic();
	Save = DetectSaveMemory();
	return LoadRomResult::Success;
}
