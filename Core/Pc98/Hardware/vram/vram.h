
#ifndef VRAMCALL
#define	VRAMCALL
#endif

typedef struct {
	UINT	operate;
#if !defined(CPUSTRUC_MEMWAIT)
	UINT	tramwait;
	UINT	vramwait;
	UINT	grcgwait;
#endif
#if defined(SUPPORT_PC9821)
	UINT8	mio1[4]; // PEGC Packed-pixel Mode バンク切り替え(mio1[0〜1] E0004H, mio1[2〜3] E0006H)
	UINT8	mio2[0x100]; // PEGC MMIOレジスタ(mio2[0〜1] E0100H 〜 E0200H)
#endif
} _VRAMOP, *VRAMOP;

// operate:		bit0	access page
//				bit1	egc enable
//				bit2	grcg bit6
//				bit3	grcg bit7
//				bit4	analog enable
//				bit5	pc9821 vga

enum {
	VOPBIT_ACCESS	= 0,
	VOPBIT_EGC		= 1,
	VOPBIT_GRCG		= 2,
	VOPBIT_ANALOG	= 4,
	VOPBIT_VGA		= 5
};

//	VOP_ACCESSBIT	= 0x01,
//	VOP_EGCBIT		= 0x02,
//	VOP_GRCGBIT		= 0x0c,
//	VOP_ANALOGBIT	= 0x10,

//	VOP_ACCESSMASK	= ~(0x01),
//	VOP_EGCMASK		= ~(0x02),
//	VOP_GRCGMASK	= ~(0x0c),
//	VOP_ANALOGMASK	= ~(0x10)

#ifdef __cplusplus
extern "C" {
#endif

struct Pc98VideoMemory {
	_VRAMOP vramop;
	UINT8 tramupdate[0x1000];
	UINT8 vramupdate[0x8000];
	UINT8 vramex[0x80000];
};

void vram_initialize(void);

#if !defined(CPUSTRUC_MEMWAIT)
#define	MEMWAIT_TRAM	pc98->video->vramop.tramwait
#define	MEMWAIT_VRAM	pc98->video->vramop.vramwait
#define	MEMWAIT_GRCG	pc98->video->vramop.grcgwait
#endif

#ifdef __cplusplus
}
#endif

