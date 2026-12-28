/**
 * @file	board118.c
 * @brief	Implementation of PC-9801-118
 */

#include <compiler.h>
#include <cbus/board118.h>
#include <pccore.h>
#include <io/iocore.h>
#include <cbus/cbuscore.h>
#include <cbus/cs4231io.h>
#include <joymng.h>
#include <cpucore.h>
#include <sound/fmboard.h>
#include <sound/sound.h>
#include <sound/soundrom.h>
#include <sound/s98.h>
#include <cbus/mpu98ii.h>

#if 0
#undef  TRACEOUT
static void trace_fmt_ex(const char* fmt, ...)
{
	char stmp[2048];
	va_list ap;
	va_start(ap, fmt);
	vsprintf(stmp, fmt, ap);
	strcat(stmp, "\n");
	va_end(ap);
	OutputDebugStringA(stmp);
}
#define TRACEOUT(s) trace_fmt_ex s
#endif


/* S98 v3 device layout for PC-9801-118 combinations.
 * 118:             OPNA(0), 118 OPL3(1)
 * 86+118:          86 OPNA(0), 118 OPNA(1), 118 OPL3(2)
 * 118+SB16:        118 OPNA(0), 118 OPL3(1), SB16 OPL3(2)
 * 86+118+SB16:     86 OPNA(0), 118 OPNA(1), 118 OPL3(2), SB16 OPL3(3)
 */
static int board118_opna_s98module(void)
{
	switch (pc98->sound->boardId)
	{
		case SOUNDID_PC_9801_86_118:
		case SOUNDID_PC_9801_86_118_SB16:
			return NORMAL2608_2;
	}
	return -1;
}

static int board118_opl3_s98module(void)
{
	switch (pc98->sound->boardId)
	{
		case SOUNDID_PC_9801_118:
		case SOUNDID_PC_9801_118_SB16:
			return NORMAL2608_2;

		case SOUNDID_PC_9801_86_118:
		case SOUNDID_PC_9801_86_118_SB16:
			return NORMAL2608_3;
	}
	return -1;
}

static void board118_opna_s98put(REG8 bank, UINT addr, REG8 dat)
{
	int module = board118_opna_s98module();
	if (module >= 0)
	{
		S98_put((REG8)(module + bank), addr, dat);
	}
}

static void board118_opl3_s98put(REG8 bank, UINT addr, REG8 dat)
{
	int module = board118_opl3_s98module();
	if (module >= 0)
	{
		S98_put((REG8)(module + bank), addr, dat);
	}
}

/*********** for OPL (MAME) ***********/

#define G_OPL3_INDEX	0


/*********** for OPNA ***********/

static void IOOUTCALL ymf_o188(UINT port, REG8 dat)
{
	pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl = dat;
	pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrh = 0;
	pc98->sound->opna[pc98->sound->board118.opna_idx].s.data = dat;
	(void)port;
}

static void IOOUTCALL ymf_o18a(UINT port, REG8 dat)
{
	pc98->sound->opna[pc98->sound->board118.opna_idx].s.data = dat;
	if (pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrh != 0) {
		return;
	}

	if (pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl == 0x27) {
		/* OPL3-LにCSMモードは無い */
		dat &= ~0x80;
		pc98->sound->opna[pc98->sound->board118.opna_idx].opngen.opnch[2].extop = dat & 0xc0;
	}

	board118_opna_s98put(0, pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl, dat);
	opna_writeRegister(&pc98->sound->opna[pc98->sound->board118.opna_idx], pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl, dat);

	(void)port;
}


static void IOOUTCALL ymf_o18c(UINT port, REG8 dat)
{
	if (pc98->sound->opna[pc98->sound->board118.opna_idx].s.extend)
	{
		pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl = dat;
		pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrh = 1;
		pc98->sound->opna[pc98->sound->board118.opna_idx].s.data = dat;
	}
	(void)port;
}

