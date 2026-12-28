/**
 *	@file	fontmng.c
 *	@brief	Implementation of the font manager
 */

#include <compiler.h>
#include <fontmng.h>


#include "ank12.res"


/*! Font face */
static char s_sFontName[MAX_PATH] = "./default.ttf";

/**
 * @brief Handle
 */
struct TagFontManager
{
	int			fontsize;
	UINT		fonttype;


#if defined(FONTMNG_CACHE)
	UINT		caches;
	UINT		cachehead;
	FNTCTBL		cache[FONTMNG_CACHE];
#endif	/* defined(FONTMNG_CACHE) */
};
typedef struct TagFontManager		*FNTMNG;	/*!< Defines handle */

#if defined(FONTMNG_CACHE)
/**
 *
 */
static BOOL fdatgetcache(FNTMNG fhdl, UINT16 c, FNTDAT *pfdat)
{
	BOOL	r;
	FNTCTBL	*fct;
	UINT	pos;
	UINT	prev;
	UINT	cnt;

	r = FALSE;
	fct = fhdl->cache;
	cnt = fhdl->caches;
	pos = fhdl->cachehead;
	prev = FONTMNG_CACHE;
	while (cnt--)
	{
		if (fct[pos].str != c)
		{
			prev = pos;
			pos = fct[pos].next;
			continue;
		}
		if (prev < FONTMNG_CACHE)
		{
			fct[prev].next = fct[pos].next;
			fct[pos].next = (UINT16)fhdl->cachehead;
			fhdl->cachehead = pos;
		}
		r = TRUE;
		break;
	}
	if (r == FALSE)
	{
		if (fhdl->caches < FONTMNG_CACHE)
		{
			pos = fhdl->caches;
			fhdl->caches++;
		}
		else
		{
			pos = prev;
		}
		fct[pos].str = c;
		fct[pos].next = (UINT16)fhdl->cachehead;
		fhdl->cachehead = pos;
	}
	if (pfdat)
	{
		*pfdat = (FNTDAT)(((UINT8 *)(fhdl + 1)) + (pos * fhdl->fontalign));
	}
	return r;
}
#endif	/* defined(FONTMNG_CACHE) */

/**
 * Initialize
 * @retval SUCCESS Succeeded
 * @retval FAILURE Failed
 */
BRESULT fontmng_init(void)
{

	return SUCCESS;
}

/**
 * Sets font face
 * @param[in] name name
 */
void fontmng_setdeffontname(const char *name)
{
	milstr_ncpy(s_sFontName, name, NELEMENTS(s_sFontName));
}

/**
 * Creates instance
 */
void *fontmng_create(int size, UINT type, const char *fontface)
{
	int		fontalign;
	int		fontwork;
	int		allocsize;
	FNTMNG	ret;


	if (size < 0)
	{
		size = -size;
	}
	if (size < 6)
	{
		size = 6;
	}
	else if (size > 128)
	{
		size = 128;
	}


	if (size < ANKFONTSIZE)
	{
		return NULL;
	}


	fontalign = sizeof(_FNTDAT) + (size * size);
	fontalign = (fontalign + 3) & (~3);
#if defined(FONTMNG_CACHE)
	fontwork = fontalign * FONTMNG_CACHE;
#else
	fontwork = fontalign;
#endif

	allocsize = sizeof(*ret) + fontwork;
	ret = (FNTMNG)_MALLOC(allocsize, "font mng");
	if (ret == NULL)
	{
		return NULL;
	}

	memset(ret, 0, allocsize);
	ret->fontsize = size;
	ret->fonttype = type;


	return ret;
}

/**
 * Destroy
 * @param[in] hdl Handle
 */
void fontmng_destroy(void *hdl)
{
	FNTMNG _this;

	_this = (FNTMNG)hdl;
	if (_this)
	{


		_MFREE(_this);
	}
}

/**
 * Sets font header
 * @param[in] _this Instance
 * @param[out] fdat Data header
 * @param[in] s Glyph data
 */
static void AnkSetFontHeader(FNTMNG _this, FNTDAT fdat, int width)
{
	if (_this->fonttype & FDAT_PROPORTIONAL)
	{
		fdat->width = width;
		fdat->pitch = width + 1;
		fdat->height = _this->fontsize;
	}
	else
	{
		fdat->width = MAX(width, _this->fontsize >> 1);
		fdat->pitch = (_this->fontsize >> 1) + 1;
		fdat->height = _this->fontsize;
	}
}

/**
 * Gets font length
 * @param[in] _this Instance
 * @param[out] fdat Data
 * @param[in] c Charactor
 */
static void AnkGetLength1(FNTMNG _this, FNTDAT fdat, UINT16 c)
{
	c = c - 0x20;
	if ((c < 0) || (c >= 0x60))
	{
		c = 0x1f;							/* '?' */
	}
	AnkSetFontHeader(_this, fdat, ankfont[c * ANKFONTSIZE]);
}

/**
 * Gets font face (TTF)
 * @param[in] _this Instance
 * @param[out] fdat Data
 * @param[in] c Charactor
 */
