#pragma once
#include "../Pc98Types.h"
#include "Pc98EventQueue.h"
#include "Pc98Debug.h"
struct Pc98Communication;
struct _commng;

struct Pc98PortState;
struct Pc98AddressSpace;
struct Pc98ProcessorState;
struct Pc98System;
struct Pc98Storage;
struct Pc98Floppy;
struct Pc98Ide;
struct Pc98Scsi;
struct Pc98SoundBoard;
struct Pc98Beeper;
struct Pc98VideoMemory;
struct Pc98PaletteState;
struct Pc98Display;
struct Pc98Keyboard;
struct Pc98Calendar;
struct Pc98Mpu;
struct Pc98Smpu;
struct Pc98DisplaySync;
struct Pc98Text;
struct Pc98Bios;
struct Pc98Mixer;
struct Pc98BankMemory;
struct Pc98Motor;
struct Pc98PlugAndPlay;
struct Pc98Serial;
struct Pc98Amd98;
struct Pc98MusicGen;
struct Pc98WaveStar;
struct Pc98SoundRom;

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct
	{
		const char* firmware;
		const char* disk;
		const char* model;
		const char* midi;
		uint32_t multiplier;
		uint32_t memory;
		uint32_t sound;
		int hardDisk;
		int baseClock20;
	} Pc98Boot;

	typedef struct
	{
		uint8_t* ptr;
		int xalign, yalign, width, height;
		unsigned int bpp;
		int extend;
	} Pc98Surface;

	typedef struct Pc98Devices
	{
		Pc98EventQueue events;
		struct _commng* serialPort;
		struct _commng* printer;
		struct _commng* mpuPort;
		struct _commng* smpuPorts[2];
		struct _commng* expansionPorts[2];
		int diskUnits[4];
		uint32_t driveActivity;
		const Pc98Hooks* hooks;
		struct Pc98Communication* communication;
		struct Pc98PortState* io;
		struct Pc98AddressSpace* memory;
		struct Pc98ProcessorState* cpu;
		struct Pc98System* system;
		struct Pc98Storage* storage;
		struct Pc98Floppy* floppy;
		struct Pc98Ide* ide;
		struct Pc98Scsi* scsi;
		struct Pc98SoundBoard* sound;
		struct Pc98Beeper* beep;
		struct Pc98VideoMemory* video;
		struct Pc98PaletteState* palette;
		struct Pc98Display* display;
		struct Pc98Keyboard* keyboard;
		struct Pc98Calendar* rtc;
		struct Pc98Mpu* midi;
		struct Pc98Smpu* smpu;
		struct Pc98DisplaySync* sync;
		struct Pc98Text* text;
		struct Pc98Bios* bios;
		struct Pc98Mixer* mixer;
		struct Pc98BankMemory* bms;
		struct Pc98Motor* motor;
		struct Pc98PlugAndPlay* pnp;
		struct Pc98Serial* serial;
		struct Pc98Amd98* amd;
		struct Pc98MusicGen* music;
		struct Pc98WaveStar* wave;
		struct Pc98SoundRom* rom;
		uint8_t ram[0x200000];
		Pc98Surface surface;
		uint16_t pixels[Pc98Pitch * Pc98Rows];
		int16_t mouseX, mouseY;
		uint8_t buttons, joystick;
		int playing, reverseChannels;
	} Pc98Devices;

	extern Pc98Devices* pc98;

	Pc98Devices* Pc98AllocateBoard(void);
	void Pc98FreeBoard(Pc98Devices* board);
	void Pc98BindBoard(Pc98Devices* board);
	int Pc98Initialize(const Pc98Boot* boot, Pc98Devices* devices);
	void Pc98Terminate(void);
	void Pc98ResetHardware(void);
	int Pc98FlushDisks(void);
	int Pc98FlushFloppy(void);
	int Pc98FloppyProtected(int drive);
	int Pc98HardDiskReady(void);
	int Pc98HardDiskProtected(void);
	int Pc98InsertFloppy(int drive, const char* path, int writeProtect);
	const char* Pc98CdDataPath(void);
	int Pc98InsertCd(const char* path);
	void Pc98SendKey(uint8_t key, int pressed);

	void Pc98BeginFrame(void);
	int Pc98ExecuteSlice(void);
	int Pc98EndFrame(struct Pc98Frame* frame);
	void Pc98CopyAudio(struct Pc98Frame* frame);
	void Pc98CopyVideo(struct Pc98Frame* frame);

#ifdef __cplusplus
}
#endif