static void IOOUTCALL ymf_o18e(UINT port, REG8 dat)
{
	if (!pc98->sound->opna[pc98->sound->board118.opna_idx].s.extend)
	{
		return;
	}
	pc98->sound->opna[pc98->sound->board118.opna_idx].s.data = dat;

	if (pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrh != 1)
	{
		return;
	}

	board118_opna_s98put(1, pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl, dat);
	opna_writeExtendedRegister(&pc98->sound->opna[pc98->sound->board118.opna_idx], pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl, dat);

	(void)port;
}

static REG8 IOINPCALL ymf_i188(UINT port)
{
	REG8 ret;
	ret = pc98->sound->opna[pc98->sound->board118.opna_idx].s.status;
	if((pc98->sound->cs4231.reg.pinctrl & IEN) && (pc98->sound->cs4231.reg.featurestatus & (PI|TI|CI))) {
		ret |= 0x02;
	}
	return ret;
}

static REG8 IOINPCALL ymf_i18a(UINT port)
{
	UINT nAddress;

	if (pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrh == 0)
	{
		nAddress = pc98->sound->opna[pc98->sound->board118.opna_idx].s.addrl;
		if (nAddress == 0x0e)
		{
			return fmboard_getjoy(&pc98->sound->opna[pc98->sound->board118.opna_idx]);
		}
		else if (nAddress < 0x10)
		{
			return opna_readRegister(&pc98->sound->opna[pc98->sound->board118.opna_idx], nAddress);
		}
		else if (nAddress == 0xff)
		{
			return 1;
		}
	}

	(void)port;
	return pc98->sound->opna[pc98->sound->board118.opna_idx].s.data;
}

static REG8 IOINPCALL ymf_i18c(UINT port)
{
	if (pc98->sound->opna[pc98->sound->board118.opna_idx].s.extend)
	{
		return (pc98->sound->opna[pc98->sound->board118.opna_idx].s.status & 3);
	}

	(void)port;
	return 0xff;
}

static void extendchannel(REG8 enable)
{
	pc98->sound->opna[pc98->sound->board118.opna_idx].s.extend = enable;
	if (enable)
	{
		opngen_setcfg(&pc98->sound->opna[pc98->sound->board118.opna_idx].opngen, 6, OPN_STEREO | 0x007);
	}
	else
	{
		opngen_setcfg(&pc98->sound->opna[pc98->sound->board118.opna_idx].opngen, 3, OPN_MONORAL | 0x007);
		rhythm_setreg(&pc98->sound->opna[pc98->sound->board118.opna_idx].rhythm, 0x10, 0xff);
	}
}

static void IOOUTCALL ymf_oa460(UINT port, REG8 dat)
{
	pc98->sound->cs4231.extfunc = dat;
	extendchannel((REG8)(dat & 1));
	(void)port;
}

static REG8 IOINPCALL ymf_ia460(UINT port)
{
	return (pc98->sound->board118.a460_soundid | (pc98->sound->cs4231.extfunc & 1));
	(void)port;
}

/*********** SRN-F I/O ***********/

static void IOOUTCALL srnf_oa460(UINT port, REG8 dat)
{
	pc98->sound->board118.srnf = dat;
	(void)port;
}

static REG8 IOINPCALL srnf_ia460(UINT port)
{
	(void)port;
	return (pc98->sound->board118.srnf);
}

/*********** ソフトウェアディップスイッチ I/O ***********/

static REG8 IOINPCALL wss_i881e(UINT port)
{
	if(pc98->sound->boardId==SOUNDID_MATE_X_PCM || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16){
		int ret = 0x64;
		ret |= (pc98->sound->cs4231.dmairq-1) << 3;
		if((pc98->sound->cs4231.dmairq-1)==0x1 || (pc98->sound->cs4231.dmairq-1)==0x2){
			ret |= 0x80; // 奇数パリティ
		}
		return (ret);
	}else{
		return (0xDC);
	}
}

