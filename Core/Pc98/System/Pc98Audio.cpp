// Synchronous PC-98 mixer, derived from NP2kai sound/sound.c. See ../Licenses.
#include "compiler.h"
#include <cpucore.h>
#include <pccore.h>
#include <sound/sound.h>
#include <sound/beep.h>

namespace
{
	class Pc98Audio final
	{
		Pc98Mixer& _mixer;
		SOUNDCFG& _clock;

	public:
		explicit Pc98Audio(Pc98Mixer& mixer) : _mixer(mixer), _clock(mixer.soundcfg) {}

		void ChangeClock()
		{
			if(_clock.rate < 25 || pc98->system->timing.realclock < 6400) {
				return;
			}
			// The FM and beeper generators use the same scaled ratio to locate samples.
			UINT clocks = pc98->system->timing.realclock / 25;
			UINT hz = _clock.rate / 25;
			const UINT limit = (1u << 24) / (clocks >> 8);
			while(hz > limit) {
				clocks = (clocks + 1) / 2;
				hz = (hz + 1) / 2;
			}
			_clock.hzbase = hz;
			_clock.clockbase = clocks;
			_clock.minclock = 2 * clocks / hz;
			_clock.lastclock = CPU_CLOCK;
		}

		void Sync()
		{
			if(!_clock.clockbase || !_clock.hzbase) {
				return;
			}
			const UINT32 elapsed = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK - _clock.lastclock;
			if(elapsed < _clock.minclock) {
				return;
			}
			const UINT32 frames = UINT32(UINT64(elapsed) * _clock.hzbase / _clock.clockbase);
			if(!frames) {
				return;
			}
			const UINT remaining = Pc98AudioFrames - _mixer.count;
			const UINT count = MIN(frames, remaining);
			if(count) {
				auto output = _mixer.samples + 2 * _mixer.count;
				memset(output, 0, count * 2 * sizeof(SINT32));
				for(UINT i = 0; i < _mixer.sources; i++) {
					auto& source = _mixer.callbacks[i];
					source.cbfn(source.hdl, output, count);
				}
				_mixer.count += count;
			}
			_clock.lastclock += UINT32(UINT64(frames) * _clock.clockbase / _clock.hzbase);
			beep_eventreset();
		}

		void Drain(Pc98Frame& frame)
		{
			frame.samples = pc98->playing ? _mixer.count : 0;
			const UINT swap = pc98->reverseChannels ? 1 : 0;
			for(UINT i = 0; i < frame.samples * 2; i++) {
				const auto sample = _mixer.samples[i ^ swap];
				const auto limited = sample > 32767 ? 32767 : sample;
				frame.audio[i] = static_cast<SINT16>(limited < -32768 ? -32768 : limited);
			}
			_mixer.count = 0;
		}
	};
}

BRESULT sound_create(UINT rate, UINT)
{
	if(rate != Pc98Rate) {
		return FAILURE;
	}
	auto& mixer = *pc98->mixer;
	mixer.soundcfg = {};
	mixer.soundcfg.rate = rate;
	mixer.sources = mixer.count = 0;
	pc98->playing = TRUE;
	pc98->reverseChannels = FALSE;
	Pc98Audio(mixer).ChangeClock();
	return SUCCESS;
}

void sound_destroy()
{
	pc98->mixer->sources = pc98->mixer->count = 0;
	pc98->mixer->soundcfg = {};
	pc98->playing = FALSE;
}

void sound_reset()
{
	auto& mixer = *pc98->mixer;
	mixer.sources = mixer.count = 0;
	mixer.soundcfg.lastclock = CPU_CLOCK;
	pc98->playing = TRUE;
	beep_eventreset();
}

void sound_streamregist(void* handle, SOUNDCB callback)
{
	auto& mixer = *pc98->mixer;
	if(callback && mixer.sources < STREAM_CBMAX) {
		mixer.callbacks[mixer.sources++] = { handle, callback };
	}
}

void sound_changeclock()
{
	Pc98Audio(*pc98->mixer).ChangeClock();
}
void sound_sync()
{
	Pc98Audio(*pc98->mixer).Sync();
}
void Pc98CopyAudio(Pc98Frame* frame)
{
	Pc98Audio(*pc98->mixer).Drain(*frame);
}
