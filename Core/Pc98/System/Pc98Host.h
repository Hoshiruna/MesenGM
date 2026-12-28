#pragma once
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C"
{
#endif

	uint32_t Pc98Ticks(void);
	int64_t Pc98FileSeek(FILE* file, int64_t offset, int method);
	void* Pc98FindOverlay(FILE* file);
	void Pc98CloseOverlay(FILE* file);
	int64_t Pc98OverlaySize(void* image);
	int Pc98ResizeOverlay(void* image, int64_t length);
	uint32_t Pc98ReadOverlay(void* image, FILE* file, int64_t offset, void* data, uint32_t count);
	uint32_t Pc98WriteOverlay(void* image, FILE* file, int64_t offset, const void* data, uint32_t count);
	FILE* file_open(const char* path);
	FILE* file_open_rb(const char* path);
	FILE* file_open_rw(const char* path);
	FILE* file_create(const char* path);

#ifdef __cplusplus
}
#endif
