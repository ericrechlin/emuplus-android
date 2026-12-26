/*
 *   portcfg.c
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2010 Christoph Gieﬂelink
 *   Modified for Emu71+ in 2026 (see CHANGELOG.md)
 *
 */
#include "pch.h"
#include "resource.h"
#include "Emu71.h"
#include "TCPIP.H"
#include "ops.h"
#include "io.h"

#define IRAMSIG		0xEDDDDD3B				// independent RAM signature (byte reverse order)

typedef struct _NUMSTR
{
	DWORD	dwData;							// data as number
	LPCTSTR	lpszData;						// data as string
} NUMSTR, *PNUMSTR;

typedef struct _PORTCFG
{
	UINT	nIndex;							// logical no. in port queue
	UINT	nType;							// MODULETYPE
	DWORD	dwBase;							// base address of module
	DWORD	dwSize;							// size of hybrid chip in nibbles
	DWORD	dwChips;						// internal no. of chips
	LPBYTE	pbyData;						// pointer to original data
	TCHAR	szFileName[MAX_PATH];			// filename for ROM
	LPSTR	lpszAddrOut;					// tcp/ip address of HPIL target server
	WORD	wPortOut;						// tcp/ip port of HPIL target server
	WORD	wPortIn;						// tcp/ip port of my HPIL receive server
	PPORTTCPIP psTcp;						// tcp/ip settings of original HPIL module
	struct _PORTCFG *pNext;					// next module in same queue
} PORTCFG, *PPORTCFG;

// ports to select
static LPCTSTR lpszPorts[] =
{
	_T("Port 0"), _T("Port 1"), _T("Port 2"), _T("Port 3"), _T("Port 4"), _T("Port 5")
};

// valid module types
static NUMSTR sModType[] =
{
	{ TYPE_RAM,  _T("RAM")  },
	{ TYPE_ROM,  _T("ROM")  },
	{ TYPE_HRD,  _T("HRD")  },
	{ TYPE_HPIL, _T("HPIL") }
};

// valid hard wired module address
static NUMSTR sHrdAddr[] =
{
	{ 0x00000, _T("00000") },
	{ 0xE0000, _T("E0000") }
};

// valid RAM / ROM sizes
static NUMSTR sMod[] =
{
	{          0, _T("Datafile")  },
	{       1024, _T("512 Byte")  },
	{   1 * 2048, _T("1K Byte")   },
	{   2 * 2048, _T("2K Byte")   },
	{   4 * 2048, _T("4K Byte")   },
	{   8 * 2048, _T("8K Byte")   },
	{  16 * 2048, _T("16K Byte")  },
	{  32 * 2048, _T("32K Byte")  },
	{  64 * 2048, _T("64K Byte")  },
	{  96 * 2048, _T("96K Byte")  },
	{ 128 * 2048, _T("128K Byte") },
	{ 160 * 2048, _T("160K Byte") },
	{ 192 * 2048, _T("192K Byte") }
};

// no. of chips in hybrid module
static LPCTSTR lpszChips[] =
{
	_T("Auto"), _T("1"), _T("2"), _T("3"), _T("4"), _T("5"), _T("6"), _T("7"), _T("8")
};

static BOOL		bChanged[ARRAYSIZEOF(lpszPorts)];
static PPORTCFG psPortCfg[ARRAYSIZEOF(lpszPorts)];

static VOID DelPort(UINT nPort);
static INT_PTR OnEditTcpIpSettings(HWND hDlg,PPORTCFG psCfg);

//################
//#
//#    Helper Functions
//#
//################

static UINT GetModuleID(UINT nType)
{
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(sModType); ++i)
	{
		if ((UINT) sModType[i].dwData == nType)
			return i;
	}
	return (UINT) -1;
}

static VOID LoadCurrPortConfig(VOID)
{
	UINT i,j;

	// scan each port
	for (i = 0; i < ARRAYSIZEOF(psPortCfg); ++i)
	{
		PPORTDATA psData  = psExtPortData[i];
		PPORTCFG  *ppsCfg = &psPortCfg[i];

		_ASSERT(i < ARRAYSIZEOF(bChanged));
		bChanged[i] = FALSE;

		// plugged module in port
		for (j = 0; psData != NULL; ++j)	// walk through all modules
		{
			*ppsCfg = (PPORTCFG) calloc(1,sizeof(*psPortCfg[0]));

			(*ppsCfg)->nIndex = j;
			(*ppsCfg)->nType  = psData->sInfo.nType;

			if ((*ppsCfg)->nType == TYPE_HPIL)
			{
				// in MM I/O dataset only device name is interesting
				(*ppsCfg)->lpszAddrOut = (LPSTR) malloc(psData->psTcp->dwAddrSize+1);
				CopyMemory((*ppsCfg)->lpszAddrOut,psData->psTcp->lpszAddrOut,psData->psTcp->dwAddrSize+1);
				(*ppsCfg)->wPortOut = psData->psTcp->wPortOut;
				(*ppsCfg)->wPortIn  = psData->psTcp->wPortIn;

				// reference to the original data
				(*ppsCfg)->psTcp = psData->psTcp;

				// followed by TYPE_ROM dataset with rest of the valid data
				psData = psData->pNext;
				_ASSERT(psData != NULL && psData->sInfo.nType == TYPE_ROM);
			}

			if ((*ppsCfg)->nType == TYPE_HRD)
			{
				(*ppsCfg)->dwBase = psData->psCfg[0].dwBase;
			}
			else
			{
				(*ppsCfg)->dwBase = 0x00000;
			}
			(*ppsCfg)->dwSize  = psData->sInfo.dwSize;
			(*ppsCfg)->dwChips = psData->sInfo.dwChips;
			(*ppsCfg)->pbyData = psData->pbyData;
			(*ppsCfg)->pNext   = NULL;

			if (psData->pszName != NULL)
			{
				lstrcpyn((*ppsCfg)->szFileName,psData->pszName,ARRAYSIZEOF(psPortCfg[0]->szFileName));
			}
			else
			{
				(*ppsCfg)->szFileName[0] = 0;
			}

			psData = psData->pNext;
			ppsCfg = &(*ppsCfg)->pNext;
		}
	}
	return;
}

