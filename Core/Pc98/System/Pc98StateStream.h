#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct Pc98StateStream Pc98StateStream;

	uint32_t state_read(Pc98StateStream* stream, void* data, uint32_t size);
	uint32_t state_write(Pc98StateStream* stream, const void* data, uint32_t size);
	uint32_t state_remaining(const Pc98StateStream* stream);
	long state_seek(Pc98StateStream* stream, long offset);

	int Pc98SaveDevices(Pc98StateStream* stream);
	int Pc98CheckDevices(Pc98StateStream* stream);
	int Pc98LoadDevices(Pc98StateStream* stream);

#ifdef __cplusplus
}
#endif
