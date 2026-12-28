#include	<compiler.h>
#include	<dosio.h>
#include	<pccore.h>
#include	<io/iocore.h>

#include	<diskimage/fddfile.h>
#include	"diskimage/fd/fdd_d88.h"

#define		D88BUFSIZE		0x6000
#define		D88TRACKMAX		10600



static UINT32 nexttrackptr(FDDFILE fdd, UINT32 fptr, UINT32 last) {

	int		t;
	UINT32	cur;

	for (t=0; t<164; t++) {
		cur = fdd->inf.d88.ptr[t];
		if ((cur > fptr) && (cur < last)) {
			last = cur;
		}
	}
	return(last);
}


// ----

static BRESULT d88trk_flushdata(D88TRK trk) {

	FDDFILE		fdd;
	FILEH		fh;

	fdd = trk->fdd;
	if ((fdd == NULL) || (trk->size == 0) || (!trk->write)) {
		goto dtfd_exit;
	}
	if (fdd->protect) {
		goto dtfd_exit;
	}
	fh = file_open(fdd->fname);
	if (fh == FILEH_INVALID) {
		goto dtfd_err1;
	}
	if ((file_seek(fh, trk->fptr, FSEEK_SET) != trk->fptr) ||
		(file_write(fh, trk->buf, trk->size) != trk->size)) {
		goto dtfd_err2;
	}
	if (file_close(fh) != 0) {
		return(FAILURE);
	}

dtfd_exit:
	trk->fdd = NULL;
	trk->write = FALSE;
	trk->size = 0;
	return(SUCCESS);

dtfd_err2:
	file_close(fh);

dtfd_err1:
	return(FAILURE);
}

static BRESULT d88trk_read(D88TRK trk, FDDFILE fdd, UINT track, UINT type) {

	UINT8	rpm;
	FILEH	fh;
	UINT32	fptr;
	UINT32	size;

	if (d88trk_flushdata(trk) != SUCCESS) {
		return(FAILURE);
	}
	if (track >= 164) {
		goto dtrd_err1;
	}

	rpm = pc98->io->fdc.rpm[pc98->io->fdc.us];
	switch(fdd->inf.d88.fdtype_major) {
		case DISKTYPE_2D:
			TRACEOUT(("DISKTYPE_2D"));
			if ((rpm) || (type != DISKTYPE_2DD) || (track & 2)) {
				goto dtrd_err1;
			}
			track = ((track >> 1) & 0xfe) | (track & 1);
			break;

		case DISKTYPE_2DD:
			if ((rpm) || (type != DISKTYPE_2DD)) {
				goto dtrd_err1;
			}
			break;

		case DISKTYPE_2HD:
			if (CTRL_FDMEDIA != DISKTYPE_2HD) {
				goto dtrd_err1;
			}
			if ((fdd->inf.d88.fdtype_minor == 0) && (rpm)) {
				goto dtrd_err1;
			}
			break;

		default:
			goto dtrd_err1;
	}

	fptr = fdd->inf.d88.ptr[track];
	if (fptr < sizeof(_D88HEAD) || fptr >= fdd->inf.d88.fd_size) {
		goto dtrd_err1;
	}
	size = nexttrackptr(fdd, fptr, fdd->inf.d88.fd_size) - fptr;
	if (size > D88BUFSIZE) {
		size = D88BUFSIZE;
	}
	fh = file_open_rb(fdd->fname);
	if (fh == FILEH_INVALID) {
		goto dtrd_err1;
	}
	if ((file_seek(fh, (long)fptr, FSEEK_SET) != (long)fptr) ||
		(file_read(fh, trk->buf, size) != size)) {
		goto dtrd_err2;
	}
	file_close(fh);

	trk->fdd = fdd;
	trk->track = track;
	trk->type = type;
	trk->fptr = fptr;
	trk->size = size;
	trk->write = FALSE;
	return(SUCCESS);

dtrd_err2:
	file_close(fh);

dtrd_err1:
	return(FAILURE);
}