static VOID SaveTcpIpSettings(PPORTCFG cfg)
{
	PPORTTCPIP tcp = cfg->psTcp;
	LPSTR old = tcp->lpszAddrOut;

	tcp->lpszAddrOut = cfg->lpszAddrOut;
	tcp->dwAddrSize = (DWORD) strlen(cfg->lpszAddrOut);
	tcp->wPortOut = cfg->wPortOut;
	tcp->wPortIn = cfg->wPortIn;
	cfg->lpszAddrOut = old;
}

// The data of a module from its file. The dialog has read the file before,
// but it can be gone or unreadable by now. The module is empty then: it must
// not stay without memory, the memory mapping uses it all the same.
static VOID LoadModuleFile(LPCTSTR szFilename,PPORTDATA psData)
{
	CONST DWORD dwSize = psData->sInfo.dwSize;

	if (!MapFile(szFilename,&psData->pbyData,&psData->sInfo.dwSize))
	{
		psData->sInfo.dwSize = dwSize;
		psData->pbyData = (LPBYTE) calloc(dwSize,sizeof(*psData->pbyData));
		AbortMessage(_T("The file of a module cannot be loaded. The module is empty."));
	}
	return;
}

static VOID SaveCurrPortConfig(VOID)
{
	UINT i,j,nIndex;
	BOOL bHpil;

	// scan each port
	for (i = 0; i < ARRAYSIZEOF(psPortCfg); ++i)
	{
		PPORTCFG cfg;
		_ASSERT(i < ARRAYSIZEOF(bChanged));

		for (cfg = psPortCfg[i]; cfg != NULL; cfg = cfg->pNext)
			if (cfg->psTcp != NULL) SaveTcpIpSettings(cfg);

		if (bChanged[i])					// port configuration changed
		{
			PPORTCFG  psCfg    = psPortCfg[i];
			PPORTDATA *ppsData = &psExtPortData[i];

			Chipset.HST |= MP;				// module pulled

			nIndex = 0;						// logical no. in instrument port queue

			while (psCfg != NULL)			// walk through all config modules
			{
				// module index not equal
				if (nIndex != psCfg->nIndex)
				{
					// insert new module in ppsData
					if (psCfg->nIndex == (UINT) -1)
					{
						PPORTDATA psRomData;

						PPORTDATA psDataNext = *ppsData;

						_ASSERT(psCfg->dwSize > 0);
						_ASSERT(psCfg->dwChips > 0);

						// create chip data
						*ppsData = (PPORTDATA) calloc(1,sizeof(*psExtPortData[0]));

						(*ppsData)->sInfo.dwStructSize = sizeof(psExtPortData[0]->sInfo);
						(*ppsData)->sInfo.dwCfgSize    = sizeof(*psExtPortData[0]->psCfg) * psCfg->dwChips;
						(*ppsData)->sInfo.nType        = psCfg->nType;
						(*ppsData)->sInfo.dwSize       = psCfg->dwSize;
						(*ppsData)->sInfo.dwChips      = psCfg->dwChips;
						(*ppsData)->sInfo.bHybrid      = TRUE;

						// chip configuration data
						(*ppsData)->psCfg = (PSATCFG) calloc(1,(*ppsData)->sInfo.dwCfgSize);

						switch ((*ppsData)->sInfo.nType)
						{
						case TYPE_RAM:
							(*ppsData)->dwNameSize = 0;
							(*ppsData)->pszName    = NULL;

							// given filename to preload data?
							if (*psCfg->szFileName != 0)
							{
								// preload data
								LoadModuleFile(psCfg->szFileName,*ppsData);
							}
							else
							{
								// normal memory allocation
								(*ppsData)->pbyData = (LPBYTE) calloc((*ppsData)->sInfo.dwSize,sizeof(*(*ppsData)->pbyData));
							}
							break;
						case TYPE_HRD:
							for (j = 0; j < (*ppsData)->sInfo.dwChips; ++j)
							{
								// TYPE_HRD is a hard wired ROM module
								(*ppsData)->psCfg[j].bCfg   = TRUE;
								(*ppsData)->psCfg[j].dwBase = (psCfg->dwBase
															   + j * (  (*ppsData)->sInfo.dwSize
																	  / (*ppsData)->sInfo.dwChips)
															  );
							}
							// no break
						case TYPE_ROM:
							(*ppsData)->dwNameSize = lstrlen(psCfg->szFileName);
							(*ppsData)->pszName = DuplicateString(psCfg->szFileName);
							LoadModuleFile((*ppsData)->pszName,*ppsData);
							break;
						case TYPE_HPIL:
							// create a copy of the chip data
							psRomData = (PPORTDATA) malloc(sizeof(*psExtPortData[0]));
							*psRomData = **ppsData;

							// overwrite data for the HPIL entry
							(*ppsData)->sInfo.dwCfgSize    = sizeof(*psExtPortData[0]->psCfg);
							(*ppsData)->sInfo.dwSize       = 16;
							(*ppsData)->sInfo.dwChips      = 1;
							(*ppsData)->sInfo.bHybrid      = FALSE;

							// chip configuration data
							(*ppsData)->psCfg = (PSATCFG) calloc(1,(*ppsData)->sInfo.dwCfgSize);

							// tcp/ip settings
							(*ppsData)->psTcp = (PPORTTCPIP) calloc(1,sizeof(*(*ppsData)->psTcp));
							(*ppsData)->psTcp->dwAddrSize = (DWORD) strlen(psCfg->lpszAddrOut);
							(*ppsData)->psTcp->lpszAddrOut = (LPSTR) malloc((*ppsData)->psTcp->dwAddrSize+1);
							CopyMemory((*ppsData)->psTcp->lpszAddrOut,psCfg->lpszAddrOut,(*ppsData)->psTcp->dwAddrSize+1);
							(*ppsData)->psTcp->wPortOut = psCfg->wPortOut;
							(*ppsData)->psTcp->wPortIn  = psCfg->wPortIn;

							// allocate data
							(*ppsData)->pbyData = (LPBYTE) calloc((*ppsData)->sInfo.dwSize,sizeof(*(*ppsData)->pbyData));
							ppsData = &(*ppsData)->pNext;

							// add the ROM part
							*ppsData = psRomData;

							// modify data top ROM type
							(*ppsData)->sInfo.nType = TYPE_ROM;

							(*ppsData)->dwNameSize = lstrlen(psCfg->szFileName);
							(*ppsData)->pszName = DuplicateString(psCfg->szFileName);
							LoadModuleFile((*ppsData)->pszName,*ppsData);
							break;
						default:
							_ASSERT(FALSE);
						}

						(*ppsData)->pNext = psDataNext;
						ppsData = &(*ppsData)->pNext;
						psCfg = psCfg->pNext;
					}
					else
					{
						// delete module in ppsData
						if (nIndex < psCfg->nIndex)
						{
							do
							{
								PPORTDATA psDataNext = (*ppsData)->pNext;

								// is it a HPIL module?
								bHpil = ((*ppsData)->sInfo.nType == TYPE_HPIL);

								// delete the data of my instance
								ResetPortModule(*ppsData);
								*ppsData = psDataNext;	// next module
							}
							while (bHpil);	// on HPIL delete also the corresponding ROM
							++nIndex;		// next logical no. in instrument port queue
						}
						else
						{
							_ASSERT(FALSE);	// existing module in ppsCfg but not in ppsData
						}
					}
				}
				else						// module index equal
				{
					psCfg = psCfg->pNext;

					do
					{
						// is it a HPIL module?
						bHpil = ((*ppsData)->sInfo.nType == TYPE_HPIL);
						ppsData = &(*ppsData)->pNext;
					}
					while (bHpil);			// on HPIL copy also the corresponding ROM
					++nIndex;				// next logical no. in instrument port queue
				}
			}
			ResetPortData(ppsData);			// cleanup the rest of the port line
			_ASSERT(*ppsData == NULL);
		}
	}
	return;
}

