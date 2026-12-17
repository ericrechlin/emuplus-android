# ILVideo80 1.31

These files come from the [ILVideo80 1.31 source and binary archive].
Its SHA-256 is
`fce0e1e91c92409d149364deef928e3f23b1e5d92f906c8286904c7b14c1137f`.

Copyright © Christoph Giesselink and J-F Garnier. The license grant in
`ILVideo80Dlg.cpp` permits redistribution and modification under the GNU
General Public License, version 2 or later. See [COPYING.txt](COPYING.txt).
The filenames are unchanged from the archive.

The adapted HP-92198 device and display code is in [ilvideo](../../ilvideo/).
The device uses the portable [HP-IL base](../../ilper/IldevBase.cpp) already
used by the drives. The upstream base files differ only in copyright-line whitespace. The emulator passes raw cells and cursor
state to its existing renderer. The renderer uses ILVideo80's character
mapping and monitor bitmaps alongside the Large Screen font and colors.

[ILVideo80 1.31 source and binary archive]: https://hp.giesselink.com/HPIL/Ilvideo80_1.31.zip