static BRESULT rpmcheck(D88SEC sec) {

	FDDFILE	fdd = pc98->floppy->fddfile + pc98->io->fdc.us;
	UINT8	rpm;

	rpm = pc98->io->fdc.rpm[pc98->io->fdc.us];
	switch(fdd->inf.d88.fdtype_major) {
		case DISKTYPE_2D:
		case DISKTYPE_2DD:
			if (rpm) {
				return(FAILURE);
			}
			break;

		case DISKTYPE_2HD:
			if (fdd->inf.d88.fdtype_minor == 0) {
				if (rpm) {
					return(FAILURE);
				}
			}
			else {
				if (sec->rpm_flg != rpm) {
					return(FAILURE);
				}
			}
			break;

		default:
			return(FAILURE);
	}
	return(SUCCESS);
}


// ----

BRESULT fdd_flush_d88(void) {

	D88TRK	trk;

	trk = &pc98->floppy->d88trk;
	return d88trk_flushdata(trk);
}

static BRESULT trkseek(FDDFILE fdd, UINT track) {

	D88TRK	trk;
	BRESULT	r;

	trk = &pc98->floppy->d88trk;
	if ((trk->fdd == fdd) && (trk->track == track) &&
		(trk->type == CTRL_FDMEDIA)) {
		r = SUCCESS;
	}
	else {
		r = d88trk_read(trk, fdd, track, CTRL_FDMEDIA);
	}
	return(r);
}


static D88SEC searchsector_d88(BOOL check) {			// ver0.29

	UINT8	*p;
	UINT	sec;
	UINT	pos = 0;
	UINT	nsize;
	UINT	sectors;
	UINT	secsize;

	if (pc98->io->fdc.N < 8) {
		nsize = 128 << pc98->io->fdc.N;
	}
	else {
		nsize = 128 << 8;
	}

	p = pc98->floppy->d88trk.buf;
	for (sec=0; sec<40; ) {
		if (pos + sizeof(_D88SEC) > pc98->floppy->d88trk.size ||
			pos + sizeof(_D88SEC) + MIN(nsize, LOADINTELWORD(((D88SEC)p)->size)) > pc98->floppy->d88trk.size) {
			break;
		}

		if ((((D88SEC)p)->c == pc98->io->fdc.C) &&
			(((D88SEC)p)->h == pc98->io->fdc.H) &&
			(((D88SEC)p)->r == pc98->io->fdc.R) &&
			(((D88SEC)p)->n == pc98->io->fdc.N) &&
			(!rpmcheck((D88SEC)p))) {

			// ver0.29
			if (check) {
				if ((pc98->io->fdc.mf != 0xff) &&
					!((pc98->io->fdc.mf ^ (((D88SEC)p)->mfm_flg)) & 0x40)) {
					break;
				}
			}
			return((D88SEC)p);
		}
		sectors = LOADINTELWORD(((D88SEC)p)->sectors);
		if (++sec >= sectors) {
			break;
		}

		secsize = LOADINTELWORD(((D88SEC)p)->size);
		secsize += sizeof(_D88SEC);
		pos += secsize;
		if (pos >= pc98->floppy->d88trk.size) {
			break;
		}
		p += secsize;
	}
	return(NULL);
}


// ----

//BRESULT fddd88_set(FDDFILE fdd, const OEMCHAR *fname, int ro) {
BRESULT fdd_set_d88(FDDFILE fdd, FDDFUNC fdd_fn, const OEMCHAR *fname, int ro) {

	short	attr;
	FILEH	fh;
	UINT	rsize;
	int		i;

//	fddd88_eject(fdd);	//	削除(kai9)
	attr = file_attr(fname);
	if (attr & 0x18) {
		goto fdst_err;
	}
	if(attr & FILEATTR_READONLY) {
		ro = 1;
	}
	if(!ro) {
		if(attr & FILEATTR_READONLY) {
			ro = 1;
		}
	}
	if(ro) {
		fh = file_open_rb(fname);
	} else {
		fh = file_open(fname);
	}
	if (fh == FILEH_INVALID) {
		goto fdst_err;
	}
	FILELEN length = file_getsize(fh);
	rsize = file_read(fh, &fdd->inf.d88.head, sizeof(fdd->inf.d88.head));
	file_close(fh);
	if (rsize != sizeof(fdd->inf.d88.head)) {
		goto fdst_err;
	}
	fdd->type = DISKTYPE_D88;
	fdd->protect = ((attr & 1) || (fdd->inf.d88.head.protect & 0x10) ||
															(ro))?TRUE:FALSE;
	fdd->inf.d88.fdtype_major = fdd->inf.d88.head.fd_type >> 4;
	fdd->inf.d88.fdtype_minor = fdd->inf.d88.head.fd_type & 0x0f;
	fdd->inf.d88.fd_size = LOADINTELDWORD(fdd->inf.d88.head.fd_size);
	if (fdd->inf.d88.fd_size < sizeof(_D88HEAD) || fdd->inf.d88.fd_size > length) {
		return(FAILURE);
	}
	for (i=0; i<164; i++) {
		fdd->inf.d88.ptr[i] = LOADINTELDWORD(fdd->inf.d88.head.trackp[i]);
	}
	//	処理関数群を登録(kai9)
	fdd_fn->eject = fdd_eject_d88;
	fdd_fn->diskaccess = fdd_diskaccess_d88;
	fdd_fn->seek = fdd_seek_d88;
	fdd_fn->seeksector = fdd_seeksector_d88;
	fdd_fn->read = fdd_read_d88;
	fdd_fn->write = fdd_write_d88;
	fdd_fn->readid = fdd_readid_d88;
	fdd_fn->writeid = fdd_dummy_xxx;
	fdd_fn->formatinit = fdd_formatinit_d88;
	fdd_fn->formating = fdd_formating_d88;
	fdd_fn->isformating = fdd_isformating_d88;
	//
	return(SUCCESS);

fdst_err:
	return(FAILURE);
}