static VOID Cleanup(VOID)
{
	UINT i;

	// scan each port
	for (i = 0; i < ARRAYSIZEOF(psPortCfg); ++i)
	{
		if (psPortCfg[i] != NULL)
		{
			DelPort(i);
			_ASSERT(psPortCfg[i] == NULL);
		}
	}
	return;
}

static PPORTCFG SelectedPortModule(HWND hDlg)
{
	HWND list = GetDlgItem(hDlg,IDC_CFG_PORTDATA);
	LRESULT item = SendMessage(list,LB_GETCURSEL,0,0);
	return item == LB_ERR ? NULL : (PPORTCFG) SendMessage(list,LB_GETITEMDATA,item,0);
}

static VOID UpdatePortButtons(HWND page,UINT port)
{
	PPORTCFG cfg = SelectedPortModule(page);

	EnableWindow(GetDlgItem(page,IDC_CFG_DEL),psPortCfg[port] != NULL);
	EnableWindow(GetDlgItem(page,IDC_CFG_TCPIP),cfg != NULL && cfg->nType == TYPE_HPIL);
}

static VOID ShowPortConfig(HWND hDlg,UINT nPort)
{
	PPORTCFG psCfg;
	UINT nIndex;
	INT nItem;
	HWND hWnd = GetDlgItem(hDlg,IDC_CFG_PORTDATA);

	// fill the list box with the current data
	SendMessage(hWnd,LB_RESETCONTENT,0,0);
	for (psCfg = psPortCfg[nPort]; psCfg != NULL; psCfg = psCfg->pNext)
	{
		TCHAR szBuffer[384];

		// module type
		UINT nPos = GetModuleID(psCfg->nType);
		nPos = wsprintf(szBuffer,(nPos != (UINT) -1) ? sModType[nPos].lpszData : _T("UNKNOWN"));

		szBuffer[nPos++] = _T(',');
		szBuffer[nPos++] = _T(' ');

		// hard wired address
		if (psCfg->nType == TYPE_HRD)
		{
			nPos += wsprintf(&szBuffer[nPos],_T("%05X, "),psCfg->dwBase);
		}

		// size + no. of chips
		nIndex = psCfg->dwSize / 2048;

		if (nIndex == 0)
			nPos += wsprintf(&szBuffer[nPos],_T("512B (%u)"),psCfg->dwChips);
		else
			nPos += wsprintf(&szBuffer[nPos],_T("%uK (%u)"),nIndex,psCfg->dwChips);

		// filename
		if (*psCfg->szFileName != 0)		// given filename
		{
			szBuffer[nPos++] = _T(',');
			szBuffer[nPos++] = _T(' ');
			szBuffer[nPos++] = _T('\"');
			nPos += GetCutPathName(psCfg->szFileName,&szBuffer[nPos],ARRAYSIZEOF(szBuffer)-nPos,36);
			szBuffer[nPos++] = _T('\"');
			szBuffer[nPos]   = 0;
		}

		// tcp/ip configuration
		if (psCfg->nType == TYPE_HPIL)
		{
			_sntprintf(&szBuffer[nPos],ARRAYSIZEOF(szBuffer) - nPos - 1,_T(", \"%hs\", %u, %u"),
					 psCfg->lpszAddrOut,psCfg->wPortOut,psCfg->wPortIn);
			szBuffer[ARRAYSIZEOF(szBuffer) - 1] = 0;
		}

		nItem = (INT) SendMessage(hWnd,LB_ADDSTRING,0,(LPARAM) szBuffer);
		SendMessage(hWnd,LB_SETITEMDATA,nItem,(LPARAM) psCfg);
	}

	UpdatePortButtons(hDlg,nPort);
}