/*********** YMF-701/715 I/O ? ***********/

static void IOOUTCALL wss_o548e(UINT port, REG8 dat)
{
	pc98->sound->board118.ymf701 = dat;
}
static REG8 IOINPCALL wss_i548e(UINT port)
{
	return (pc98->sound->board118.ymf701); 
}
static REG8 IOINPCALL wss_i548f(UINT port)
{
	if(pc98->sound->board118.ymf701 == 0) return 0xe8;
	else if(pc98->sound->board118.ymf701 == 0x1) return 0xfe;
	else if(pc98->sound->board118.ymf701 == 0x2) return 0x40;
	else if(pc98->sound->board118.ymf701 == 0x3) return 0x30;
	else if(pc98->sound->board118.ymf701 == 0x4) return 0xff;
	else if(pc98->sound->board118.ymf701 == 0x20) return 0x04;
	else if(pc98->sound->board118.ymf701 == 0x40) return 0x20;
	else return 0;// from PC-9821Nr166
}

#if defined(SUPPORT_GAMEPORT)
/*********** PC-9801-118 Gameport I/O ***********/
#define GAMEPORT_JOYCOUNTER_MGN2	(pc98->sound->board118.gameport_clkmax/100)
//#define GAMEPORT_JOYCOUNTER_MGN	(gameport_clkmax/100)
#define GAMEPORT_JOYCOUNTER_TMPCLK	100000000
//UINT32 gameport_timeoutcounter = 0;
//UINT32 gameport_timeoutinterval = 0;
// joyflag	bit:0		up
// 			bit:1		down
// 			bit:2		left
// 			bit:3		right
// 			bit:4		trigger1 (rapid)
// 			bit:5		trigger2 (rapid)
// 			bit:6		trigger1
// 			bit:7		trigger2
//void gameport_timeoutproc(NEVENTITEM item);
static void IOOUTCALL gameport_o1480(UINT port, REG8 dat)
{
	REG8 joyflag;
	joyflag = joymng_getstat();
	if(!joymng_available()){
		return;
	}
	pc98->sound->board118.gameport_joyflag_base = joyflag;
	pc98->sound->board118.gameport_joyflag = ((joyflag >> 2) & 0x30)  | ((joyflag << 2) & 0xc0) | 0x0f;
#if defined(USE_TSC)
	if(CPU_REMCLOCK > 0){
		pc98->sound->board118.gameport_tsc = CPU_MSR_TSC - (UINT64)CPU_REMCLOCK * pc98->system->timing.maxmultiple / pc98->system->timing.multiple;
	}else{
		pc98->sound->board118.gameport_tsc = CPU_MSR_TSC;
	}
	pc98->cpu->gameport_tsccounter = 0;
#else
	pc98->sound->board118.gameport_tsc = 0;
#endif
	(void)port;
}
static REG8 IOINPCALL gameport_i1480(UINT port)
{
	REG8 retval = 0xff;
	UINT64 clockdiff;
	{
		REG8 joyflag = joymng_getstat();
		pc98->sound->board118.gameport_joyflag = ((joyflag >> 2) & 0x30) | ((joyflag << 2) & 0xc0) | (pc98->sound->board118.gameport_joyflag & 0x0f);
	}
	if(!joymng_available()){
		return 0xff;
	}
#if defined(USE_TSC)
	if(CPU_REMCLOCK > 0){
		clockdiff = CPU_MSR_TSC - (UINT64)CPU_REMCLOCK * pc98->system->timing.maxmultiple / pc98->system->timing.multiple - pc98->sound->board118.gameport_tsc;
	}else{
		clockdiff = CPU_MSR_TSC - pc98->sound->board118.gameport_tsc;
	}
	pc98->sound->board118.gameport_clkmax = pc98->system->timing.baseclock * pc98->system->timing.maxmultiple / 1430; // とりあえず0.7msで･･･
	if(pc98->cpu->gameport_tsccounter == 0 || !pc98->system->config.consttsc){
		pc98->sound->board118.gameport_clkmax = pc98->sound->board118.gameport_clkmax * pc98->system->timing.maxmultiple / pc98->system->timing.multiple; // CPUクロック依存の場合のfix
	}
#else
	pc98->sound->board118.gameport_clkmax = 32;
	clockdiff = pc98->sound->board118.gameport_tsc;
	pc98->sound->board118.gameport_tsc++;
#endif
	if (pc98->system->config.analogjoy)
	{
		// アナログ入力タイプ
		pc98->sound->board118.gameport_threshold_x = GAMEPORT_JOYCOUNTER_MGN2;
		pc98->sound->board118.gameport_threshold_y = GAMEPORT_JOYCOUNTER_MGN2;
	}
	else
	{
		// ON/OFFタイプ
		pc98->sound->board118.gameport_threshold_x = pc98->sound->board118.gameport_clkmax / 2;
		pc98->sound->board118.gameport_threshold_y = pc98->sound->board118.gameport_clkmax / 2;
		if(~pc98->sound->board118.gameport_joyflag_base & 0x1){
			pc98->sound->board118.gameport_threshold_y = GAMEPORT_JOYCOUNTER_MGN2;
		}
		if(~pc98->sound->board118.gameport_joyflag_base & 0x2){
			pc98->sound->board118.gameport_threshold_y = pc98->sound->board118.gameport_clkmax - GAMEPORT_JOYCOUNTER_MGN2;
		}
		if(~pc98->sound->board118.gameport_joyflag_base & 0x4){
			pc98->sound->board118.gameport_threshold_x = GAMEPORT_JOYCOUNTER_MGN2;
		}
		if(~pc98->sound->board118.gameport_joyflag_base & 0x8){
			pc98->sound->board118.gameport_threshold_x = pc98->sound->board118.gameport_clkmax - GAMEPORT_JOYCOUNTER_MGN2;
		}
	}
	retval = pc98->sound->board118.gameport_joyflag;
	if(clockdiff >= (UINT64)pc98->sound->board118.gameport_threshold_x){
		pc98->sound->board118.gameport_joyflag &= ~0x01;
	}
	if(clockdiff >= (UINT64)pc98->sound->board118.gameport_threshold_y){
		pc98->sound->board118.gameport_joyflag &= ~0x02;
	}
	return retval;
}
#endif


