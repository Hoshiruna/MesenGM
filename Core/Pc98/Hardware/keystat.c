#include	<compiler.h>
#include	<dosio.h>
#include	<common/textfile.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<keystat.h>
#include	"keystat.tbl"
#include	<generic/softkbd.h>


// Keyrepeat
#define KEYREPEAT_BUF_MAX	16
#define KEYREPEAT_DELAY		pc98->system->config.keyrepeat_delay
#define KEYREPEAT_INTERVAL	pc98->system->config.keyrepeat_interval


static void keystat_send(REG8 data);
#define KEYBOARD_SEND(d)	pc98->system->config.keyrepeat_enable ? keystat_send(d):keyboard_send(d)




void keystat_initialize(void) {

	OEMCHAR	path[MAX_PATH];

	ZeroMemory(&pc98->keyboard->keyctrl, sizeof(pc98->keyboard->keyctrl));
	pc98->keyboard->keyctrl.keyrep = 0x21;
	pc98->keyboard->keyctrl.capsref = NKEYREF_NC;
	pc98->keyboard->keyctrl.kanaref = NKEYREF_NC;
#if defined(SUPPORT_PC9801_119)
	pc98->keyboard->keyctrl.kbdtype = 1; // KEYBOARD MODE WIN95
#endif

	ZeroMemory(&pc98->keyboard->keystat, sizeof(pc98->keyboard->keystat));
	FillMemory(pc98->keyboard->keystat.ref, sizeof(pc98->keyboard->keystat.ref), NKEYREF_NC);
	keystat_tblreset();
	getbiospath(path, OEMTEXT("key.txt"), NELEMENTS(path));
	keystat_tblload(path);
}

void keystat_tblreset(void) {

	UINT	i;

	ZeroMemory(&pc98->keyboard->nkeytbl, sizeof(pc98->keyboard->nkeytbl));
	for (i=0; i<0x80; i++) {
		pc98->keyboard->nkeytbl.key[i].keys = 1;
		pc98->keyboard->nkeytbl.key[i].key[0] = (UINT8)i;
	}
	for (i=0; i<0x10; i++) {
		pc98->keyboard->nkeytbl.key[i+0x80].keys = 1;
		pc98->keyboard->nkeytbl.key[i+0x80].key[0] = (UINT8)(i + 0xf0);
	}
}

void keystat_tblset(REG8 ref, const UINT8 *key, UINT cnt) {

	NKEYM	*nkey;

	if ((ref >= NKEY_USER) && (ref < (NKEY_USER + NKEY_USERKEYS))) {
		nkey = (NKEYM *)(pc98->keyboard->nkeytbl.user + (ref - NKEY_USER));
		cnt = MIN(cnt, 15);
	}
	else if (ref < NKEY_SYSTEM) {
		nkey = (NKEYM *)(pc98->keyboard->nkeytbl.key + ref);
		cnt = MIN(cnt, 3);
	}
	else {
		return;
	}
	nkey->keys = (UINT8)cnt;
	if (cnt) {
		CopyMemory(nkey->key, key, cnt);
	}
}


// ---- config...

static const OEMCHAR str_userkey1[] = OEMTEXT("userkey1");
static const OEMCHAR str_userkey2[] = OEMTEXT("userkey2");

static REG8 searchkeynum(const OEMCHAR *str, BOOL user) {

const KEYNAME	*n;
const KEYNAME	*nterm;

	n = s_keyname;
	nterm = s_keyname + NELEMENTS(s_keyname);
	while(n < nterm) {
		if (!milstr_cmp(n->str, str)) {
			return(n->num);
		}
		n++;
	}
	if (user) {
		if (!milstr_cmp(str_userkey1, str)) {
			return(NKEY_USER + 0);
		}
		if (!milstr_cmp(str_userkey2, str)) {
			return(NKEY_USER + 1);
		}
	}
	return(0xff);
}