static VOID ShowModuleFields(HWND hDlg,PPORTCFG psCfg)
{
	HWND hWnd;
	INT i;
	UINT nIndex;
	BOOL bFilename;

	// module type combobox
	hWnd = GetDlgItem(hDlg,IDC_CFG_TYPE);
	SendMessage(hWnd,CB_RESETCONTENT,0,0);
	for (i = 0; i < ARRAYSIZEOF(sModType); ++i)
	{
		SendMessage(hWnd,CB_ADDSTRING,0,(LPARAM) sModType[i].lpszData);
	}
	SendMessage(hWnd,CB_SETCURSEL,GetModuleID(psCfg->nType),0);
	EnableWindow(hWnd,TRUE);

	// size combobox
	hWnd = GetDlgItem(hDlg,IDC_CFG_SIZE);
	SendMessage(hWnd,CB_RESETCONTENT,0,0);
	if (psCfg->nType == TYPE_RAM)
	{
		nIndex = 0;							// default cursor on first element
		for (i = 0; i < ARRAYSIZEOF(sMod); ++i)
		{
			SendMessage(hWnd,CB_ADDSTRING,0,(LPARAM) sMod[i].lpszData);
			if (sMod[i].dwData == psCfg->dwSize)
				nIndex = i;
		}
		_ASSERT(nIndex < ARRAYSIZEOF(sMod));
		SendMessage(hWnd,CB_SETCURSEL,nIndex,0);
		EnableWindow(hWnd,TRUE);
	}
	else
	{
		EnableWindow(hWnd,FALSE);
	}

	// no. of chips combobox
	hWnd = GetDlgItem(hDlg,IDC_CFG_CHIPS);
	SendMessage(hWnd,CB_RESETCONTENT,0,0);
	for (i = 0; i < ARRAYSIZEOF(lpszChips); ++i)
	{
		SendMessage(hWnd,CB_ADDSTRING,0,(LPARAM) lpszChips[i]);
	}
	SendMessage(hWnd,CB_SETCURSEL,0,0);		// select "Auto"
	EnableWindow(hWnd,TRUE);

	// enable filename when not RAM or RAM size = 0 selected
	bFilename =  psCfg->nType != TYPE_RAM
			  || SendDlgItemMessage(hDlg,IDC_CFG_SIZE,CB_GETCURSEL,0,0) == 0;

	if (!bFilename)							// RAM with given size
	{
		_ASSERT(psCfg->szFileName != NULL);
		*psCfg->szFileName = 0;				// no filename
	}
	SetDlgItemText(hDlg,IDC_CFG_FILE,psCfg->szFileName);
	EnableWindow(GetDlgItem(hDlg,IDC_CFG_FILE),  bFilename);
	EnableWindow(GetDlgItem(hDlg,IDC_CFG_BROWSE),bFilename);

	// hpil interface or hard wired address
	hWnd = GetDlgItem(hDlg,IDC_CFG_HARDADDR);
	SendMessage(hWnd,CB_RESETCONTENT,0,0);
	if (psCfg->nType == TYPE_HPIL)			// HPIL interface
	{
		SetDlgItemText(hDlg,IDC_CFG_STATIC_HARDADDR,_T("TCP/IP Configuration:"));
		EnableWindow(hWnd,FALSE);
		ShowWindow(hWnd,SW_HIDE);

		if (psCfg->lpszAddrOut == NULL)		// first call
		{
			// initialize TCP/IP settings with default values
			LPCSTR lpszServer = HPIL_TCP_DEFAULT_HOST;
			psCfg->lpszAddrOut = (LPSTR) malloc(strlen(lpszServer)+1);
			if (psCfg->lpszAddrOut != NULL)
				CopyMemory(psCfg->lpszAddrOut,lpszServer,strlen(lpszServer)+1);
			psCfg->wPortOut = HPIL_TCP_DEFAULT_OUT;
			psCfg->wPortIn  = HPIL_TCP_DEFAULT_IN;
		}

		// activate configuration button
		EnableWindow(GetDlgItem(hDlg,IDC_CFG_TCPIP),psCfg->lpszAddrOut != NULL);
		ShowWindow(GetDlgItem(hDlg,IDC_CFG_TCPIP),SW_SHOW);
	}
	else									// default
	{
		// hard wired address
		SetDlgItemText(hDlg,IDC_CFG_STATIC_HARDADDR,_T("Hard Wired Address:"));
		ShowWindow(hWnd,SW_SHOW);

		// deactivate configuration button
		ShowWindow(GetDlgItem(hDlg,IDC_CFG_TCPIP),SW_HIDE);

		if (psCfg->nType == TYPE_HRD)		// hard wired chip
		{
			nIndex = 0;						// default cursor on first element
			for (i = 0; i < ARRAYSIZEOF(sHrdAddr); ++i)
			{
				SendMessage(hWnd,CB_ADDSTRING,0,(LPARAM) sHrdAddr[i].lpszData);
				if (sHrdAddr[i].dwData == psCfg->dwBase)
					nIndex = i;
			}
			_ASSERT(nIndex < ARRAYSIZEOF(sHrdAddr));
			SendMessage(hWnd,CB_SETCURSEL,nIndex,0);
			EnableWindow(hWnd,TRUE);
		}
		else
		{
			SendMessage(hWnd,CB_RESETCONTENT,0,0);
			EnableWindow(hWnd,FALSE);
		}
	}
}

static VOID DelPort(UINT nPort)
{
	PPORTCFG psCfg,psNext;

	// free allocated module memory queue
	for (psCfg = psPortCfg[nPort]; psCfg != NULL; psCfg = psNext)
	{
		if (psCfg->lpszAddrOut != NULL)
		{
			free(psCfg->lpszAddrOut);
		}
		psNext = psCfg->pNext;				// next module
		free(psCfg);
	}
	psPortCfg[nPort] = NULL;
	return;
}