/*********** for OPL (NP2) ***********/

static void IOOUTCALL ym_o1488(UINT port, REG8 dat) //FM Music Register Address Port
{
	pc98->sound->opl3[G_OPL3_INDEX].s.addrl = dat;
	(void)port;
}
static void IOOUTCALL ym_o1489(UINT port, REG8 dat) //FM Music Data Port
{
	board118_opl3_s98put(0, pc98->sound->opl3[G_OPL3_INDEX].s.addrl, dat);
	opl3_writeRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrl, dat);
	pc98->sound->board118.opl_data = dat;
	(void)port;
}


static void IOOUTCALL ym_o148a(UINT port, REG8 dat) // Advanced FM Music Register Address	 Port
{
	pc98->sound->opl3[G_OPL3_INDEX].s.addrh = dat;
	(void)port;
}
static void IOOUTCALL ym_o148b(UINT port, REG8 dat) //Advanced FM Music Data Port
{
	board118_opl3_s98put(1, pc98->sound->opl3[G_OPL3_INDEX].s.addrh, dat);
	opl3_writeExtendedRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrh, dat);
	(void)port;
}

static REG8 IOINPCALL ym_i1488(UINT port) //FM Music Status Port
{
	TRACEOUT(("%x read",port));
//	if (opl_data == 0x80) return 0xe0;
	if (pc98->sound->board118.opl_data == 0x21) return 0xc0;
	return 0;
}