void keystat_tblload(const OEMCHAR *filename) {

	TEXTFILEH	tfh;
	OEMCHAR		work[256];
	OEMCHAR		*p;
	OEMCHAR		*q;
	OEMCHAR		*r;
	UINT8		ref;
	UINT8		key[15];
	UINT		cnt;

	tfh = textfile_open(filename, 0x800);
	if (tfh == NULL) {
		goto kstbl_err;
	}
	while(textfile_read(tfh, work, NELEMENTS(work)) == SUCCESS) {
		p = milstr_nextword(work);
		q = milstr_chr(p, '\t');
		if (q == NULL) {
			q = milstr_chr(p, '=');
		}
		if (q == NULL) {
			continue;
		}
		*q++ = '\0';
		r = milstr_chr(p, ' ');
		if (r != NULL) {
			*r = '\0';
		}
		ref = searchkeynum(p, TRUE);
		if (ref == 0xff) {
			continue;
		}
		cnt = 0;
		while((q) && (cnt < 16)) {
			p = milstr_nextword(q);
			q = milstr_chr(p, ' ');
			if (q != NULL) {
				*q++ = '\0';
			}
			key[cnt] = searchkeynum(p, FALSE);
			if (key[cnt] != 0xff) {
				cnt++;
			}
		}
		keystat_tblset(ref, key, cnt);
	}
	textfile_close(tfh);

kstbl_err:
	return;
}


// ----

static REG8 getledstat(void) {

	REG8	ret;

	ret = 0;
	if (pc98->keyboard->keyctrl.kanaref != NKEYREF_NC) {
		ret |= 8;
	}
	if (pc98->keyboard->keyctrl.capsref != NKEYREF_NC) {
		ret |= 4;
	}
	return(ret);
}

static void reloadled(void) {

	pc98->keyboard->keyctrl.kanaref = pc98->keyboard->keystat.ref[0x72];
	pc98->keyboard->keyctrl.capsref = pc98->keyboard->keystat.ref[0x71];
#if defined(SUPPORT_SOFTKBD)
	softkbd_led(getledstat());
#endif
}

void keystat_ctrlreset(void) {

	pc98->keyboard->keyctrl.reqparam = 0;
	pc98->keyboard->keystat.ref[0x72] = pc98->keyboard->keyctrl.kanaref;
	pc98->keyboard->keystat.ref[0x71] = pc98->keyboard->keyctrl.capsref;
#if defined(SUPPORT_SOFTKBD)
	softkbd_led(getledstat());
#endif
}

void keystat_ctrlsend(REG8 dat) {

	if (!pc98->keyboard->keyctrl.reqparam) {
		pc98->keyboard->keyctrl.mode = dat;
		switch(dat) {
#if defined(SUPPORT_PC9801_119)
			case 0x95:
#endif
			case 0x9c:
			case 0x9d:
				pc98->keyboard->keyctrl.reqparam = 1;
				keyboard_ctrl(0xfa);
				break;

#if defined(SUPPORT_PC9801_119)
			case 0x96:
				keyboard_ctrl(0xfa);
				keyboard_ctrl(0xa0);
				keyboard_ctrl(0x83);
				break;
#endif

			case 0x9f:
				keyboard_ctrl(0xfa);
				keyboard_ctrl(0xa0);
				keyboard_ctrl(0x80);
				break;

			default:
				keyboard_ctrl(0xfc);
				break;
		}
	}
	else {
		switch(pc98->keyboard->keyctrl.mode) {
#if defined(SUPPORT_PC9801_119)
			case 0x95:
				pc98->keyboard->keyctrl.kbdtype = dat;
				keyboard_ctrl(0xfa);
				break;
#endif
			case 0x9c:
				pc98->keyboard->keyctrl.keyrep = dat;
				keyboard_ctrl(0xfa);
				break;

			case 0x9d:
				if (dat == 0x60) {
					keyboard_ctrl(0xfa);
					keyboard_ctrl((REG8)(0x70 + getledstat()));
				}
				else if ((dat & 0xf0) == 0x70) {
					keyboard_ctrl(0xfa);
					pc98->keyboard->keystat.ref[0x72] = (dat & 8)?NKEYREF_uPD8255:NKEYREF_NC;
					pc98->keyboard->keystat.ref[0x71] = (dat & 4)?NKEYREF_uPD8255:NKEYREF_NC;
					reloadled();
				}
				break;
		}
		pc98->keyboard->keyctrl.reqparam = 0;
	}
}


