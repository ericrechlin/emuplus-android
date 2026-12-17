/*
 *   kml.h
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2010 Christoph Gieﬂelink
 *   Modified for Emu71+ in 2026 (see CHANGES-PLUS.md)
 *
 */

#define LEX_BLOCK   0
#define LEX_COMMAND 1
#define LEX_PARAM   2

typedef enum eTokenId
{
	TOK_NONE, //0
	TOK_ANNUNCIATOR, //1
	TOK_BACKGROUND, //2
	TOK_IFPRESSED, //3
	TOK_RESETFLAG, //4
	TOK_SCANCODE, //5
	TOK_HARDWARE, //6
	TOK_MENUITEM, //7
	TOK_SYSITEM, //8
	TOK_INTEGER, //9
	TOK_SETFLAG, //10
	TOK_RELEASE, //11
	TOK_VIRTUAL, //12
	TOK_INCLUDE, //13
	TOK_NOTFLAG, //14
	TOK_STRING, //15
	TOK_GLOBAL, //16
	TOK_AUTHOR, //17
	TOK_BITMAP, //18
	TOK_ZOOMXY, //19
	TOK_OFFSET, //20
	TOK_BUTTON, //21
	TOK_IFFLAG, //22
	TOK_ONDOWN, //23
	TOK_NOHOLD, //24
	TOK_LOCALE, //25
	TOK_OPAQUE, //26
	TOK_TITLE, //27
	TOK_OUTIN, //28
	TOK_PATCH, //29
	TOK_PRINT, //30
	TOK_DEBUG, //31
	TOK_COLOR, //32
	TOK_MODEL, //33
	TOK_CLASS, //34
	TOK_PRESS, //35
	TOK_IFMEM, //36
	TOK_SCALE, //37
	TOK_TYPE, //38
	TOK_SIZE, //39
	TOK_DOWN, //40
	TOK_ZOOM, //41
	TOK_ELSE, //42
	TOK_ONUP, //43
	TOK_ICON, //44
	TOK_EOL, //45
	TOK_MAP, //46
	TOK_ROM, //47
	TOK_LCD, //48
	TOK_END, //49
	TOK_FACE, //50
	TOK_COMPACT, //51
	TOK_FACEPIXELS, //52
	TOK_ALTERNATEFACE, //53
	TOK_TERMINAL, TOK_TERMINALCOLORS, TOK_TERMINALZOOM,
	TOK_TERMINALTALLFACE, TOK_TERMINALCROP, TOK_TERMINALSIDEFACE, TOK_TERMINALHINTOFFSET, TOK_TERMINALBOTTOMRIM, TOK_TERMINALTOPCROP
} TokenId;

#define TYPE_NONE    00
#define TYPE_INTEGER 01
#define TYPE_STRING  02

typedef struct KmlToken
{
	TokenId eId;
	DWORD   nParams;
	DWORD   nLen;
	LPCTSTR szName;
} KmlToken;

typedef struct KmlLine
{
	struct KmlLine* pNext;
	TokenId eCommand;
	DWORD_PTR nParam[6];
} KmlLine;

typedef struct KmlBlock
{
	TokenId eType;
	DWORD nId;
	struct KmlLine*  pFirstLine;
	struct KmlBlock* pNext;
} KmlBlock;

#define BUTTON_NOHOLD  0x0001
#define BUTTON_VIRTUAL 0x0002
typedef struct KmlButton
{
	UINT nId;
	BOOL bDown;
	UINT nType;
	DWORD dwFlags;
	UINT nOx, nOy;
	UINT nDx, nDy;
	UINT nCx, nCy;
	UINT nOut, nIn;
	KmlLine* pOnDown;
	KmlLine* pOnUp;
} KmlButton;

typedef struct KmlAnnunciator
{
	UINT nOx, nOy;
	UINT nDx, nDy;
	UINT nCx, nCy;
	INT nOpaque;								// the Opaque command: 0, 1 or 2; -1 without one
} KmlAnnunciator;

// the mode of an annunciator (SCALE.H) when its block has no Opaque command
#define OPAQUE_DEFAULT 0							// transparent

extern KmlBlock* pKml;
extern KmlAnnunciator pAnnunciator[8*4];
extern BOOL DisplayChooseKml(CHAR cType,LPTSTR selected);
extern VOID FreeBlocks(KmlBlock* pBlock);
extern VOID DrawAnnunciator(UINT nId, BOOL bSet, BOOL bLit, DWORD dwColor);
extern VOID ReloadButtons(WORD *Keyboard_Row, UINT nSize);
extern VOID RefreshButtons(RECT *rc);
extern BOOL MouseIsButton(DWORD x, DWORD y);
extern VOID MouseButtonDownAt(UINT nFlags, DWORD x, DWORD y);
extern VOID MouseButtonUpAt(UINT nFlags, DWORD x, DWORD y);
extern VOID MouseMovesTo(UINT nFlags, DWORD x, DWORD y);
extern INT  KmlButtonAt(DWORD x, DWORD y);
extern VOID KmlReleaseButton(UINT nId);
LPCTSTR KmlAsset(LPCTSTR filename, LPTSTR path);
void KmlTerminalKey(UINT id, BOOL press);
extern VOID RunKey(BYTE nId, BOOL bPressed);
extern VOID PlayKey(UINT nOut, UINT nIn, BOOL bPressed);
extern BOOL InitKML(LPCTSTR szFilename, BOOL bNoLog);
extern VOID KillKML(VOID);

VOID KmlTrace(const char *szStage);