static REG8 IOINPCALL ym_i1489(UINT port) //  ???
{
	TRACEOUT(("%x read",port));
	return opl3_readRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrl);
}
static REG8 IOINPCALL ym_i148a(UINT port) //Advanced FM Music Status Port
{
	TRACEOUT(("%x read",port));
	return opl3_readStatus(&pc98->sound->opl3[G_OPL3_INDEX]);
}

static REG8 IOINPCALL ym_i148b(UINT port) //  ???
{
	TRACEOUT(("%x read",port));
	return opl3_readExtendedRegister(&pc98->sound->opl3[G_OPL3_INDEX], pc98->sound->opl3[G_OPL3_INDEX].s.addrh);
}

/*********** PC-9801-118 config I/O ? ***********/

static void IOOUTCALL csctrl_o148e(UINT port, REG8 dat) {
	TRACEOUT(("write %x %x",port,dat));
	pc98->sound->board118.sound118 = dat;
}

static REG8 IOINPCALL csctrl_i148e(UINT port) {
	return(pc98->sound->board118.sound118);
	TRACEOUT(("%x read",port));
}
static REG8 IOINPCALL csctrl_i148f(UINT port) {
	TRACEOUT(("%x read",port));
	(void)port;
	//if(sound118 == 0)	return(0xf0);//PC-9801-118は3だけどYMFは0xff 2000はこれだけじゃまだダメ
	if(pc98->sound->board118.sound118 == 0)	return(0xf3);//PC-9801-118は3だけどYMFは0xff 2000はこれだけじゃまだダメ
	if(pc98->sound->board118.sound118 == 0x05){
		if(pc98->sound->board118.control118==4)return 4;
		if(pc98->sound->board118.control118==0x0c) return 4;
		if(pc98->sound->board118.control118==0)return 0;
	}
	if(pc98->sound->board118.sound118 == 0x04) return (0x00);
	if(pc98->sound->board118.sound118 == 0x21){
		switch(10/*mpu98.irqnum2*/){//MIDI割り込み 00:IRQ10　01:IRQ6 02:IRQ5 03:IRQ3
			case 10:return 0;
			case 6: return 1;
			case 5: return 2;
			case 3: return 3;
			default: return 0;
		}
	}
	if(pc98->sound->board118.sound118 == 0xff) return (0x05);//bit0 MIDI割り込みあり bit1:Cb Na7 bit2:Mate-X bit3:A-Mate Ce2
	else
	return(0xff);
}

static void IOOUTCALL csctrl_o148f(UINT port, REG8 dat) {
	TRACEOUT(("write %x %x",port,dat));

	//if (sound118 == 0x21) switch(dat){
	//				case 0:mpu98.irqnum2 = 10;break;
	//				case 1:mpu98.irqnum2 = 6;break;
	//				case 2:mpu98.irqnum2 = 5;break;
	//				case 3:mpu98.irqnum2 = 3;break;
	//				default: break;
	//}
	pc98->sound->board118.control118 = dat;
}

static REG8 IOINPCALL csctrl_i486(UINT port) {
	return(0);
}

// ---- MAME使用の場合のPCM再生

static const IOOUT ymf_o[4] = {
			ymf_o188,	ymf_o18a,	ymf_o18c,	ymf_o18e};

static const IOINP ymf_i[4] = {
			ymf_i188,	ymf_i18a,	ymf_i18c,	NULL};

/**
 * Reset
 * @param[in] pConfig A pointer to a configure structure
 */