// ----

void keystat_down(const UINT8 *key, REG8 keys, REG8 ref) {

	UINT8	keydata;
	UINT8	keycode;
	REG8	data;

	while(keys--) {
		keydata = *key++;
		keycode = (keydata & 0x7f);
		if (keycode <= 0x70) {
#if 1												// 05/02/04
			if (pc98->keyboard->keystat.ref[keycode] != NKEYREF_NC) {
				// 0x70 = STOP AUTO REPEAT
				if (pc98->keyboard->keyctrl.keyrep != 0x70 && !(kbexflag[keycode] & KBEX_NONREP)) {
					KEYBOARD_SEND((REG8)(keycode + 0x80));
					pc98->keyboard->keystat.ref[keycode] = NKEYREF_NC;
				}
			}
			if (pc98->keyboard->keystat.ref[keycode] == NKEYREF_NC) {
				KEYBOARD_SEND(keycode);
			}
#else
			if ((pc98->keyboard->keystat.ref[keycode] == NKEYREF_NC) ||
				(!(kbexflag[keycode] & KBEX_NONREP))) {
				KEYBOARD_SEND(keycode);
			}
#endif
			pc98->keyboard->keystat.ref[keycode] = ref;
		}
		else {
#if defined(SUPPORT_PC9801_119)
			if (pc98->keyboard->keyctrl.kbdtype < 2) // KEYBOARD MODE SHIFT SEPARATE DISABLE
#endif
			{
				if (keycode == 0x7d) 
				{
					keycode = 0x70;
				}
			}
#if defined(SUPPORT_PC9801_119)
			if (pc98->keyboard->keyctrl.kbdtype < 3) // KEYBOARD MODE WINKEYS DISABLE
#endif
			{
				if (keycode >= 0x75) 
				{
					continue;
				}
			}
			if ((pc98->system->config.XSHIFT) &&
				(((keycode == 0x70) && (pc98->system->config.XSHIFT & 1)) ||
				((keycode == 0x74) && (pc98->system->config.XSHIFT & 2)) ||
				((keycode == 0x73) && (pc98->system->config.XSHIFT & 4)))) {
				keydata |= 0x80;
			}
			if (!(keydata & 0x80)) {			// シフト
				if (pc98->keyboard->keystat.ref[keycode] == NKEYREF_NC) {
					pc98->keyboard->keystat.ref[keycode] = ref;
					KEYBOARD_SEND(keycode);
				}
			}
			else {								// シフトメカニカル処理
				if (pc98->keyboard->keystat.ref[keycode] == NKEYREF_NC) {
					pc98->keyboard->keystat.ref[keycode] = ref;
					data = keycode;
				}
				else {
					pc98->keyboard->keystat.ref[keycode] = NKEYREF_NC;
					data = (REG8)(keycode + 0x80);
				}
				KEYBOARD_SEND(data);
			}
			if ((keycode == 0x71) || (keycode == 0x72)) {
				reloadled();
			}
		}
	}
}

