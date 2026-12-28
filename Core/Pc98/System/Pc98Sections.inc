const SFENTRY sections[] = {
	{ "PCCORE", 0, STATFLAG_BIN | STATFLAG_BWD_COMPATIBLE, &pc98->system->timing, sizeof(pc98->system->timing) },
	{ "CPU286", 0, STATFLAG_BIN, &CPU_STATSAVE, sizeof(CPU_STATSAVE) },
#if defined(CPUCORE_IA32)
	{ "CPUID", 0, STATFLAG_BIN, &pc98->cpu->id, sizeof(pc98->cpu->id) },
	{ "CPUMSR", 0, STATFLAG_BIN, &pc98->cpu->msr, sizeof(pc98->cpu->msr) },
#endif
	{ "MEMORY", 0, STATFLAG_MEM, NULL, 0x130000 },
	{ "EXTMEM", 0, STATFLAG_EXT, NULL, 0 },
#if defined(SUPPORT_PC9821)
	{ "VRAMEX", 0, STATFLAG_BIN, pc98->video->vramex, sizeof(pc98->video->vramex) },
#endif
	{ "ARTIC", 0, STATFLAG_BIN, &pc98->io->artic, sizeof(pc98->io->artic) },
	{ "CGROM", 0, STATFLAG_BIN, &pc98->io->cgrom, sizeof(pc98->io->cgrom) },
	{ "CGWINDOW", 0, STATFLAG_BIN, &pc98->io->cgwindow, sizeof(pc98->io->cgwindow) },
	{ "CRTC", 0, STATFLAG_BIN, &pc98->io->grcg, sizeof(pc98->io->grcg) },
	{ "CRTC2", 0, STATFLAG_BIN, &pc98->io->crtc, sizeof(pc98->io->crtc) },
	{ "DMAC", 0, STATFLAG_DMA, &pc98->io->dmac, sizeof(pc98->io->dmac) },
	{ "EGC", 0, STATFLAG_EGC, NULL, 0 },
	{ "EPSON", 0, STATFLAG_EPSON, NULL, 0 },
	{ "FDC", 0, STATFLAG_BIN, &pc98->io->fdc, sizeof(pc98->io->fdc) },
	{ "EMSIO", 0, STATFLAG_BIN, &pc98->io->emsio, sizeof(pc98->io->emsio) },
	{ "GDC1", 0, STATFLAG_BIN, &pc98->io->gdc, sizeof(pc98->io->gdc) },
	{ "GDC2", 0, STATFLAG_BIN, &pc98->io->gdcs, sizeof(pc98->io->gdcs) },
	{ "PIT", 0, STATFLAG_BIN, &pc98->io->pit, sizeof(pc98->io->pit) },
	{ "MOUSE", 0, STATFLAG_BIN, &pc98->io->mouseif, sizeof(pc98->io->mouseif) },
	{ "NECIO", 0, STATFLAG_BIN, &pc98->io->necio, sizeof(pc98->io->necio) },
	{ "NMIIO", 0, STATFLAG_BIN, &pc98->io->nmiio, sizeof(pc98->io->nmiio) },
	{ "NP2SYSPORT", 0, STATFLAG_BIN, &pc98->io->np2sysp, sizeof(pc98->io->np2sysp) },
	{ "PIC", 0, STATFLAG_BIN, &pc98->io->pic, sizeof(pc98->io->pic) },
	{ "RS232C", 0, STATFLAG_BIN, &pc98->io->rs232c, sizeof(pc98->io->rs232c) },
#if defined(SUPPORT_RS232C_FIFO)
	{ "RS232CFIFO", 0, STATFLAG_BIN, &pc98->io->rs232cfifo, sizeof(pc98->io->rs232cfifo) },
#endif
	{ "SYSTEMPORT", 0, STATFLAG_BIN, &pc98->io->sysport, sizeof(pc98->io->sysport) },
	{ "uPD4990", 0, STATFLAG_BIN, &pc98->io->uPD4990, sizeof(pc98->io->uPD4990) },
#if defined(SUPPORT_HRTIMER)
	{ "uPD4990HRT", 0, STATFLAG_BIN | STATFLAG_BWD_COMPATIBLE, &pc98->io->uPD4990HRT, sizeof(pc98->io->uPD4990HRT) },
#endif
#if defined(SUPPORT_PC9821) && defined(SUPPORT_PCI)
	{ "PCI", 0, STATFLAG_BIN, &pc98->io->pcidev, sizeof(pc98->io->pcidev) },
#endif
	{ "VRAMCTRL", 0, STATFLAG_BIN, &pc98->video->vramop, sizeof(pc98->video->vramop) },
	{ "TEXTRAM", 0, STATFLAG_BIN, &pc98->text->tramflag, sizeof(pc98->text->tramflag) },
	{ "GAIJI", 0, STATFLAG_GIJ, NULL, 0 },
	{ "EVENT", 0, STATFLAG_EVT, NULL, 0 },
	{ "CALENDAR", 0, STATFLAG_BIN, &pc98->rtc->cal, sizeof(pc98->rtc->cal) },
	{ "KEYSTAT", 0, STATFLAG_BIN, &pc98->keyboard->keyctrl, sizeof(pc98->keyboard->keyctrl) },
	{ "PALEVENT", 0, STATFLAG_BIN, &pc98->palette->palevent, sizeof(pc98->palette->palevent) },
	{ "CBUSPNP", 0, STATFLAG_BIN | STATFLAG_BWD_COMPATIBLE | STATFLAG_FWD_COMPATIBLE, &pc98->pnp->cbuspnp, sizeof(pc98->pnp->cbuspnp) },
	{ "MPU98II", 0, STATFLAG_BIN, &pc98->midi->mpu98, sizeof(pc98->midi->mpu98) },
#if defined(SUPPORT_SMPU98)
	{ "SMPU98", 0, STATFLAG_BIN, &pc98->smpu->smpu98, sizeof(pc98->smpu->smpu98) },
#endif
	{ "CMMPU98", 0, STATFLAG_COM, (void*)0, 0 },
	{ "CMRS232C", 0, STATFLAG_COM, (void*)1, 0 },
#if defined(SUPPORT_SMPU98)
	{ "CMSMPUA", 0, STATFLAG_COM, (void*)2, 0 },
	{ "CMSMPUB", 0, STATFLAG_COM, (void*)3, 0 },
#endif

#if !defined(DISABLE_SOUND)
	{ "FMBOARD", 0, STATFLAG_FM, NULL, 0 },
	{ "WAVESTAR", 0, STATFLAG_BIN | STATFLAG_BWD_COMPATIBLE | STATFLAG_FWD_COMPATIBLE, &pc98->wave->wavestar, sizeof(pc98->wave->wavestar) },
	{ "BEEP", 0, STATFLAG_BIN, &pc98->beep->generator, sizeof(pc98->beep->generator) },
#endif
#if defined(SUPPORT_IDEIO)
	{ "IDE", 0, STATFLAG_BIN | STATFLAG_BWD_COMPATIBLE, &pc98->ide->ideio, sizeof(pc98->ide->ideio) },
#endif
#if defined(SUPPORT_SCSI)
	{ "SCSI", 0, STATFLAG_BIN, &pc98->scsi->scsiio, sizeof(pc98->scsi->scsiio) },
	#if defined(SUPPORT_NP2SCSI)
	{ "NP2STOR", 0, STATFLAG_BIN | STATFLAG_BWD_COMPATIBLE, &np2stor, sizeof(np2stor) },
	#endif
#endif
#if defined(SUPPORT_PC9861K)
	{ "PC9861K", 0, STATFLAG_BIN, &pc98->serial->pc9861k, sizeof(pc98->serial->pc9861k) },
#endif
#if defined(BIOS_IO_EMULATION)
	{ "BIOSIOEMU", 0, STATFLAG_BIN, &pc98->bios->biosioemu, sizeof(pc98->bios->biosioemu) },
#endif
#if defined(SUPPORT_PC9821) && defined(SUPPORT_PCI)
	{ "PEGC", 0, STATFLAG_BIN, &pc98->io->pegc, sizeof(pc98->io->pegc) },
#endif
#if defined(USE_CUSTOM_HOOKINST)
	{ "BIOSHOOK", 0, STATFLAG_BIN, &bioshookinfo, sizeof(bioshookinfo) },
#endif
	{ "KBDQUEUE", 0, STATFLAG_BIN, &pc98->io->keybrd, sizeof(pc98->io->keybrd) },
	{ "KBDKEYS", 0, STATFLAG_BIN, &pc98->keyboard->keystat, sizeof(pc98->keyboard->keystat) },
	{ "MOUSEX", 0, STATFLAG_BIN, &pc98->mouseX, sizeof(pc98->mouseX) },
	{ "MOUSEY", 0, STATFLAG_BIN, &pc98->mouseY, sizeof(pc98->mouseY) },
	{ "BUTTONS", 0, STATFLAG_BIN, &pc98->buttons, sizeof(pc98->buttons) },
	{ "JOYSTICK", 0, STATFLAG_BIN, &pc98->joystick, sizeof(pc98->joystick) },
	{ "PITMODE", 0, STATFLAG_BIN, &pc98->io->beepMode, sizeof(pc98->io->beepMode) },
	{ "PITPHASE", 0, STATFLAG_BIN, &pc98->io->beepPhase, sizeof(pc98->io->beepPhase) },
	{ "EGCPLANES", 0, STATFLAG_BIN, &pc98->io->planes, sizeof(pc98->io->planes) },
	{ "POINTER", 0, STATFLAG_BIN, &pc98->io->pointer, sizeof(pc98->io->pointer) },
	{ "UARTBUF", 0, STATFLAG_BIN, &pc98->io->serial, sizeof(pc98->io->serial) },
	{ "FDDHEAD", 0, STATFLAG_BIN, pc98->motor->head, sizeof(pc98->motor->head) },
	{ "FDDERROR", 0, STATFLAG_BIN, &pc98->floppy->fddlasterror, sizeof(pc98->floppy->fddlasterror) },
	{ "FDDBIOS", 0, STATFLAG_BIN, &pc98->floppy->fddbioscmd, sizeof(pc98->floppy->fddbioscmd) },
	{ "FDDFMT", 0, STATFLAG_BIN, &pc98->floppy->formating, sizeof(pc98->floppy->formating) },
	{ "FDDFMTSEC", 0, STATFLAG_BIN, &pc98->floppy->formatsec, sizeof(pc98->floppy->formatsec) },
	{ "FDDFMTWRT", 0, STATFLAG_BIN, &pc98->floppy->formatwrt, sizeof(pc98->floppy->formatwrt) },
	{ "FDDFMTPOS", 0, STATFLAG_BIN, &pc98->floppy->formatpos, sizeof(pc98->floppy->formatpos) },
	{ "FDDFMTBUF", 0, STATFLAG_BIN, pc98->floppy->d88trk.buf, sizeof(pc98->floppy->d88trk.buf) },
	{ "FDCXFER", 0, STATFLAG_BIN, &pc98->io->transfer, sizeof(pc98->io->transfer) },
	{ "MMO", 0, STATFLAG_BIN, &pc98->sound->orchestra, sizeof(pc98->sound->orchestra) },
	{ "BEPOFFSET", 0, STATFLAG_BIN, &pc98->beep->offset, sizeof(pc98->beep->offset) },
	{ "PCMCTRL", 0, STATFLAG_BIN, &pc98->sound->pcm, sizeof(pc98->sound->pcm) },
	{ "CODEC", 0, STATFLAG_BIN, &pc98->sound->codec, sizeof(pc98->sound->codec) },
	{ "CDLEVEL", 0, STATFLAG_BIN, &pc98->ide->cdda, sizeof(pc98->ide->cdda) },
	{ "MIXCLOCK", 0, STATFLAG_BIN, &pc98->mixer->soundcfg.lastclock, sizeof(pc98->mixer->soundcfg.lastclock) },
	{ "MPUCOUNT", 0, STATFLAG_BIN, &pc98->midi->mpu98_writecounter, sizeof(pc98->midi->mpu98_writecounter) },
	{ "SMPUCOUNT", 0, STATFLAG_BIN, &pc98->smpu->smpu98_writecounter, sizeof(pc98->smpu->smpu98_writecounter) },
	{ "BEEPRING", 0, STATFLAG_BEEP_RING, NULL, 0 },
	{ "REPEAT", 0, STATFLAG_REPEAT, NULL, 0 },
	{ "TERMINATE", 0, STATFLAG_TERM, NULL, 0 }
};