void board118_reset(const NP2CFG *pConfig)
{

	// 86音源と共存させる場合、使用するNP2 OPNA番号を変える
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_PC_9801_86_118 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_118_SB16){
		pc98->sound->board118.opna_idx = 1;
	}else{
		pc98->sound->board118.opna_idx = 0;
	}
	
	// OPNAリセット
	// 86+118では118側OPNAをS98 device 1へ手動で記録するため、
	// opna.cの固定device 0ロガーは無効化する。
	if (pc98->sound->boardId == SOUNDID_PC_9801_86_118 ||
		pc98->sound->boardId == SOUNDID_PC_9801_86_118_SB16)
	{
		opna_reset(&pc98->sound->opna[pc98->sound->board118.opna_idx], OPNA_MODE_2608 | OPNA_HAS_TIMER);
	}
	else
	{
		opna_reset(&pc98->sound->opna[pc98->sound->board118.opna_idx], OPNA_MODE_2608 | OPNA_HAS_TIMER | OPNA_S98);
	}
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_MATE_X_PCM || pc98->sound->boardId==SOUNDID_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16){
		// OPNAタイマーをセットしない
		//opna_timer(&g_opna[opna_idx], 0x10, NEVENT_FMTIMERA, NEVENT_FMTIMERB);
	}else{
		// OPNAタイマーをセット
		UINT irqval = 0x00;
		UINT8 irqf = pc98->system->config.snd118irqf;
		if(pc98->sound->boardId==SOUNDID_PC_9801_86_118 || pc98->sound->boardId==SOUNDID_PC_9801_86_118_SB16){
			UINT8 irq86table[4] = {0x03, 0x0d, 0x0a, 0x0c};
			UINT8 nIrq86 = (pc98->system->config.snd86opt & 0x10) | ((pc98->system->config.snd86opt & 0x4) << 5) | ((pc98->system->config.snd86opt & 0x8) << 3);
			UINT8 irq86 = irq86table[nIrq86 >> 6];
			irqf = pc98->system->config.snd118irqp;
			if(irqf == irq86){
				if(irq86!=3){
					irqf = 0x3;
				}else{
					irqf = 0xC;
				}
			}
		}
		switch(irqf){
		case 3:
			irqval = 0x10|(0 << 6);
			break;
		case 10:
			irqval = 0x10|(2 << 6);
			break;
		case 12:
			irqval = 0x10|(3 << 6);
			break;
		case 13:
			irqval = 0x10|(1 << 6);
			break;
		}
		if(pc98->sound->board118.opna_idx == 1){
			opna_timer(&pc98->sound->opna[pc98->sound->board118.opna_idx], irqval, NEVENT_FMTIMER2A, NEVENT_FMTIMER2B);
		}else{
			opna_timer(&pc98->sound->opna[pc98->sound->board118.opna_idx], irqval, NEVENT_FMTIMERA, NEVENT_FMTIMERB);
		}

		// OPLリセット
		opl3_reset(&pc98->sound->opl3[G_OPL3_INDEX], OPL3_HAS_OPL3L|OPL3_HAS_OPL3);
		opngen_setcfg(&pc98->sound->opna[pc98->sound->board118.opna_idx].opngen, 3, OPN_STEREO | 0x038);
	}
	
	// CS4231リセット
	cs4231io_reset();

	// 86+118の場合、被らないように修正
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_118 || pc98->sound->boardId==SOUNDID_PC_9801_86_118_SB16){
		UINT16 snd86iobase = (pConfig->snd86opt & 0x01) ? 0x000 : 0x100;
		if(pc98->system->config.snd118io == 0x188 + snd86iobase){
			pc98->sound->cs4231.port[4] += 0x100;
		}
	}
	
	// 86音源+118音源の場合、118側をはじめからFM6音にする
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_118 || pc98->sound->boardId==SOUNDID_PC_9801_86_118_SB16){
		pc98->sound->cs4231.extfunc |= 1;
		extendchannel(1);
	}
	
	// 色々設定
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_MATE_X_PCM || pc98->sound->boardId==SOUNDID_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16){
	}else{
		if(pConfig->snd118rom && pc98->sound->boardId!=SOUNDID_PC_9801_86_118 && pc98->sound->boardId!=SOUNDID_PC_9801_86_118_SB16){
			soundrom_load(0xcc000, OEMTEXT("118"));
		}
		fmboard_extreg(extendchannel);
		//cs4231.extfunc = 0x01;
		//extendchannel((REG8)(cs4231.extfunc & 1));
	}

	(void)pConfig;
}