void keystat_up(const UINT8 *key, REG8 keys, REG8 ref) {

	UINT8	keydata;
	UINT8	keycode;

	while(keys--) {
		keydata = *key++;
		keycode = (keydata & 0x7f);
		if (keycode <= 0x70) {
			if (pc98->keyboard->keystat.ref[keycode] == ref) {
				pc98->keyboard->keystat.ref[keycode] = NKEYREF_NC;
				KEYBOARD_SEND((REG8)(keycode + 0x80));
			}
		}
		else {
#if defined(SUPPORT_PC9801_119)
			if (pc98->keyboard->keyctrl.kbdtype < 2) // KEYBOARD MODE SHIFT SEPARATE DISABLE
#endif
			{
				if (keycode == 0x7d)
				{
					keycode = 0x70;
				}
			}
#if defined(SUPPORT_PC9801_119)
			if (pc98->keyboard->keyctrl.kbdtype < 3) // KEYBOARD MODE WINKEYS DISABLE
#endif
			{
				if (keycode >= 0x75)
				{
					continue;
				}
			}
			if ((pc98->system->config.XSHIFT) &&
				(((keycode == 0x70) && (pc98->system->config.XSHIFT & 1)) ||
				((keycode == 0x74) && (pc98->system->config.XSHIFT & 2)) ||
				((keycode == 0x73) && (pc98->system->config.XSHIFT & 4)))) {
				keydata |= 0x80;
			}
			if (!(keydata & 0x80)) {			// シフト
				if (pc98->keyboard->keystat.ref[keycode] != NKEYREF_NC) {
					pc98->keyboard->keystat.ref[keycode] = NKEYREF_NC;
					KEYBOARD_SEND((REG8)(keycode + 0x80));
					if ((keycode == 0x71) || (keycode == 0x72)) {
						reloadled();
					}
				}
			}
		}
	}
}

void keystat_resendstat(void) {

	REG8	i;

	for (i=0; i<0x80; i++) {
		if (pc98->keyboard->keystat.ref[i] != NKEYREF_NC) {
			keyboard_send(i);
		}
	}
	pc98->keyboard->keyrepeat_delay_flag = FALSE;
	pc98->keyboard->keyrepeat_index = 0;
}


// ----

void keystat_keydown(REG8 ref) {

	UINT8	shift;
const NKEYM	*nkey;

	if ((ref >= NKEY_USER) && (ref < (NKEY_USER + NKEY_USERKEYS))) {
		nkey = (NKEYM *)(pc98->keyboard->nkeytbl.user + (ref - NKEY_USER));
		keystat_down(nkey->key, nkey->keys, NKEYREF_USER);
	}
	else if (ref < NKEY_SYSTEM) {
		if (pc98->system->config.KEY_MODE) {
			shift = kbexflag[ref];
			if (shift & KBEX_JOYKEY) {
				pc98->keyboard->keystat.extkey |= (1 << (shift & 7));
				return;
			}
		}
		nkey = (NKEYM *)(pc98->keyboard->nkeytbl.key + ref);
		keystat_down(nkey->key, nkey->keys, ref);
	}
}

void keystat_keyup(REG8 ref) {

	UINT8	shift;
const NKEYM	*nkey;

	if ((ref >= NKEY_USER) && (ref < (NKEY_USER + NKEY_USERKEYS))) {
		nkey = (NKEYM *)(pc98->keyboard->nkeytbl.user + (ref - NKEY_USER));
		keystat_up(nkey->key, nkey->keys, NKEYREF_USER);
	}
	else if (ref < NKEY_SYSTEM) {
		if (pc98->system->config.KEY_MODE) {
			shift = kbexflag[ref];
			if (shift & KBEX_JOYKEY) {
				pc98->keyboard->keystat.extkey &= ~(1 << (shift & 7));
				return;
			}
		}
		nkey = (NKEYM *)(pc98->keyboard->nkeytbl.key + ref);
		keystat_up(nkey->key, nkey->keys, ref);
	}
}

void keystat_releaseref(REG8 ref) {

	REG8	i;

	for (i=0; i<0x80; i++) {
		if (pc98->keyboard->keystat.ref[i] == ref) {
			pc98->keyboard->keystat.ref[i] = NKEYREF_NC;
			KEYBOARD_SEND((REG8)(i + 0x80));
		}
	}
}

