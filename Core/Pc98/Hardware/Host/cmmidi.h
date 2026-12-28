#ifndef	PC98_CMMIDI_H__
#define	PC98_CMMIDI_H__

// ---- com manager midi for unix


enum {
	MIDI_MT32 = 0,
	MIDI_CM32L,
	MIDI_CM64,
	MIDI_CM300,
	MIDI_CM500LA,
	MIDI_CM500GS,
	MIDI_SC55,
	MIDI_SC88,
	MIDI_LA,
	MIDI_GM,
	MIDI_GS,
	MIDI_XG,
	MIDI_OTHER
};

extern const char cmmidi_midiout_device[];
extern const char cmmidi_midiin_device[];

extern const char *cmmidi_mdlname[];

void cmmidi_initailize(void);
COMMNG cmmidi_create(const UINT device, const char *midiout, const char *midiin, const char *module);

#endif	/* PC98_CMMIDI_H__ */