static BOOL ApplyPort(HWND hDlg,PPORTCFG psCfg)
{
	DWORD dwChipSize;
	BOOL bSucc;
	INT i;

	// module type combobox
	VERIFY((i = (INT) SendDlgItemMessage(hDlg,IDC_CFG_TYPE,CB_GETCURSEL,0,0)) != CB_ERR);
	psCfg->nType = (UINT) sModType[i].dwData;

	// hard wired address
	psCfg->dwBase = 0x00000;

	// filename
	GetDlgItemText(hDlg,IDC_CFG_FILE,psCfg->szFileName,ARRAYSIZEOF(psPortCfg[0]->szFileName));

	switch (psCfg->nType)
	{
	case TYPE_RAM:
		if (*psCfg->szFileName == 0)		// empty filename field
		{
			// size combobox
			VERIFY((i = (INT) SendDlgItemMessage(hDlg,IDC_CFG_SIZE,CB_GETCURSEL,0,0)) != CB_ERR);
			dwChipSize = sMod[i].dwData;
			bSucc = (dwChipSize != 0);
		}
		else								// given filename
		{
			LPBYTE pbyData;

			// get RAM size from filename content
			if ((bSucc = MapFile(psCfg->szFileName,&pbyData,&dwChipSize)))
			{
				// independent RAM signature in file header?
				bSucc = dwChipSize >= 8 && (Npack(pbyData,8) == IRAMSIG);
				free(pbyData);
			}
		}
		break;
	case TYPE_HRD:
		// hard wired address
		VERIFY((i = (INT) SendDlgItemMessage(hDlg,IDC_CFG_HARDADDR,CB_GETCURSEL,0,0)) != CB_ERR);
		psCfg->dwBase = sHrdAddr[i].dwData;
		// no break;
	case TYPE_ROM:
	case TYPE_HPIL:
		// filename
		bSucc = MapFile(psCfg->szFileName,NULL,&dwChipSize);
		if (bSucc && !ModuleNameFits(psCfg->szFileName))
		{
			InfoMessage(szModuleName);
			bSucc = FALSE;
		}
		if (psCfg->nType == TYPE_HPIL && psCfg->lpszAddrOut == NULL) bSucc = FALSE;
		break;
	default:
		_ASSERT(FALSE);
		dwChipSize = 0;
		bSucc = FALSE;
	}

	// no. of chips combobox
	if ((i = (INT) SendDlgItemMessage(hDlg,IDC_CFG_CHIPS,CB_GETCURSEL,0,0)) == CB_ERR)
		i = 0;								// no one selected, choose "Auto"

	if (bSucc && i == 0)					// "Auto"
	{
		DWORD dwSize;

		switch (psCfg->nType)
		{
		case TYPE_RAM:
			// can be build out of 32KB chips
			dwSize = ((dwChipSize % (32 * 2048)) == 0)
				   ? (32 * 2048)			// use 32KB chips
				   : ( 1 * 2048);			// use 1KB chips

			if (dwChipSize < dwSize)		// 512 Byte Memory
				dwSize = dwChipSize;
			break;
		case TYPE_HRD:
		case TYPE_ROM:
		case TYPE_HPIL:
			// can be build out of 16KB chips
			dwSize = ((dwChipSize % (16 * 2048)) == 0)
				   ? (16 * 2048)			// use 16KB chips
				   : dwChipSize;			// use a single chip
			break;
		default:
			_ASSERT(FALSE);
			dwSize = 1;
		}

		i = dwChipSize / dwSize;			// calculate no. of chips
	}

	psCfg->dwChips = i;						// set no. of chips

	if (bSucc)								// check size vs. no. of chips
	{
		DWORD dwSingleSize;

		// check if the overall size is a multiple of a chip size
		bSucc = (dwChipSize % psCfg->dwChips) == 0;

		// check if the single chip has a power of 2 size of at least one
		// page, the memory mapping works with whole pages
		VERIFY((dwSingleSize = dwChipSize / psCfg->dwChips));
		bSucc = bSucc && dwSingleSize >= ADDR_SIZE && (dwSingleSize & (dwSingleSize - 1)) == 0;

		if (!bSucc)
		{
			InfoMessage(_T("Number of chips don't fit to the overall size!"));
		}
	}

	if (bSucc)
		psCfg->dwSize = dwChipSize;
	else
		SetFocus(GetDlgItem(hDlg,IsWindowEnabled(GetDlgItem(hDlg,IDC_CFG_FILE)) ?
		                   IDC_CFG_FILE : IDC_CFG_SIZE));
	return bSucc;
}

BOOL GetOpenImageFile(HWND hWnd,LPTSTR szBuffer,DWORD dwBufferSize)
{
	TCHAR  szFilename[MAX_PATH];
	LPTSTR lpFilePart;

	OPENFILENAME ofn;

	ZeroMemory((LPVOID) &ofn, sizeof(OPENFILENAME));
	ofn.lStructSize = sizeof(OPENFILENAME);
	ofn.hwndOwner = hWnd;
	ofn.lpstrFilter =
		_T("HP-71B ROM/RAM Files (*.bin)\0*.bin\0")
		_T("All Files (*.*)\0*.*\0");
	ofn.lpstrDefExt = _T("bin");
	ofn.nFilterIndex = 1;
	ofn.lpstrFile = szBuffer;
	ofn.lpstrFile[0] = 0;
	ofn.nMaxFile = dwBufferSize;
	ofn.Flags = OFN_EXPLORER|OFN_HIDEREADONLY|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
	if (GetOpenFileName(&ofn) == FALSE) return FALSE;

	// check if file path and Emu71 directory path is identical
	if (GetFullPathName(szBuffer,ARRAYSIZEOF(szFilename),szFilename,&lpFilePart))
	{
		*(lpFilePart-1) = 0;				// devide path and name

		// name is in the Emu71 directory -> use only name
		if (lstrcmpi(szEmuDirectory,szFilename) == 0)
			lstrcpy(szBuffer,lpFilePart);
	}
	return TRUE;
}

static BOOL GetSaveImageFile(HWND hWnd,LPTSTR szBuffer,DWORD dwBufferSize)
{
	TCHAR  szFilename[MAX_PATH];
	LPTSTR lpFilePart;

	OPENFILENAME ofn;

	ZeroMemory((LPVOID) &ofn, sizeof(OPENFILENAME));
	ofn.lStructSize = sizeof(OPENFILENAME);
	ofn.hwndOwner = hWnd;
	ofn.lpstrFilter =
		_T("HP-71B ROM/RAM Files (*.bin)\0*.bin\0")
		_T("All Files (*.*)\0*.*\0");
	ofn.lpstrDefExt = _T("bin");
	ofn.nFilterIndex = 1;
	ofn.lpstrFile = szBuffer;
	ofn.lpstrFile[0] = 0;
	ofn.nMaxFile = dwBufferSize;
	ofn.Flags = OFN_EXPLORER|OFN_HIDEREADONLY|OFN_CREATEPROMPT|OFN_OVERWRITEPROMPT;
	if (GetSaveFileName(&ofn) == FALSE) return FALSE;

	// check if file path and Emu71 directory path is identical
	if (GetFullPathName(szBuffer,ARRAYSIZEOF(szFilename),szFilename,&lpFilePart))
	{
		*(lpFilePart-1) = 0;				// devide path and name

		// name is in the Emu71 directory -> use only name
		if (lstrcmpi(szEmuDirectory,szFilename) == 0)
			lstrcpy(szBuffer,lpFilePart);
	}
	return TRUE;
}

static LRESULT OnBrowse(HWND hDlg)
{
	TCHAR szBuffer[MAX_PATH];

	if (GetOpenImageFile(hDlg,szBuffer,ARRAYSIZEOF(szBuffer)) == TRUE)
	{
		SetDlgItemText(hDlg,IDC_CFG_FILE,szBuffer);
	}
	return 0;
}

