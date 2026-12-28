#include	<compiler.h>
#include	<joymng.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<cbus/cbuscore.h>
#include	<cbus/board14.h>
#include	<cbus/board26k.h>
#include	<cbus/board86.h>
#include	<cbus/boardx2.h>
#include	<cbus/board118.h>
#include	<cbus/boardws.h>
#include	<cbus/boardspb.h>
#include	<cbus/boardso.h>
#include	<cbus/boardmo.h>
#include	<cbus/boardlol.h>
#include	<cbus/amd98.h>
#include	<cbus/pcm86io.h>
#include	<cbus/cs4231io.h>
#include	<sound/sound.h>
#include	<sound/fmboard.h>
#include	<sound/beep.h>
#include	<sound/soundrom.h>
#include	<generic/keydisp.h>
#include	<keystat.h>


	


static void	(*extfn)(REG8 enable);


// ----


REG8 fmboard_getjoy(POPNA opna)
{
	REG8 ret;

	pc98->sound->rapids ^= 0xf0;											// ver0.28
	ret = 0xff;
	if (!(opna->s.reg[15] & 0x40))
	{
//		ret &= (joymng_getstat() | (s_rapids & 0x30));
		ret &= joymng_getstat();
		if (pc98->system->config.KEY_MODE == 1)
		{
			ret &= keystat_getjoy();
		}
	}
	else
	{
		if (pc98->system->config.KEY_MODE == 2)
		{
			ret &= keystat_getjoy();
		}
	}
	if (pc98->system->config.BTN_RAPID)
	{
		ret |= pc98->sound->rapids;
	}

	// rapidと非rapidを合成								// ver0.28
	ret &= ((ret >> 2) | (~0x30));

	if (pc98->system->config.BTN_MODE)
	{
		UINT8 bit1 = (ret & 0x20) >> 1;					// ver0.28
		UINT8 bit2 = (ret & 0x10) << 1;
		ret = (ret & (~0x30)) | bit1 | bit2;
	}

	// intr 反映して終わり								// ver0.28
	ret &= 0x3f;
	ret |= opna->s.intr;
	return ret;
}

void fmboard_updatevolume(){
	UINT volex = 15;
	UINT i;
	if(pc98->sound->boardId==SOUNDID_WAVESTAR){
		volex = boardws_getfmvolume();
	}
	opngen_setvol(pc98->system->config.vol_fm * volex / 15 * pc98->system->config.vol_master / 100);
	psggen_setvol(pc98->system->config.vol_ssg * volex / 15 * pc98->system->config.vol_master / 100);

	adpcm_setvol(pc98->system->config.vol_adpcm * pc98->system->config.vol_master / 100);
	ymzadpcm_setvol(pc98->system->config.vol_adpcm * pc98->system->config.vol_master / 100);
	for (i = 0; i < OPNA_MAX; i++)
	{
		adpcm_update(&pc98->sound->opna[i].adpcm);
		ymzadpcm_update(&pc98->sound->opna[i].adpcm);
	}

	pcm86gen_setvol(pc98->system->config.vol_pcm * pc98->system->config.vol_master / 100);
	pcm86gen_update();
	
	rhythm_setvol(pc98->system->config.vol_rhythm * volex / 15 * pc98->system->config.vol_master / 100);
	for (i = 0; i < OPNA_MAX; i++)
	{
		rhythm_update(&pc98->sound->opna[i].rhythm);
	}

	oplgen_setvol(pc98->system->config.vol_fm * pc98->system->config.vol_master / 100);
}


// ----

void fmboard_extreg(void (*ext)(REG8 enable)) {

	extfn = ext;
}

void fmboard_extenable(REG8 enable) {

	if (extfn) {
		(*extfn)(enable);
	}
}



// ----

/**
 * Constructor
 */
void fmboard_construct(void)
{
	UINT i;

	for (i = 0; i < NELEMENTS(pc98->sound->opna); i++)
	{
		opna_construct(&pc98->sound->opna[i]);
	}
	for (i = 0; i < NELEMENTS(pc98->sound->opl3); i++)
	{
		opl3_construct(&pc98->sound->opl3[i]);
	}
}

/**
 * Destructor
 */
void fmboard_destruct(void)
{
	UINT i;

	for (i = 0; i < NELEMENTS(pc98->sound->opna); i++)
	{
		opna_destruct(&pc98->sound->opna[i]);
	}
	for (i = 0; i < NELEMENTS(pc98->sound->opl3); i++)
	{
		opl3_destruct(&pc98->sound->opl3[i]);
	}

	board118_finalize();
}

/**
 * Reset
 * @param[in] pConfig The pointer of config
 * @param[in] nSoundId The sound ID
 */