static void AnkGetFont1(FNTMNG _this, FNTDAT fdat, UINT16 c)
{
const UINT8	*src;
	int		width;
	UINT8	*dst;
	int		x;
	int		y;

	c = c - 0x20;
	if ((c < 0) || (c >= 0x60))
	{
		c = 0x1f;							/* '?' */
	}
	src = ankfont + (c * ANKFONTSIZE);
	width = *src++;
	AnkSetFontHeader(_this, fdat, width);
	dst = (UINT8 *)(fdat + 1);
	memset(dst, 0, fdat->width * fdat->height);
	dst += ((fdat->height - ANKFONTSIZE) / 2) * fdat->width;
	dst += (fdat->width - width) / 2;
	for (y = 0; y < (ANKFONTSIZE - 1); y++)
	{
		dst += fdat->width;
		for (x = 0; x < width; x++)
		{
			dst[x] = (src[0] & (0x80 >> x)) ? 0xff : 0x00;
		}
		src++;
	}
}


#define GetLength1		AnkGetLength1		/*!< length function */
#define GetFont1		AnkGetFont1			/*!< face function */


/**
 * Get charactor
 * @param[in,out] lppString Pointer
 * @return Charactor
 */
static UINT16 GetChar(const char** lppString)
{
	const char *lpString;
	UINT16 c;

	lpString = *lppString;
	if (lpString == NULL)
	{
		return 0;
	}

	c = 0;
	if ((lpString[0] & 0x80) == 0)
	{
		c = lpString[0] & 0x7f;
		lpString++;
	}
	else if (((lpString[0] & 0xe0) == 0xc0) && ((lpString[1] & 0xc0) == 0x80))
	{
		c = ((lpString[0] & 0x1f) << 6) | (lpString[1] & 0x3f);
		lpString += 2;
	}
	else if (((lpString[0] & 0xf0) == 0xe0) && ((lpString[1] & 0xc0) == 0x80) && ((lpString[2] & 0xc0) == 0x80))
	{
		c = ((lpString[0] & 0x0f) << 12) | ((lpString[1] & 0x3f) << 6) | (lpString[2] & 0x3f);
		lpString += 3;
	}

	*lppString = lpString;
	return c;
}

/**
 * Get font size
 * @param[in] hdl Handle
 * @param[in] lpString String
 * @param[out] pt Size
 * @retval SUCCESS Succeeded
 * @retval FAILURE Failed
 */
BRESULT fontmng_getsize(void *hdl, const char *lpString, POINT_T *pt)
{
	FNTMNG _this;
	int nWidth;
	UINT16 c;
	_FNTDAT fontData;

	_this = (FNTMNG)hdl;
	if ((_this == NULL) || (lpString == NULL))
	{
		return FAILURE;
	}

	nWidth = 0;
	while (1 /* EVER */)
	{
		c = GetChar(&lpString);
		if (c == 0)
		{
			break;
		}
		GetLength1(_this, &fontData, c);
		nWidth += fontData.pitch;
	}

	if (pt)
	{
		pt->x = nWidth;
		pt->y = _this->fontsize;
	}
	return SUCCESS;
}

/**
 * Get draw area
 * @param[in] hdl Handle
 * @param[in] lpString String
 * @param[out] pt An area
 * @retval SUCCESS Succeeded
 * @retval FAILURE Failed
 */
BRESULT fontmng_getdrawsize(void *hdl, const char *lpString, POINT_T *pt)
{
	FNTMNG _this;
	int nWidth;
	int nPosX;
	UINT16 c;
	_FNTDAT fontData;

	_this = (FNTMNG)hdl;
	if (_this == NULL)
	{
		return FAILURE;
	}

	nWidth = 0;
	nPosX = 0;
	while (1 /* EVER */)
	{
		c = GetChar(&lpString);
		if (c == 0)
		{
			break;
		}
		GetLength1(_this, &fontData, c);
		nWidth = nPosX + MAX(fontData.width, fontData.pitch);
		nPosX += fontData.pitch;
	}
	if (pt)
	{
		pt->x = nWidth;
		pt->y = _this->fontsize;
	}
	return SUCCESS;
}

/**
 * Get font data
 * @param[in] hdl Handle
 * @param[in] lpString String
 * @return Data
 */
FNTDAT fontmng_get(void *hdl, const char *lpString)
{
	FNTMNG _this;
	UINT16 c;
	FNTDAT fontData;

	_this = (FNTMNG)hdl;
	if (_this  == NULL)
	{
		return NULL;
	}

	c = GetChar(&lpString);
	if (c == 0)
	{
		return NULL;
	}

#if defined(FONTMNG_CACHE)
	if (fdatgetcache(_this, c, &fontData))
	{
		return fontData;
	}
#else	/*! defined(FONTMNG_CACHE) */
	fontData = (FNTDAT)(_this + 1);
#endif	/*! defined(FONTMNG_CACHE) */

	GetFont1(_this, fontData, c);
	return fontData;
}