static LRESULT OnPortCfgDataLoad(HWND hDlg)
{
	TCHAR szBuffer[MAX_PATH];

	if (GetOpenImageFile(hDlg,szBuffer,ARRAYSIZEOF(szBuffer)) == TRUE)
	{
		INT nItem;

		HWND hWnd = GetDlgItem(hDlg,IDC_CFG_PORTDATA);

		// something selected
		if ((nItem = (INT) SendMessage(hWnd,LB_GETCURSEL,0,0)) != LB_ERR)
		{
			LPBYTE pbyData;
			DWORD  dwSize;

			PPORTCFG psCfg = (PPORTCFG) SendMessage(hWnd,LB_GETITEMDATA,nItem,0);
			_ASSERT(psCfg != NULL);			// item has data

			// RAM with data
			_ASSERT(psCfg->nType == TYPE_RAM && psCfg->pbyData != NULL);

			if (MapFile(szBuffer,&pbyData,&dwSize) == TRUE)
			{
				// different size or not independent RAM signature
				if (psCfg->dwSize != dwSize || Npack(pbyData,8) != IRAMSIG)
				{
					free(pbyData);
					AbortMessage(_T("This file cannot be loaded."));
					return 0;
				}

				Chipset.HST |= MP;			// module pulled

				// overwrite the data in the port memory
				CopyMemory(psCfg->pbyData,pbyData,psCfg->dwSize);
				free(pbyData);
			}
		}
	}
	return 0;
}

#include "SAVEFILE.H"

static BOOL SaveRamImage(LPCTSTR szBuffer,PPORTCFG psCfg)
{
	OUTPUTFILE out;
	HANDLE hFile;
	DWORD  dwPos,dwWritten;
	BYTE   byData;
	BOOL   bOk = TRUE;

	SetCurrentDirectory(szEmuDirectory);
	hFile = BeginOutput(&out,szBuffer);
	SetCurrentDirectory(szCurrentDirectory);

	// error, couldn't create a new file
	if (hFile == INVALID_HANDLE_VALUE)
	{
		return FALSE;
	}

	for (dwPos = 0; bOk && dwPos < psCfg->dwSize; dwPos += 2)
	{
		byData = (psCfg->pbyData[dwPos+1] << 4) | psCfg->pbyData[dwPos];
		bOk = WriteFile(hFile,&byData,sizeof(byData),&dwWritten,NULL) && dwWritten == sizeof(byData);
	}
	return FinishOutput(&out,hFile,bOk);
}

static LRESULT OnPortCfgDataSave(HWND hDlg)
{
	TCHAR szBuffer[MAX_PATH];

	if (GetSaveImageFile(hDlg,szBuffer,ARRAYSIZEOF(szBuffer)) == TRUE)
	{
		INT nItem;

		HWND hWnd = GetDlgItem(hDlg,IDC_CFG_PORTDATA);

		// something selected
		if ((nItem = (INT) SendMessage(hWnd,LB_GETCURSEL,0,0)) != LB_ERR)
		{
			PPORTCFG psCfg = (PPORTCFG) SendMessage(hWnd,LB_GETITEMDATA,nItem,0);
			_ASSERT(psCfg != NULL);			// item has data

			// RAM with data
			_ASSERT(psCfg->nType == TYPE_RAM && psCfg->pbyData != NULL);

			if (!SaveRamImage(szBuffer,psCfg)) AbortMessage(_T("Could not save the RAM image."));
		}
	}
	return 0;
}

static VOID OnPortCfgTcpIpSettings(HWND hDlg,UINT port)
{
	PPORTCFG cfg = SelectedPortModule(hDlg);
	HWND list = GetDlgItem(hDlg,IDC_CFG_PORTDATA);
	LRESULT selected = SendMessage(list,LB_GETCURSEL,0,0);

	if (cfg != NULL && cfg->nType == TYPE_HPIL &&
	    OnEditTcpIpSettings(GetParent(hDlg),cfg) == IDOK)
	{
		ShowPortConfig(hDlg,port);
		SendMessage(list,LB_SETCURSEL,selected,0);
		UpdatePortButtons(hDlg,port);
		SetFocus(list);
	}
}

//
// request for context menu
//
static VOID OnContextMenu(HWND hDlg, LPARAM lParam, WPARAM wParam)
{
	POINT pt;
	INT   nId;

	POINTSTOPOINT(pt,MAKEPOINTS(lParam));	// mouse position
	nId = GetDlgCtrlID((HWND) wParam);		// control ID of window

	if (nId == IDC_CFG_PORTDATA)			// handle data window
	{
		INT nItem;

		HWND hWnd = GetDlgItem(hDlg,IDC_CFG_PORTDATA);

		// something selected
		if ((nItem = (INT) SendMessage(hWnd,LB_GETCURSEL,0,0)) != LB_ERR)
		{
			PPORTCFG psCfg = (PPORTCFG) SendMessage(hWnd,LB_GETITEMDATA,nItem,0);

			if (psCfg != NULL)				// item has data
			{
				HMENU hMenu;				// top-level menu
				HMENU hMenuTrackPopup;		// shortcut menu

				UINT uEnable = MF_GRAYED;

				if (psCfg->nType != TYPE_HPIL)
				{
					// RAM with data
					if (psCfg->nType == TYPE_RAM && psCfg->pbyData != NULL)
					{
						// independent RAM signature?
						if (psCfg->dwSize >= 8 && Npack(psCfg->pbyData,8) == IRAMSIG)
						{
							uEnable = MF_ENABLED;
						}
					}

					// load data context menu
					VERIFY(hMenu = LoadMenu(hApp,MAKEINTRESOURCE(IDR_PORTCFG_DATA)));
					VERIFY(hMenuTrackPopup = GetSubMenu(hMenu,0));

					EnableMenuItem(hMenuTrackPopup,ID_PORTCFG_DATA_LOAD,uEnable);
					EnableMenuItem(hMenuTrackPopup,ID_PORTCFG_DATA_SAVE,uEnable);
				}
				else
				{
					// load TCP/TP context menu
					VERIFY(hMenu = LoadMenu(hApp,MAKEINTRESOURCE(IDR_PORTCFG_TCPIP)));
					VERIFY(hMenuTrackPopup = GetSubMenu(hMenu,0));
				}

				TrackPopupMenu(hMenuTrackPopup,TPM_LEFTALIGN | TPM_LEFTBUTTON,
							   pt.x,pt.y,0,hDlg,NULL);

				DestroyMenu(hMenu);
			}
		}
	}
	return;
}


//################
//#
//#    Tcp/ip Settings
//#
//################