//BRESULT fddd88_eject(FDDFILE fdd) {
BRESULT fdd_eject_d88(FDDFILE fdd) {

	if (pc98->floppy->d88trk.fdd == fdd) {
		return fdd_flush_d88();
	}
//	共通関数部へ移動(kai9)
//	fdd->fname[0] = '\0';
//	fdd->type = DISKTYPE_NOTREADY;
//	ZeroMemory(&fdd->inf.d88.head, sizeof(fdd->inf.d88.head));
	return(SUCCESS);
}


//BRESULT fdd_diskaccess_d88(void) {									// ver0.31
BRESULT fdd_diskaccess_d88(FDDFILE fdd) {

//	FDDFILE	fdd = fddfile + fdc.us;
	UINT8	rpm;

	rpm = pc98->io->fdc.rpm[pc98->io->fdc.us];
	switch(fdd->inf.d88.fdtype_major) {
		case DISKTYPE_2D:
		case DISKTYPE_2DD:
			if ((rpm) || (CTRL_FDMEDIA != DISKTYPE_2DD)) {
				return(FAILURE);
			}
			break;

		case DISKTYPE_2HD:
			if (CTRL_FDMEDIA != DISKTYPE_2HD) {
				return(FAILURE);
			}
			if ((fdd->inf.d88.fdtype_minor == 0) && (rpm)) {
				return(FAILURE);
			}
			break;

		default:
			return(FAILURE);

	}
	return(SUCCESS);
}