/**
 * Bind
 */
void board118_bind(void)
{
	// CS4231バインド（I/Oポート割り当てとか）
	cs4231io_bind();
	
	// 86音源と共存させる場合、使用するNP2 OPNA番号を変える
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_PC_9801_86_118 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_118_SB16){
		pc98->sound->board118.opna_idx = 1;
	}else{
		pc98->sound->board118.opna_idx = 0;
	}

	if(pc98->sound->boardId==SOUNDID_MATE_X_PCM || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16){
		pc98->sound->board118.a460_soundid = pc98->system->config.sndwssid;//0x70;
	}else{
		pc98->sound->board118.a460_soundid = pc98->system->config.snd118id;//0x80;
	}

	if(pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_MATE_X_PCM || pc98->sound->boardId==SOUNDID_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16){
		// Mate-X PCMの場合、CS4231だけ
		iocore_attachout(pc98->sound->cs4231.port[1], ymf_oa460);
		iocore_attachinp(pc98->sound->cs4231.port[1], ymf_ia460);
		iocore_attachinp(0x881e, wss_i881e);
	}else{
		// 118音源の場合、色々割り当て

		// OPNA割り当て
		if(pc98->sound->cs4231.port[4]){
			opna_bind(&pc98->sound->opna[pc98->sound->board118.opna_idx]);
			cbuscore_attachsndex(pc98->sound->cs4231.port[4],ymf_o, ymf_i);
		}

#if defined(SUPPORT_GAMEPORT)
		// ゲームポート割り当て 1480h～1487hどこでも良いらしい
		if(pc98->system->config.gameport){
			int i;
			for(i=0;i<=7;i++){
				iocore_attachout(0x1480+i, gameport_o1480);
				iocore_attachinp(0x1480+i, gameport_i1480);
			}
		}
#endif
		
		// OPL割り当て
		iocore_attachout(pc98->sound->cs4231.port[9], ym_o1488);
		iocore_attachinp(pc98->sound->cs4231.port[9], ym_i1488);
		iocore_attachout(pc98->sound->cs4231.port[9]+1, ym_o1489);
		iocore_attachout(pc98->sound->cs4231.port[9]+2, ym_o148a);
		iocore_attachout(pc98->sound->cs4231.port[9]+3, ym_o148b);
		opl3_bind(&pc98->sound->opl3[G_OPL3_INDEX]); // MAME使用の場合Key Display用
		
		// Sound ID I/O port割り当て
		iocore_attachout(pc98->sound->cs4231.port[1], ymf_oa460);
		iocore_attachinp(pc98->sound->cs4231.port[1], ymf_ia460);

		// SRN-F寄生 I/O port割り当て
		//iocore_attachout(cs4231.port[15],srnf_oa460);//SRN-Fは必要なときだけ使う
		//iocore_attachinp(cs4231.port[15],srnf_ia460);
		//srnf = 0x81;
		
		// PC-9801-118 config I/O port割り当て
		iocore_attachout(pc98->sound->cs4231.port[14],csctrl_o148e);
		iocore_attachinp(pc98->sound->cs4231.port[14],csctrl_i148e);
		iocore_attachout(pc98->sound->cs4231.port[14]+1,csctrl_o148f);
		iocore_attachinp(pc98->sound->cs4231.port[14]+1,csctrl_i148f);
		
		// YMF-701 I/O port割り当て
		iocore_attachout(pc98->sound->cs4231.port[6], wss_o548e);// YMF-701
		iocore_attachinp(pc98->sound->cs4231.port[6], wss_i548e);// YMF-701
		iocore_attachinp(pc98->sound->cs4231.port[6]+1, wss_i548f);// YMF-701
		
		// PC-9801-118 control? I/O port割り当て
		iocore_attachinp(pc98->sound->cs4231.port[11]+6,csctrl_i486);
		iocore_attachinp(0x881e, wss_i881e);
		
		// MIDI I/O port割り当て mpu98ii.c側で調整
		//iocore_attachout(cs4231.port[10], mpu98ii_o0);
		//iocore_attachinp(cs4231.port[10], mpu98ii_i0);
		//iocore_attachout(cs4231.port[10]+1, mpu98ii_o2);
		//iocore_attachinp(cs4231.port[10]+1, mpu98ii_i2);
		//mpu98.irqnum = mpu98.irqnum2;

	}
}
void board118_unbind(void)
{
	cs4231io_unbind();
	
	if(pc98->sound->boardId==SOUNDID_PC_9801_86_WSS || pc98->sound->boardId==SOUNDID_MATE_X_PCM || pc98->sound->boardId==SOUNDID_WSS_SB16 || pc98->sound->boardId==SOUNDID_PC_9801_86_WSS_SB16){
		// Mate-X PCMの場合、CS4231だけ
		iocore_detachout(pc98->sound->cs4231.port[1]);
		iocore_detachinp(pc98->sound->cs4231.port[1]);
		iocore_detachinp(0x881e);
	}else{
		// 118音源の場合、色々割り当て

		// OPNA割り当て
		if(pc98->sound->cs4231.port[4]){
			cbuscore_detachsndex(pc98->sound->cs4231.port[4]);
		}
		
#if defined(SUPPORT_GAMEPORT)
		// ゲームポート割り当て 1480h～1487hどこでも良いらしい
		if(pc98->system->config.gameport){
			int i;
			for(i=0;i<=7;i++){
				iocore_detachout(0x1480+i);
				iocore_detachinp(0x1480+i);
			}
		}
#endif
		
		// OPL割り当て
		iocore_detachout(pc98->sound->cs4231.port[9]);
		iocore_detachinp(pc98->sound->cs4231.port[9]);
		iocore_detachout(pc98->sound->cs4231.port[9]+1);
		iocore_detachout(pc98->sound->cs4231.port[9]+2);
		iocore_detachout(pc98->sound->cs4231.port[9]+3);
		
		// Sound ID I/O port割り当て
		iocore_detachout(pc98->sound->cs4231.port[1]);
		iocore_detachinp(pc98->sound->cs4231.port[1]);

		// SRN-F寄生 I/O port割り当て
		//iocore_detachout(cs4231.port[15]);//SRN-Fは必要なときだけ使う
		//iocore_detachinp(cs4231.port[15]);
		
		// PC-9801-118 config I/O port割り当て
		iocore_detachout(pc98->sound->cs4231.port[14]);
		iocore_detachinp(pc98->sound->cs4231.port[14]);
		iocore_detachout(pc98->sound->cs4231.port[14]+1);
		iocore_detachinp(pc98->sound->cs4231.port[14]+1);
		
		// YMF-701 I/O port割り当て
		iocore_detachout(pc98->sound->cs4231.port[6]);// YMF-701
		iocore_detachinp(pc98->sound->cs4231.port[6]);// YMF-701
		iocore_detachinp(pc98->sound->cs4231.port[6]+1);// YMF-701
		
		// PC-9801-118 control? I/O port割り当て
		iocore_detachinp(pc98->sound->cs4231.port[11]+6);
		iocore_detachinp(0x881e);
		
		// MIDI I/O port割り当て mpu98ii.c側で調整
		//iocore_detachout(cs4231.port[10]);
		//iocore_detachinp(cs4231.port[10]);
		//iocore_detachout(cs4231.port[10]+1);
		//iocore_detachinp(cs4231.port[10]+1);

	}
}
void board118_finalize(void)
{
}
