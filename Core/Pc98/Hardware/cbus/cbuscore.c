#include	<compiler.h>
#include	<pccore.h>
#include	<io/iocore.h>
#include	<cbus/cbuscore.h>
#include	<cbus/cbuspnp.h>
#include	<cbus/ideio.h>
#include	<cbus/sasiio.h>
#include	<cbus/scsiio.h>
#include	<cbus/pc9861k.h>
#include	<cbus/mpu98ii.h>
#ifdef SUPPORT_SMPU98
#include	<cbus/smpu98.h>
#endif
#include	<io/bmsio.h>

static const FNIORESET resetfn[] = {
			cbuspnp_reset,
#if defined(SUPPORT_IDEIO)
			ideio_reset,
#endif
#if defined(SUPPORT_SCSI)
			scsiio_reset,
#endif
#if defined(SUPPORT_PC9861K)
			pc9861k_reset,
#endif
#if defined(SUPPORT_PEGC)
			pegc_reset,
#endif
			mpu98ii_reset,
#if defined(SUPPORT_SMPU98)
			smpu98_reset,
#endif
#if defined(SUPPORT_BMS)
			bmsio_reset,
#endif
	};

static const FNIOBIND bindfn[] = {
			cbuspnp_bind,
#if defined(SUPPORT_IDEIO)
			ideio_bind,
#endif
#if defined(SUPPORT_SCSI)
			scsiio_bind,
#endif
#if defined(SUPPORT_PC9861K)
			pc9861k_bind,
#endif
#if defined(SUPPORT_PEGC)
			pegc_bind,
#endif
			mpu98ii_bind,
#if defined(SUPPORT_SMPU98)
			smpu98_bind,
#endif
#if defined(SUPPORT_BMS)
			bmsio_bind,
#endif
	};


void cbuscore_reset(const NP2CFG *pConfig) {

	iocore_cbreset(resetfn, NELEMENTS(resetfn), pConfig);
}

void cbuscore_bind(void) {

	iocore_cbbind(bindfn, NELEMENTS(bindfn));
}


void cbuscore_attachsndex(UINT port, const IOOUT *out, const IOINP *inp) {

	UINT	i;
	IOOUT	outfn;
	IOINP	inpfn;

	for (i=0; i<4; i++) {
		outfn = out[i];
		if (outfn) {
			iocore_attachsndout(port, outfn);
		}
		inpfn = inp[i];
		if (inpfn) {
			iocore_attachsndinp(port, inpfn);
		}
		port += 2;
	}
}
void cbuscore_detachsndex(UINT port) {

	UINT	i;

	for (i=0; i<4; i++) {
		iocore_detachsndout(port);
		iocore_detachsndinp(port);
		port += 2;
	}
}