static INT_PTR CALLBACK TcpIpSettingsProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
	PPORTCFG psCfg;
	TCHAR szBuffer[2048];

	switch (message)
	{
	case WM_INITDIALOG:
		psCfg = (PPORTCFG) lParam;
		SetWindowLongPtr(hDlg,GWLP_USERDATA,(LONG_PTR) psCfg);
		_ASSERT(psCfg->nType == TYPE_HPIL);	// must be HPIL module
		SendDlgItemMessage(hDlg,IDC_CFG_ADDR_OUT,EM_SETLIMITTEXT,255,0);
		#if defined _UNICODE
		if (MultiByteToWideChar(CP_ACP,0,psCfg->lpszAddrOut,-1,szBuffer,ARRAYSIZEOF(szBuffer)))
			SetDlgItemText(hDlg,IDC_CFG_ADDR_OUT,szBuffer);
		#else
		SetDlgItemText(hDlg,IDC_CFG_ADDR_OUT,psCfg->lpszAddrOut);
		#endif
		wsprintf(szBuffer,_T("%u"),psCfg->wPortOut);
		SetDlgItemText(hDlg,IDC_CFG_PORT_OUT,szBuffer);
		wsprintf(szBuffer,_T("%u"),psCfg->wPortIn);
		SetDlgItemText(hDlg,IDC_CFG_PORT_IN,szBuffer);
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDOK:
		{
			BOOL outOk, inOk;
			UINT outPort = GetDlgItemInt(hDlg,IDC_CFG_PORT_OUT,&outOk,FALSE);
			UINT inPort = GetDlgItemInt(hDlg,IDC_CFG_PORT_IN,&inOk,FALSE);
			LPSTR address;
			int length;

			if (!outOk || !inOk || outPort > 65535 || inPort > 65535)
			{
				MessageBox(hDlg,_T("Enter TCP ports from 0 through 65535."),
				           _T("HP-IL Interface Setup"),MB_OK | MB_ICONEXCLAMATION);
				return TRUE;
			}
			GetDlgItemText(hDlg,IDC_CFG_ADDR_OUT,szBuffer,ARRAYSIZEOF(szBuffer));
			#if defined _UNICODE
			length = WideCharToMultiByte(CP_ACP,0,szBuffer,-1,NULL,0,NULL,NULL);
			address = length ? (LPSTR) malloc(length) : NULL;
			if (address) WideCharToMultiByte(CP_ACP,0,szBuffer,-1,address,length,NULL,NULL);
			#else
			length = lstrlen(szBuffer) + 1;
			address = (LPSTR) malloc(length);
			if (address) CopyMemory(address,szBuffer,length);
			#endif
			if (address == NULL) return TRUE;

			psCfg = (PPORTCFG) GetWindowLongPtr(hDlg,GWLP_USERDATA);
			free(psCfg->lpszAddrOut);
			psCfg->lpszAddrOut = address;
			psCfg->wPortOut = (WORD) outPort;
			psCfg->wPortIn = (WORD) inPort;
			EndDialog(hDlg,IDOK);
			return TRUE;
		}
		case IDCANCEL:
			EndDialog(hDlg, LOWORD(wParam));
		}
		break;
	}
	return FALSE;
	UNREFERENCED_PARAMETER(lParam);
}

//
// IDC_CFG_TCPIP
//
static INT_PTR OnEditTcpIpSettings(HWND hDlg,PPORTCFG psCfg)
{
	INT_PTR nResult;

	_ASSERT(psCfg->nType == TYPE_HPIL);		// must be a HPIL module

	if ((nResult = DialogBoxParam(hApp,
								  MAKEINTRESOURCE(IDD_TCPIP_SETTINGS),
								  hDlg,
								  (DLGPROC)TcpIpSettingsProc,
								  (LPARAM)psCfg)) == -1)
		AbortMessage(_T("TCP/IP Settings Dialog Creation Error !"));
	return nResult;
}


//################
//#
//#    Port Settings
//#
//################

static INT_PTR CALLBACK AddModuleProc(HWND hDlg,UINT message,WPARAM wParam,LPARAM lParam)
{
	PPORTCFG cfg = (PPORTCFG) GetWindowLongPtr(hDlg,GWLP_USERDATA);
	LRESULT item;

	switch (message)
	{
	case WM_INITDIALOG:
		SetWindowLongPtr(hDlg,GWLP_USERDATA,(LONG_PTR) lParam);
		SendDlgItemMessage(hDlg,IDC_CFG_FILE,EM_SETLIMITTEXT,MAX_PATH - 1,0);
		ShowModuleFields(hDlg,(PPORTCFG) lParam);
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_CFG_TYPE:
			if (HIWORD(wParam) == CBN_SELENDOK)
			{
				item = SendDlgItemMessage(hDlg,IDC_CFG_TYPE,CB_GETCURSEL,0,0);
				if (item == CB_ERR) break;
				cfg->nType = (UINT) sModType[item].dwData;
				cfg->dwBase = cfg->nType == TYPE_HRD ? 0xE0000 : 0;
				ShowModuleFields(hDlg,cfg);
			}
			return TRUE;
		case IDC_CFG_SIZE:
			if (HIWORD(wParam) == CBN_SELENDOK)
			{
				item = SendDlgItemMessage(hDlg,IDC_CFG_SIZE,CB_GETCURSEL,0,0);
				if (item == CB_ERR) break;
				cfg->dwSize = sMod[item].dwData;
				ShowModuleFields(hDlg,cfg);
			}
			return TRUE;
		case IDC_CFG_BROWSE:
			OnBrowse(hDlg);
			return TRUE;
		case IDC_CFG_TCPIP:
			if (cfg->nType == TYPE_HPIL && cfg->lpszAddrOut != NULL)
				OnEditTcpIpSettings(hDlg,cfg);
			return TRUE;
		case IDOK:
			if (ApplyPort(hDlg,cfg)) EndDialog(hDlg,IDOK);
			return TRUE;
		case IDCANCEL:
			EndDialog(hDlg,IDCANCEL);
			return TRUE;
		}
		break;
	}
	return FALSE;
}

static VOID AddPortModule(HWND page,UINT port)
{
	PPORTCFG *link = &psPortCfg[port];
	PPORTCFG selected = SelectedPortModule(page);
	PPORTCFG cfg = (PPORTCFG) calloc(1,sizeof(*cfg));
	INT_PTR result;

	if (cfg == NULL) return;
	cfg->nIndex = (UINT) -1;
	cfg->nType = TYPE_RAM;
	cfg->dwSize = 32 * 2048;
	cfg->dwChips = 1;
	result = DialogBoxParam(hApp,MAKEINTRESOURCE(IDD_ADDMODULE),GetParent(page),
	                        AddModuleProc,(LPARAM) cfg);
	if (result == IDOK)
	{
		while (*link != selected) link = &(*link)->pNext;
		cfg->pNext = *link;
		*link = cfg;
		bChanged[port] = TRUE;
		ShowPortConfig(page,port);
	}
	else
	{
		free(cfg->lpszAddrOut);
		free(cfg);
		if (result == -1) AbortMessage(_T("Could not open the Add Module dialog."));
	}
}

