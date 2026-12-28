#pragma once
#include "pch.h"
#include "miniz.h"

class CompressionHelper
{
public:
	static void Compress(const vector<uint8_t>& data, int compressionLevel, vector<uint8_t>& output)
	{
		unsigned long compressedSize = compressBound((unsigned long)data.size());
		unique_ptr<uint8_t[]> compressedData(new uint8_t[compressedSize]);
		if(compress2(compressedData.get(), &compressedSize, data.data(), (unsigned long)data.size(), compressionLevel) != MZ_OK) {
			return;
		}

		uint32_t size = (uint32_t)compressedSize;
		uint32_t originalSize = (uint32_t)data.size();
		output.insert(output.end(), (char*)&originalSize, (char*)&originalSize + sizeof(uint32_t));
		output.insert(output.end(), (char*)&size, (char*)&size + sizeof(uint32_t));
		output.insert(output.end(), compressedData.get(), compressedData.get() + compressedSize);
	}

	static bool Decompress(vector<uint8_t>& input, vector<uint8_t>& output, uint32_t expectedSize = 0)
	{
		if(input.size() < sizeof(uint32_t) * 2) {
			return false;
		}

		uint32_t decompressedSize;
		uint32_t compressedSize;

		memcpy(&decompressedSize, input.data(), sizeof(uint32_t));
		memcpy(&compressedSize, input.data() + sizeof(uint32_t), sizeof(uint32_t));

		// Only internal rewind blocks have an independently recorded, trusted size.
		if(compressedSize != input.size() - 2 * sizeof(uint32_t) ||
			(expectedSize ? decompressedSize != expectedSize : (decompressedSize >= 10 * 1024 * 1024 || compressedSize >= 10 * 1024 * 1024))) {
			return false;
		}

		output.resize(decompressedSize, 0);

		unsigned long decompSize = decompressedSize;
		if(uncompress(output.data(), &decompSize, input.data() + sizeof(uint32_t) * 2, (unsigned long)input.size() - sizeof(uint32_t) * 2) != MZ_OK || decompSize != decompressedSize) {
			return false;
		}

		return true;
	}
};