// The picture the Emu28+, Emu48+ and Emu71+ make of an Adaptive faceplate (facewin.c), as the app takes it: below the
// face a tile per annunciator, its text in black on white, and a tile per key, the key as pressed. The top byte of
// a pixel is the case's coverage; a tile that loses it is taken for a place outside the case and is not drawn.
//   test_face_picture FACE...
//
// GPL-2.0-or-later.
#include "facewin.c"

#if EMUXX == 28
#define ANNUNCIATORS	7
#elif EMUXX == 48
#define ANNUNCIATORS	6
#else
#define ANNUNCIATORS	(8*4)
#endif

HDC hWindowDC;
KmlAnnunciator pAnnunciator[ANNUNCIATORS];
BOOL bAllowScaling = TRUE;
UINT nBackgroundX, nBackgroundY, nBackgroundW, nBackgroundH;

static _HGDIOBJ bitmap;
static uint32_t *pixels;					// the picture, bottom up
static int width, height, failures;

VOID KmlLog(LPCTSTR s)					{}
BOOL DeleteObject(HGDIOBJ h)			{ return TRUE; }
BOOL SetRect(LPRECT r, int left, int top, int right, int bottom)
{
	r->left = left;
	r->top = top;
	r->right = right;
	r->bottom = bottom;
	return TRUE;
}
VOID GetScaledLcd(ScaleLcd *lcd)
{
	int cols = 0, rows = 0;

	np_face_matrix(skins[0].face,&cols,&rows);
	lcd->cols = cols;
	lcd->rows = rows;
}
HBITMAP CreateDIBSection(HDC dc, CONST BITMAPINFO *bmi, UINT usage, VOID **bits, HANDLE section, DWORD offset)
{
	width = bmi->bmiHeader.biWidth;
	height = bmi->bmiHeader.biHeight;
	free(pixels);
	*bits = pixels = calloc((size_t) width * height,sizeof(*pixels));
	return &bitmap;
}

// The picture as the app keeps it: the Emu48+ has the alpha of the canvas there already, the others the inverse
static uint32_t Pixel(int x, int y)		{ return pixels[(size_t) (height - 1 - y) * width + x]; }
#if EMUXX == 48
static int Coverage(int x, int y)		{ return Pixel(x,y) >> 24; }
#else
static int Coverage(int x, int y)		{ return 255 - (Pixel(x,y) >> 24); }
#endif

static void Face(const char *name, int isCompact)
{
	FaceSkin *skin = &skins[0];
	char error[512];
	UINT i, x, y;
	int annunciators = 0, keys = 0;

	memset(skins,0,sizeof(skins));
	skin->face = np_face_load(name,error,sizeof(error));
	if (!skin->face) { printf("FAIL %s: %s\n",name,error); ++failures; return; }
	if (isCompact && !np_face_has_compact(skin->face)) { np_face_free(skin->face); return; }
	np_face_set_compact(skin->face,isCompact);
	if (!BuildSkin(skin,NULL,0,0,0)) { printf("FAIL %s: no picture\n",name); ++failures; np_face_free(skin->face); return; }
	for (i = 0; i < ANNUNCIATORS; ++i)
	{
		const KmlAnnunciator *a = &skin->ann[i];
		int ink = 0, ground = 0, open = 0;

		if (!a->nCx) continue;
		++annunciators;
		for (y = 0; y < a->nCy; ++y) for (x = 0; x < a->nCx; ++x)
		{
			int c = Pixel(a->nDx + x,a->nDy + y) & 0xFF;

			if (Coverage(a->nDx + x,a->nDy + y) != 255) ++open;
			else if (c < 96) ++ink;
			else if (c > 224) ++ground;
		}
		if (open || !ink || !ground)
		{
			printf("FAIL %s%s: annunciator %u has %d pixels of ink, %d of ground, %d outside the case\n",name,isCompact ? " compact" : "",i + 1,ink,ground,open);
			++failures;
		}
	}
	for (i = 0; i < skin->count; ++i)			// a key without a picture of its own as pressed: half as bright, the same edge
	{
		const KmlButton *b = &skin->button[i];
		const RECT *r = &skin->cover[i];
		int left = (int) b->nDx - ((int) b->nOx - r->left), top = (int) b->nDy - ((int) b->nOy - r->top), wrong = 0, code;
		bool bDown;

		np_face_key(skin->face,skin->keyOf[i],&code,&bDown);
		if (bDown) continue;
		++keys;
		for (y = 0; y < (UINT) (r->bottom - r->top); ++y) for (x = 0; x < (UINT) (r->right - r->left); ++x)
			if (Coverage(left + x,top + y) != Coverage(r->left + x,r->top + y)) ++wrong;
		if (wrong)
		{
			printf("FAIL %s%s: key %d as pressed has %d pixels with another coverage\n",name,isCompact ? " compact" : "",code,wrong);
			++failures;
		}
	}
	printf("%s%s: %d annunciators, %d keys without a picture of their own as pressed\n",strrchr(name,'/') ? strrchr(name,'/') + 1 : name,isCompact ? " compact" : "",annunciators,keys);
	if (!annunciators) { printf("FAIL %s: no annunciators\n",name); ++failures; }
	np_face_free(skin->face);
}

int main(int argc, char **argv)
{
	int i;

	if (argc < 2) { printf("FAIL no faces\n"); return 1; }
	for (i = 1; i < argc; ++i) { Face(argv[i],0); Face(argv[i],1); }
	free(pixels);
	if (failures) printf("%d failures\n",failures); else printf("annunciators and pressed keys: ok\n");
	return failures != 0;
}