void fmboard_reset(const NP2CFG *pConfig, SOUNDID nSoundID)
{
	UINT i;
	UINT8 cross = 0;

	soundrom_reset();
	beep_reset();												// ver0.27a

	if (pc98->sound->boardId != nSoundID)
	{
		for (i = 0; i < NELEMENTS(pc98->sound->opna); i++)
		{
			opna_reset(&pc98->sound->opna[i], 0);
		}
		for (i = 0; i < NELEMENTS(pc98->sound->opl3); i++)
		{
			opl3_reset(&pc98->sound->opl3[i], 0);
		}
	}

	extfn = NULL;
	pcm86_reset();
	cs4231_reset();

	board14_reset(pConfig, (nSoundID == SOUNDID_PC_9801_14) ? TRUE : FALSE);
	amd98_reset(pConfig);
	
	pc98->sound->boardId = nSoundID; // XXX: 先に設定
	switch (nSoundID)
	{
		case SOUNDID_PC_9801_14:
			break;

		case SOUNDID_PC_9801_26K:
			board26k_reset(pConfig);
			break;

		case SOUNDID_PC_9801_86:
			board86_reset(pConfig, FALSE);
			break;

		case SOUNDID_PC_9801_86_26K:
			boardx2_reset(pConfig);
			break;

		case SOUNDID_PC_9801_118:
			board118_reset(pConfig);
			break;
			
		case SOUNDID_PC_9801_86_WSS:
			board118_reset(pConfig);
			board86_reset(pConfig, TRUE);
			break;
			
		case SOUNDID_PC_9801_86_118:
			board118_reset(pConfig);
			board86_reset(pConfig, TRUE);
			break;
			
		case SOUNDID_MATE_X_PCM:
			board118_reset(pConfig);
			break;
			
		case SOUNDID_PC_9801_86_ADPCM:
			board86_reset(pConfig, TRUE);
			break;

		case SOUNDID_WAVESTAR:
			boardws_reset(pConfig);
			break;

		case SOUNDID_SPEAKBOARD:
			boardspb_reset(pConfig, 0);
			cross ^= pConfig->spb_x;
			break;

		case SOUNDID_86_SPEAKBOARD:
			boardspb_reset(pConfig, 1);
			board86_reset(pConfig, FALSE);
			cross ^= pConfig->spb_x;
			break;

		case SOUNDID_SPARKBOARD:
			boardspr_reset(pConfig);
			cross ^= pConfig->spb_x;
			break;

		case SOUNDID_AMD98:
			amd98_reset(pConfig);
			break;

		case SOUNDID_SOUNDORCHESTRA:
			boardso_reset(pConfig, FALSE);
			break;

		case SOUNDID_SOUNDORCHESTRAV:
			boardso_reset(pConfig, TRUE);
			break;
			
		case SOUNDID_LITTLEORCHESTRAL:
			boardlol_reset(pConfig);
			break;

		case SOUNDID_MULTIMEDIAORCHESTRA:
			boardmo_reset(pConfig);
			break;
			


		default:
			pc98->sound->boardId = SOUNDID_NONE;
			break;
	}
	pc98->reverseChannels = (pConfig->snd_x ^ cross) & 1;
	opngen_setVR(pConfig->spb_vrc, pConfig->spb_vrl);
}

void fmboard_bind(void) {

	keydisp_reset();
	switch (pc98->sound->boardId)
	{
		case SOUNDID_PC_9801_14:
			board14_bind();
			break;

		case SOUNDID_PC_9801_26K:
			board26k_bind();
			break;

		case SOUNDID_PC_9801_86:
			board86_bind();
			break;

		case SOUNDID_PC_9801_86_26K:
			boardx2_bind();
			break;

		case SOUNDID_PC_9801_118:
			board118_bind();
			break;
			
		case SOUNDID_PC_9801_86_WSS:
			board118_bind();
			board86_bind();
			break;
			
		case SOUNDID_PC_9801_86_118:
			board118_bind();
			board86_bind();
			break;
			
		case SOUNDID_MATE_X_PCM:
			board118_bind();
			break;
			
		case SOUNDID_PC_9801_86_ADPCM:
			board86_bind();
			break;

		case SOUNDID_WAVESTAR:
			boardws_bind();
			break;
			
		case SOUNDID_SPEAKBOARD:
			boardspb_bind();
			break;
			
		case SOUNDID_86_SPEAKBOARD:
			boardspb_bind();
			board86_bind();
			break;

		case SOUNDID_SPARKBOARD:
			boardspr_bind();
			break;

		case SOUNDID_AMD98:
			amd98_bind();
			break;

		case SOUNDID_SOUNDORCHESTRA:
		case SOUNDID_SOUNDORCHESTRAV:
			boardso_bind();
			break;
			
		case SOUNDID_LITTLEORCHESTRAL:
			boardlol_bind();
			break;

		case SOUNDID_MULTIMEDIAORCHESTRA:
			boardmo_bind();
			break;



		default:
			break;
	}

	sound_streamregist(&pc98->beep->generator, (SOUNDCB)beep_getpcm);
}

void fmboard_unbind(void) {

	switch (pc98->sound->boardId)
	{
		case SOUNDID_PC_9801_14:
			board14_unbind();
			break;

		case SOUNDID_PC_9801_26K:
			board26k_unbind();
			break;

		case SOUNDID_PC_9801_86:
			board86_unbind();
			break;

		case SOUNDID_PC_9801_86_26K:
			boardx2_unbind();
			break;

		case SOUNDID_PC_9801_118:
			board118_unbind();
			break;
			
		case SOUNDID_PC_9801_86_WSS:
			board118_unbind();
			board86_unbind();
			break;
			
		case SOUNDID_PC_9801_86_118:
			board118_unbind();
			board86_unbind();
			break;
			
		case SOUNDID_MATE_X_PCM:
			board118_unbind();
			break;
			
		case SOUNDID_PC_9801_86_ADPCM:
			board86_unbind();
			break;

		case SOUNDID_WAVESTAR:
			boardws_unbind();
			break;
			
		case SOUNDID_SPEAKBOARD:
			boardspb_unbind();
			break;
			
		case SOUNDID_86_SPEAKBOARD:
			board86_unbind();
			boardspb_unbind();
			break;

		case SOUNDID_SPARKBOARD:
			boardspr_unbind();
			break;

		case SOUNDID_AMD98:
			amd98_unbind();
			break;

		case SOUNDID_SOUNDORCHESTRA:
		case SOUNDID_SOUNDORCHESTRAV:
			boardso_unbind();
			break;
			
		case SOUNDID_LITTLEORCHESTRAL:
			boardlol_unbind();
			break;

		case SOUNDID_MULTIMEDIAORCHESTRA:
			boardmo_unbind();
			break;



		default:
			break;
	}
}
