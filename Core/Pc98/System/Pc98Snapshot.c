#include "compiler.h"
#include <pccore.h>
#include <keystat.h>
#include <sound/sound.h>
#include <sound/beep.h>
#include <statsave.h>

// Store elapsed time so that a long pause or a new host session does not
// count towards a key repeat.
typedef struct
{
	UINT8 keys[sizeof(pc98->keyboard->keyrepeat_buf)];
	UINT32 count;
	UINT32 delay;
	UINT32 elapsed;
} RepeatState;

int Pc98SaveRepeat(STFLAGH state)
{
	const struct Pc98Keyboard* keyboard = pc98->keyboard;
	RepeatState repeat = { 0 };
	repeat.count = keyboard->keyrepeat_index;
	if(repeat.count > sizeof(repeat.keys)) {
		return STATFLAG_FAILURE;
	}
	if(repeat.count) {
		memcpy(repeat.keys, keyboard->keyrepeat_buf, repeat.count);
		repeat.delay = keyboard->keyrepeat_delay_flag;
		repeat.elapsed = GETTICK() - (repeat.delay ? keyboard->keyrepeat_delay : keyboard->keyrepeat_interval);
	}
	return statflag_write(state, &repeat, sizeof(repeat));
}

int Pc98LoadRepeat(STFLAGH state)
{
	struct Pc98Keyboard* keyboard = pc98->keyboard;
	RepeatState repeat;
	if(statflag_read(state, &repeat, sizeof(repeat)) != STATFLAG_SUCCESS || repeat.count > sizeof(repeat.keys)) {
		return STATFLAG_FAILURE;
	}
	memcpy(keyboard->keyrepeat_buf, repeat.keys, sizeof(repeat.keys));
	keyboard->keyrepeat_index = repeat.count;
	keyboard->keyrepeat_delay_flag = repeat.delay != 0;
	keyboard->keyrepeat_interval = keyboard->keyrepeat_delay = GETTICK() - repeat.elapsed;
	return STATFLAG_SUCCESS;
}

// The speaker interpolates from the previous sample. Include it and the
// partially assembled word at the write cursor, even when the queue is empty.
static int TransferBeep(STFLAGH state, BOOL saving)
{
	struct Pc98Beeper* speaker = pc98->beep;
	const UINT start = speaker->generator.beep_data_curr_loc;
	const UINT end = speaker->generator.beep_data_load_loc;
	if(start >= BEEPDATACOUNT || end >= BEEPDATACOUNT) {
		return STATFLAG_FAILURE;
	}
	UINT offset = (start + BEEPDATACOUNT - 1) % BEEPDATACOUNT;
	UINT remaining = (end + BEEPDATACOUNT - start) % BEEPDATACOUNT + 2;
	if(remaining > BEEPDATACOUNT) {
		remaining = BEEPDATACOUNT;
	}
	while(remaining) {
		const UINT count = MIN(remaining, BEEPDATACOUNT - offset);
		UINT16* data = speaker->beep_data + offset;
		UINT32* time = speaker->beep_time + offset;
		int result;
		if(saving) {
			result = statflag_write(state, data, count * sizeof(*data));
			result |= statflag_write(state, time, count * sizeof(*time));
		} else {
			result = statflag_read(state, data, count * sizeof(*data));
			result |= statflag_read(state, time, count * sizeof(*time));
		}
		if(result != STATFLAG_SUCCESS) {
			return STATFLAG_FAILURE;
		}
		remaining -= count;
		offset = 0;
	}
	return STATFLAG_SUCCESS;
}
int Pc98SaveBeep(STFLAGH state)
{
	return TransferBeep(state, TRUE);
}
int Pc98LoadBeep(STFLAGH state)
{
	return TransferBeep(state, FALSE);
}
