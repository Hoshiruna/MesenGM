#pragma once
#include "../Pc98Types.h"

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct
	{
		void* context;
		void (*instruction)(void*);
		void (*access)(void*, uint32_t, uint32_t, int, int, int);
	} Pc98Hooks;

	void Pc98ReadRegisters(Pc98Registers* regs);
	uint8_t* Pc98Font(void);
	uint8_t* Pc98Palette(uint32_t* length);
	int Pc98Decode(uint32_t address, char* text, int capacity, uint8_t* bytes);
	void Pc98Bus(uint32_t address, uint32_t value, int width, int write, int port);

#ifdef __cplusplus
}
#endif
