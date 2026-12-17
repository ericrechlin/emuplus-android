# ILPer 2.43

These are byte-for-byte copies of `src/IL.h`, `src/IldevBase.{cpp,h}`,
`src/Ildrive.{cpp,h}`, and `COPYING.txt` from the [ILPer 2.43 archive].
Its SHA-256 is
`91bfdc020f3c790812ee0802f894df10a0581502b45efb9ae6b6864c43a73b01`.

Copyright © J-F Garnier and Christoph Giesselink. ILPer is distributed
under the GNU General Public License, version 2 or later. The original
copyright notices are in the sources, and the license is in
[COPYING.txt](COPYING.txt).

Emu71+ compiles [adapted copies](../../ilper/) of the base and drive sources.
They keep ILPer's addressing, talker validation, and mass storage command
dispatch. The adaptations replace MFC strings and file access with standard
C++ and the Emu71+ media callbacks. Production includes the original
`IL.h` directly. See the [HP-IL device porting guide](../../docs/hp-il-devices.md)
for the media and loop contracts.

[ILPer 2.43 archive]: https://hp.giesselink.com/HPIL/ilper2.43.zip
