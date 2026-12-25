/*
 *   SharedRam.h
 *
 *   This file is part of Emu28+
 *
 */

// Up to 1.40.0.0 a new or reset HP-28C had both its modules on the second
// half's place until it was first paused, and a file saved in that pause holds
// the data of both in the first half of pbyRamExt. Opened, module 1 lies in the
// empty second half.

// TRUE for such a file: the ROM's end of low memory points into module 1,
// module 1 is empty, and the first half is in use directly below that end.
// Nothing is changed.
BOOL SharedExtRamLost(VOID)
{
	DWORD i, p, end;

	// an HP-28C with its own RAM and both modules where its ROM puts them
	if (Chipset.type != 'P' || !Chipset.RamCfigS || Chipset.RamBaseS != 0x13C
		|| !Chipset.Ext1Cfig || Chipset.Ext1Base != 0x140 || Chipset.Ext1Size != _KB(32)
		|| !Chipset.Ext2Cfig || Chipset.Ext2Base != 0x180 || Chipset.Ext2Size != _KB(32))
		return FALSE;
	for (p = 0, i = 5; i-- > 0;)			// the pointer at #4F05F
		p = (p << 4) | (Chipset.RamS[0x5F + i] & 0xF);
	if (p <= 0x50000 || p > 0x60000)		// nothing of module 1 in use
		return FALSE;
	for (i = Chipset.Ext2Size; i < Chipset.Ext1Size + Chipset.Ext2Size; ++i)
		if (pbyRamExt[i]) return FALSE;		// module 1 has its own data
	end = p - 0x50000;
	for (i = end < 4 ? 0 : end - 4; i < end; ++i)
		if (pbyRamExt[i]) return TRUE;		// there is what module 1 read
	return FALSE;
}

// give module 1 of such a file what it read when the file was saved
VOID RestoreSharedExtRam(VOID)
{
	CopyMemory(pbyRamExt + Chipset.Ext2Size,pbyRamExt,Chipset.Ext1Size);
}