//BRESULT fdd_seek_d88(void) {
BRESULT fdd_seek_d88(FDDFILE fdd) {

//	FDDFILE	fdd = fddfile + fdc.us;
TRACEOUT(("D88 seek trkseek[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
	return(trkseek(fdd, (pc98->io->fdc.ncn << 1) + pc98->io->fdc.hd));
}

//BRESULT fdd_seeksector_d88(void) {
BRESULT fdd_seeksector_d88(FDDFILE fdd) {

//	FDDFILE	fdd = fddfile + fdc.us;

TRACEOUT(("D88 seeksector trkseek[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
	if (trkseek(fdd, (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd)) {
TRACEOUT(("D88 seeksector FAILURE trkseek[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
		return(FAILURE);
	}
	if (!searchsector_d88(FALSE)) {
TRACEOUT(("D88 seeksector FAILURE searchsector[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
		return(FAILURE);
	}
	return(SUCCESS);
}

//BRESULT fdd_read_d88(void) {
BRESULT fdd_read_d88(FDDFILE fdd) {

//	FDDFILE		fdd = fddfile + fdc.us;
	D88SEC		p;
	UINT		size;
	UINT		secsize;

TRACEOUT(("D88 read trkseek[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
	pc98->floppy->fddlasterror = 0x00;
	if (trkseek(fdd, (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd)) {
TRACEOUT(("D88 read FAILURE trkseek[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
		pc98->floppy->fddlasterror = 0xe0;
		return(FAILURE);
	}
	p = searchsector_d88(TRUE);
	if (!p) {
TRACEOUT(("D88 read FAILURE searchsector_d88[%03d]", (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd));
		pc98->floppy->fddlasterror = 0xc0;
		return(FAILURE);
	}
	if (pc98->io->fdc.N < 8) {
		size = 128 << pc98->io->fdc.N;
	}
	else {
		size = 128 << 8;
	}
	pc98->io->fdc.bufcnt = size;
	ZeroMemory(pc98->io->fdc.buf, size);
	secsize = LOADINTELWORD(p->size);
	if (size > secsize) {
		size = secsize;
	}
	if (size) {
		CopyMemory(pc98->io->fdc.buf, p+1, size);
	}
	pc98->floppy->fddlasterror = p->stat;
TRACEOUT(("D88 read FDC Result Status[%02x]", p->stat));
TRACEOUT(("D88 read C:%02x,H:%02x,R:%02x,N:%02x", pc98->io->fdc.C, pc98->io->fdc.H, pc98->io->fdc.R, pc98->io->fdc.N));
TRACEOUT(("D88 read dump"));
TRACEOUT(("\t%02x %02x %02x %02x %02x %02x %02x %02x",
		 pc98->io->fdc.buf[0x00], pc98->io->fdc.buf[0x01], pc98->io->fdc.buf[0x02], pc98->io->fdc.buf[0x03], pc98->io->fdc.buf[0x04], pc98->io->fdc.buf[0x05], pc98->io->fdc.buf[0x06], pc98->io->fdc.buf[0x07]));
	return(SUCCESS);
}

//BRESULT fdd_write_d88(void) {
BRESULT fdd_write_d88(FDDFILE fdd) {

//	FDDFILE		fdd = fddfile + fdc.us;
	D88SEC		p;
	UINT		size;
	UINT		secsize;

	if (fdd->protect) {
		return(FAILURE);
	}

	pc98->floppy->fddlasterror = 0x00;
	if (trkseek(fdd, (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd)) {
		pc98->floppy->fddlasterror = 0xe0;
		return(FAILURE);
	}
	p = searchsector_d88(FALSE);
	if (!p) {
		pc98->floppy->fddlasterror = 0xc0;
		return(FAILURE);
	}
	if (pc98->io->fdc.N < 8) {
		size = 128 << pc98->io->fdc.N;
	}
	else {
		size = 128 << 8;
	}
	secsize = LOADINTELWORD(p->size);
	if (size > secsize) {
		size = secsize;
	}
	if (size) {
		CopyMemory(p+1, pc98->io->fdc.buf, size);
		pc98->floppy->d88trk.write = TRUE;
	}
	pc98->floppy->fddlasterror = 0x00;
	return(SUCCESS);
}

//BRESULT fdd_readid_d88(void) {
BRESULT fdd_readid_d88(FDDFILE fdd) {

//	FDDFILE	fdd = fddfile + fdc.us;
	UINT8	*p;
	UINT	sec;
	UINT	pos = 0;
	UINT	sectors;
	UINT	secsize;

	pc98->floppy->fddlasterror = 0x00;
	if (trkseek(fdd, (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd)) {
		pc98->floppy->fddlasterror = 0xe0;
		return(FAILURE);
	}
	p = pc98->floppy->d88trk.buf;
	for (sec=0; sec<40; ) {
		if (pos + sizeof(_D88SEC) > pc98->floppy->d88trk.size) {
			break;
		}
		sectors = LOADINTELWORD(((D88SEC)p)->sectors);
		if ((sec == pc98->io->fdc.crcn) && (!rpmcheck((D88SEC)p))) {			// ver0.31
			/* 170101 ST modified to work on Windows 9x/2000 form ... */
			if (++pc98->io->fdc.crcn >= sectors) {
				pc98->io->fdc.crcn = 0;
				/* np21w rev36 removed */
				//if(fdc.mt) {
				//	fdc.hd ^= 1;
				//	if (fdc.hd == 0) {
				//		fdc.treg[fdc.us]++;
				//	}
				//}
				//else {
				//	fdc.treg[fdc.us]++;
				//}
			}
			pc98->io->fdc.C = pc98->io->fdc.treg[pc98->io->fdc.us];
			pc98->io->fdc.H = pc98->io->fdc.hd;
			pc98->io->fdc.R = ((D88SEC)p)->r;
			pc98->io->fdc.N = ((D88SEC)p)->n;
			//fdc.crcn++;
			//if (fdc.crcn >= sectors) {
			//	fdc.crcn = 0;
			//}
			/* 170101 ST modified to work on Windows 9x/2000 ... to */
			if ((pc98->io->fdc.mf == 0xff) ||
					((pc98->io->fdc.mf ^ (((D88SEC)p)->mfm_flg)) & 0x40)) {
				pc98->floppy->fddlasterror = 0x00;
				return(SUCCESS);
			}
		}
		if (++sec >= sectors) {
			break;
		}
		secsize = LOADINTELWORD(((D88SEC)p)->size);
		secsize += sizeof(_D88SEC);
		pos += secsize;
		if (pos >= pc98->floppy->d88trk.size) {
			break;
		}
		p += secsize;
	}
	pc98->io->fdc.crcn = 0x00;
	pc98->floppy->fddlasterror = 0xe0;											// ver0.31
	return(FAILURE);
}


// --------------------------------------------------------------------------

// えーと…こんなところにあって大丈夫？
static BRESULT fileappend(FILEH hdl, FDDFILE fdd,
									UINT32 ptr, long last, long apsize) {

	long	length;
	UINT	size;
	int		t;
	UINT8	tmp[0x400];							// Stack 0x1000->0x400
	UINT32	cur;

	if (fdd->protect || ptr > (UINT32)last) {
		return(FAILURE);
	}
	length = last - ptr;
	while(length) {
		if (length >= (long)(sizeof(tmp))) {
			size = sizeof(tmp);
		}
		else {
			size = length;
		}
		length -= size;
		FILEPOS from = (FILEPOS)ptr + length;
		if (file_seek(hdl, from, FSEEK_SET) != from ||
			file_read(hdl, tmp, size) != size ||
			file_seek(hdl, from + apsize, FSEEK_SET) != from + apsize ||
			file_write(hdl, tmp, size) != size) {
			return(FAILURE);
		}
	}

	for (t=0; t<164; t++) {
		cur = fdd->inf.d88.ptr[t];
		if ((cur != 0) && (cur >= ptr)) {
			cur += apsize;
			fdd->inf.d88.ptr[t] = cur;
			STOREINTELDWORD(fdd->inf.d88.head.trackp[t], cur);
		}
	}
	return(SUCCESS);
}


static BRESULT endoftrack(UINT fmtsize, UINT8 sectors) {

	FDDFILE	fdd = pc98->floppy->fddfile + pc98->io->fdc.us;

	D88SEC	d88sec;
	FILEH	hdl;
	int		i;
	UINT	trk;
	long	fpointer;
	long	endpointer;
	long	lastpointer;
	long	trksize;
	int		ptr;
	long	apsize;

	trk = (pc98->io->fdc.treg[pc98->io->fdc.us] << 1) + pc98->io->fdc.hd;
	if (fdd->protect || trk >= D88_TRACKMAX || !sectors || fmtsize > D88BUFSIZE) {
		return(FAILURE);
	}

	ptr = 0;
	for (i=0; i<(int)sectors; i++) {
		if (ptr + sizeof(_D88SEC) > fmtsize) {
			return(FAILURE);
		}
		d88sec = (D88SEC)(pc98->floppy->d88trk.buf + ptr);
		STOREINTELWORD(d88sec->sectors, sectors);
		ptr += LOADINTELWORD(d88sec->size);
		ptr += sizeof(_D88SEC);
	}

	if ((UINT)ptr != fmtsize) {
		return(FAILURE);
	}
	hdl = file_open(fdd->fname);
	if (hdl == FILEH_INVALID) {
		return(FAILURE);
	}
	FILELEN length = file_getsize(hdl);
	if (length < fdd->inf.d88.fd_size || length > INT32_MAX - fmtsize) {
		goto format_error;
	}
	lastpointer = (long)length;
	fpointer = fdd->inf.d88.ptr[trk];
	if (fpointer == 0) {
		for (i=trk; i>=0; i--) {					// 新規トラック
			fpointer = fdd->inf.d88.ptr[i];
			if (fpointer) {
				break;
			}
		}
		if (fpointer) {								// ヒットした
			fpointer = nexttrackptr(fdd, fpointer, fdd->inf.d88.fd_size);
		}
		else {
			fpointer = sizeof(_D88HEAD);
		}
		endpointer = fpointer;
	}
	else {										// トラックデータは既にある
		endpointer = nexttrackptr(fdd, fpointer, fdd->inf.d88.fd_size);
	}
	if (fpointer < (long)sizeof(_D88HEAD) || endpointer < fpointer || endpointer > lastpointer) {
		goto format_error;
	}
	trksize = endpointer - fpointer;
	if ((apsize = (long)fmtsize - trksize) > 0) {
								// 書き込むデータのほーが大きい
		if (fileappend(hdl, fdd, endpointer, lastpointer, apsize) != SUCCESS) {
			goto format_error;
		}
		fdd->inf.d88.fd_size += apsize;
		STOREINTELDWORD(fdd->inf.d88.head.fd_size, fdd->inf.d88.fd_size);
	}
	fdd->inf.d88.ptr[trk] = fpointer;
	STOREINTELDWORD(fdd->inf.d88.head.trackp[trk], fpointer);
	if (file_seek(hdl, fpointer, FSEEK_SET) != fpointer ||
		file_write(hdl, pc98->floppy->d88trk.buf, fmtsize) != fmtsize ||
		file_seek(hdl, 0, FSEEK_SET) != 0 ||
		file_write(hdl, &fdd->inf.d88.head, sizeof(_D88HEAD)) != sizeof(_D88HEAD)) {
		goto format_error;
	}
	return file_close(hdl) == 0 ? SUCCESS : FAILURE;

format_error:
	file_close(hdl);
	return(FAILURE);
}


//BRESULT fdd_formatinit_d88(void) {
BRESULT fdd_formatinit_d88(FDDFILE fdd) {

	if (!fdd->protect && pc98->io->fdc.treg[pc98->io->fdc.us] < 82 && fdd_flush_d88() == SUCCESS) {
		pc98->floppy->formating = TRUE;
		pc98->floppy->formatsec = 0;
		pc98->floppy->formatpos = 0;
		pc98->floppy->formatwrt = 0;
		return(SUCCESS);
	}
	return(FAILURE);
}

	// todo アンフォーマットとか ディスク１周した時の切り捨てとか…
//BRESULT fdd_formating_d88(const UINT8 *ID) {
BRESULT fdd_formating_d88(FDDFILE fdd, const UINT8 *ID) {

//	FDDFILE	fdd = fddfile + fdc.us;

	UINT	size;
	D88SEC	d88sec;

	if (!pc98->floppy->formating) {
		return(FAILURE);
	}
	if (pc98->io->fdc.N < 8) {
		size = 128 << pc98->io->fdc.N;
	}
	else {
		size = 128 << 8;
	}
	if ((pc98->floppy->formatpos + sizeof(_D88SEC) + size) < D88TRACKMAX) {
		d88sec = (D88SEC)(pc98->floppy->d88trk.buf + pc98->floppy->formatpos);
		ZeroMemory(d88sec, sizeof(_D88SEC));
		d88sec->c = ID[0];
		d88sec->h = ID[1];
		d88sec->r = ID[2];
		d88sec->n = ID[3];
		STOREINTELWORD(d88sec->size, size);
		if ((fdd->inf.d88.fdtype_major == DISKTYPE_2HD) &&
			(fdd->inf.d88.fdtype_minor != 0)) {
			d88sec->rpm_flg = pc98->io->fdc.rpm[pc98->io->fdc.us];
		}
		FillMemory(d88sec + 1, size, pc98->io->fdc.d);
		pc98->floppy->formatpos += sizeof(_D88SEC);
		pc98->floppy->formatpos += size;
		pc98->floppy->formatwrt++;
	}
	pc98->floppy->formatsec++;
//	TRACE_("format sec", pc98->floppy->formatsec);
//	TRACE_("format wrt", pc98->floppy->formatwrt);
//	TRACE_("format max", fdc.sc);
//	TRACE_("format pos", pc98->floppy->formatpos);
	if (pc98->floppy->formatsec >= pc98->io->fdc.sc) {
		pc98->floppy->formating = FALSE;
		return endoftrack(pc98->floppy->formatpos, pc98->floppy->formatwrt);
	}
	return(SUCCESS);
}

//BOOL fdd_isformating_d88(void) {
BOOL fdd_isformating_d88(FDDFILE fdd) {

	return(pc98->floppy->formating);
}