void keystat_resetjoykey(void) {

	REG8	i;

	pc98->keyboard->keystat.extkey = 0;
	for (i=0; i<0x80; i++) {
		if (kbexflag[i] & KBEX_JOYKEY) {
			keystat_releaseref(i);
		}
	}
}


void keystat_releasekey(REG8 key) {

	key &= 0x7f;
	if ((key != 0x71) && (key != 0x72)) {
		if (pc98->keyboard->keystat.ref[key] != NKEYREF_NC) {
			pc98->keyboard->keystat.ref[key] = NKEYREF_NC;
			KEYBOARD_SEND((REG8)(key + 0x80));
		}
	}
}

void keystat_allrelease(void) {

	REG8	i;

	for (i=0; i<0x80; i++) {
		keystat_releasekey(i);
	}
}


REG8 keystat_getjoy(void) {

	return(~pc98->keyboard->keystat.extkey);
}

REG8 keystat_getmouse(SINT16 *x, SINT16 *y) {

	REG8	btn;
	UINT8	acc;
	SINT16	tmp;
	REG8	ret;

	btn = ~pc98->keyboard->keystat.extkey;
	acc = btn | pc98->keyboard->keystat.mouselast;
	pc98->keyboard->keystat.mouselast = (UINT8)btn;
	tmp = 0;
	if (!(btn & 1)) {
		tmp -= mousedelta[pc98->keyboard->keystat.d_up];
	}
	if (!(acc & 1)) {
		if (pc98->keyboard->keystat.d_up < MOUSESTEPMAX) {
			pc98->keyboard->keystat.d_up++;
		}
	}
	else {
		pc98->keyboard->keystat.d_up = 0;
	}
	if (!(btn & 2)) {
		tmp += mousedelta[pc98->keyboard->keystat.d_dn];
	}
	if (!(acc & 2)) {
		if (pc98->keyboard->keystat.d_dn < MOUSESTEPMAX) {
			pc98->keyboard->keystat.d_dn++;
		}
	}
	else {
		pc98->keyboard->keystat.d_dn = 0;
	}
	*y += tmp;

	tmp = 0;
	if (!(btn & 4)) {
		tmp -= mousedelta[pc98->keyboard->keystat.d_lt];
	}
	if (!(acc & 4)) {
		if (pc98->keyboard->keystat.d_lt < MOUSESTEPMAX) {
			pc98->keyboard->keystat.d_lt++;
		}
	}
	else {
		pc98->keyboard->keystat.d_lt = 0;
	}
	if (!(btn & 8)) {
		tmp += mousedelta[pc98->keyboard->keystat.d_rt];
	}
	if (!(acc & 8)) {
		if (pc98->keyboard->keystat.d_rt < MOUSESTEPMAX) {
			pc98->keyboard->keystat.d_rt++;
		}
	}
	else {
		pc98->keyboard->keystat.d_rt = 0;
	}
	*x += tmp;

	ret = 0x5f;
	ret += (btn & 0x10) << 3;
	ret += (btn & 0x20);
	return(ret);
}


// ----

// キーコード変更

static REG8 cnvnewcode(REG8 oldcode) {

	switch(oldcode) {
		case 0x71:				// 通常caps
			return(0x81);

		case 0x72:				// 通常カナ
			return(0x82);

		case 0x79:				// メカニカルロックcaps
			return(0x71);

		case 0x7a:				// メカニカルロックkana
			return(0x72);

		case 0x76:
			return(0x90);		// NKEY_USER + 0

		case 0x77:
			return(0x91);		// NKEY_USER + 1

		default:
			return(oldcode);
	}
}

