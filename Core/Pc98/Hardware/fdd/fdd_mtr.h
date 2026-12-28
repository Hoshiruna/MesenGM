#pragma once

struct Pc98Motor {
	int busy;
	UINT8 head[4];
};

#ifdef __cplusplus
extern "C" {
#endif

void fdbiosout(NEVENTITEM item);
void fddmtr_initialize(void);
void fddmtr_seek(REG8 drive, REG8 cylinder, UINT size);

#ifdef __cplusplus
}
#endif