static VOID DeletePortModule(HWND page,UINT port)
{
	PPORTCFG cfg = SelectedPortModule(page);

	if (cfg != NULL)
	{
		PPORTCFG *link = &psPortCfg[port];

		while (*link != cfg) link = &(*link)->pNext;
		*link = cfg->pNext;
		free(cfg->lpszAddrOut);
		free(cfg);
	}
	else
		DelPort(port);						// no selection: clear the port

	bChanged[port] = TRUE;
	ShowPortConfig(page,port);
	if (!IsWindowEnabled(GetDlgItem(page,IDC_CFG_DEL))) SetFocus(GetDlgItem(page,IDC_CFG_ADD));
}

static INT_PTR CALLBACK PortPageProc(HWND page,UINT message,WPARAM wParam,LPARAM lParam)
{
	UINT port = (UINT) GetWindowLongPtr(page,GWLP_USERDATA);

	switch (message)
	{
	case WM_INITDIALOG:
		SetWindowLongPtr(page,GWLP_USERDATA,(LONG_PTR) lParam);
		ShowPortConfig(page,(UINT) lParam);
		return TRUE;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_CFG_ADD: AddPortModule(page,port); return TRUE;
		case IDC_CFG_DEL: DeletePortModule(page,port); return TRUE;
		case IDC_CFG_PORTDATA:
			if (HIWORD(wParam) == LBN_SELCHANGE) UpdatePortButtons(page,port);
			if (HIWORD(wParam) == LBN_DBLCLK) OnPortCfgTcpIpSettings(page,port);
			return TRUE;
		case IDC_CFG_TCPIP:
		case ID_PORTCFG_TCPIP_SETTINGS:
			OnPortCfgTcpIpSettings(page,port);
			return TRUE;
		case ID_PORTCFG_DATA_LOAD: OnPortCfgDataLoad(page); return TRUE;
		case ID_PORTCFG_DATA_SAVE: OnPortCfgDataSave(page); return TRUE;
		case IDOK:
		case IDCANCEL:
			return SendMessage(GetParent(page),message,wParam,lParam);
		}
		break;
	case WM_CONTEXTMENU:
		if (GetDlgCtrlID((HWND) wParam) == IDC_CFG_PORTDATA)
		{
			OnContextMenu(page,lParam,wParam);
			return TRUE;
		}
		break;
	}
	return FALSE;
}

static INT_PTR CALLBACK PortSettingsProc(HWND hDlg,UINT message,WPARAM wParam,LPARAM lParam)
{
	HWND tab = GetDlgItem(hDlg,IDC_CFG_TABS);
	HWND active = (HWND) GetWindowLongPtr(hDlg,GWLP_USERDATA);

	switch (message)
	{
	case WM_INITDIALOG:
	{
		RECT bounds;
		HWND pages[ARRAYSIZEOF(lpszPorts)];
		UINT port;

		LoadCurrPortConfig();
		for (port = 0; port < ARRAYSIZEOF(lpszPorts); ++port)
		{
			TCITEM item = {0};
			pages[port] = CreateDialogParam(hApp,MAKEINTRESOURCE(IDD_PORTPAGE),hDlg,
			                               PortPageProc,(LPARAM) port);
			item.mask = TCIF_TEXT | TCIF_PARAM;
			item.pszText = (LPTSTR) lpszPorts[port];
			item.lParam = (LPARAM) pages[port];
			if (!pages[port] || TabCtrl_InsertItem(tab,port,&item) == -1)
			{
				Cleanup();
				EndDialog(hDlg,-1);
				return TRUE;
			}
		}

		GetClientRect(tab,&bounds);
		TabCtrl_AdjustRect(tab,FALSE,&bounds);
		MapWindowPoints(tab,hDlg,(LPPOINT) &bounds,2);
		for (port = 0; port < ARRAYSIZEOF(pages); ++port)
			SetWindowPos(pages[port],HWND_TOP,bounds.left,bounds.top,
			             bounds.right - bounds.left,bounds.bottom - bounds.top,SWP_NOACTIVATE);
		TabCtrl_SetCurSel(tab,1);
		SetWindowLongPtr(hDlg,GWLP_USERDATA,(LONG_PTR) pages[1]);
		ShowWindow(pages[1],SW_SHOW);
		SetFocus(tab);
		return FALSE;
	}
	case WM_NOTIFY:
		if (((LPNMHDR) lParam)->hwndFrom == tab && ((LPNMHDR) lParam)->code == TCN_SELCHANGE)
		{
			TCITEM item = {0};
			item.mask = TCIF_PARAM;
			if (TabCtrl_GetItem(tab,TabCtrl_GetCurSel(tab),&item))
			{
				BOOL pageFocus = IsChild(active,GetFocus());
				ShowWindow(active,SW_HIDE);
				active = (HWND) item.lParam;
				SetWindowLongPtr(hDlg,GWLP_USERDATA,(LONG_PTR) active);
				ShowWindow(active,SW_SHOW);
				if (pageFocus) SetFocus(GetDlgItem(active,IDC_CFG_PORTDATA));
			}
			return TRUE;
		}
		break;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDOK:
			SaveCurrPortConfig();
			// fall through
		case IDCANCEL:
			Cleanup();
			EndDialog(hDlg,LOWORD(wParam));
			return TRUE;
		}
		break;
	}
	return FALSE;
}

//
// ID_EDIT_PORTCONFIG
//
LRESULT OnEditPortConfig(VOID)
{
	UINT nOldState = SwitchToState(SM_INVALID);

	InitCommonControls();					// register the tab control
	DismountPorts();						// dismount the ports

	if (DialogBox(hApp, MAKEINTRESOURCE(IDD_PORTCFG), hWnd, (DLGPROC)PortSettingsProc) == -1)
		AbortMessage(_T("Port Settings Dialog Creation Error !"));

	MountPorts();							// remount the ports

	SwitchToState(nOldState);
	return 0;
}