void keystat_senddata(REG8 data) {

	REG8	keycode;

	keycode = cnvnewcode((REG8)(data & 0x7f));
	if (!(data & 0x80)) {
		keystat_keydown(keycode);
	}
	else {
		keystat_keyup(keycode);
	}
}
void keystat_senddataraw(REG8 data) {

	REG8	keycode;

	keycode = (REG8)(data & 0x7f);
	if (!(data & 0x80)) {
		keystat_keydown(keycode);
	}
	else {
		keystat_keyup(keycode);
	}
}

void keystat_forcerelease(REG8 data) {

	REG8	keycode;

	keycode = cnvnewcode((REG8)(data & 0x7f));
	keystat_releasekey(keycode);
}

// Keyrepeat
static void keystat_send(REG8 data) {
	UINT8 keycode = data & 0x7f;
	int i;

	if(kbexflag[keycode] & KBEX_NONREP) {	// none repeat key
		keyboard_send(data);
		return;
	}
	if(!(data & 0x80))	{	// key down
		if(pc98->keyboard->keyrepeat_index >= KEYREPEAT_BUF_MAX) {	// keyreat buf full
			// Nothing
			return;
		}
		// If the keycode is stored in the repeat buffer, return
		for(i = 0; i < pc98->keyboard->keyrepeat_index; i++) {
			if(pc98->keyboard->keyrepeat_buf[i] == keycode) {
				return;
			}
		}
		// Add the keycode to keyrepeat buffer
		pc98->keyboard->keyrepeat_buf[pc98->keyboard->keyrepeat_index] = keycode;
		pc98->keyboard->keyrepeat_index++;
		// Delay flag ON
		pc98->keyboard->keyrepeat_delay_flag = TRUE;
		pc98->keyboard->keyrepeat_delay = GETTICK();
		// Send keycode(make)
		keyboard_send(data);
	} else {		// key up
		// Remove keycode from the keyrepeat buffer
		if(pc98->keyboard->keyrepeat_index) {
			for(i = pc98->keyboard->keyrepeat_index - 1; i >= 0; i--) {
				if(pc98->keyboard->keyrepeat_buf[i] == keycode) {
					// Remove keycode from the keyrepeat buffer
					if(i == pc98->keyboard->keyrepeat_index - 1) {
						pc98->keyboard->keyrepeat_delay_flag = TRUE;
						pc98->keyboard->keyrepeat_delay = GETTICK();
					}
					for(; i < pc98->keyboard->keyrepeat_index - 1; i++) {
						pc98->keyboard->keyrepeat_buf[i] = pc98->keyboard->keyrepeat_buf[i+1];
					}
					pc98->keyboard->keyrepeat_index--;
					break;
				}
			}
		}
		// Send keycode(break)
		keyboard_send(data);
	}
}

// keyrepeat interval processing
void keyrepeat_proc() {
	// If the keyrepeat buffer is empty, return
	if(!pc98->keyboard->keyrepeat_index) {
		return;
	}
	if(pc98->keyboard->keyrepeat_delay_flag) {	// If Delay flag is ON,
		UINT32 dt = GETTICK() - pc98->keyboard->keyrepeat_delay;
		// If it hasn't been (delay time - repeat time) yet, return
		if(dt < KEYREPEAT_DELAY - KEYREPEAT_INTERVAL) {
			return;
		}
		// Delay flag OFF
		pc98->keyboard->keyrepeat_delay_flag = FALSE;
		pc98->keyboard->keyrepeat_delay = 0;
		pc98->keyboard->keyrepeat_interval = GETTICK();
	} else {	// If Delay flag is OFF,
		UINT32 dt = GETTICK() - pc98->keyboard->keyrepeat_interval;
		// If is has been repeat time,
		if(dt >= KEYREPEAT_INTERVAL) {
			UINT8 keycode = pc98->keyboard->keyrepeat_buf[pc98->keyboard->keyrepeat_index-1];
			pc98->keyboard->keyrepeat_interval = GETTICK();
			keyboard_send(keycode | 0x80);
			keyboard_send(keycode);
		}

	}
}
