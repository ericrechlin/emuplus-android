# Bundled HP-71B ROMs

The main APK contains the 22 files below. Each Adaptive and Photo KML uses HP71B.ROM. The other files are the 19 plug-in modules of Port Configuration: **Modules** lists them by name, and a choice adds every part of the module to the port, set up as the Emu71 manual (9.1.2.7-9.1.2.11) says (the FORTH/Assembler ROM and the HP-41 Translator Pac each have a hard-wired part at E0000; the HP-IL Interface is an HPIL module). The ROM file list of Browse names them too. These HP-71B packages contain no ROM patch directives or external ROM patch files.

Sources:

- https://www.hpcalc.org/other/pc/rom71.zip: the system ROM, the HP-IL Interface, the FORTH/Assembler ROM and the Math Pac. These five files are committed.
- `71B.ROMs.with.LIFs.zip`, from Sylvain Côté's HP-71 Compendium, (a download that needs a sign-in, so it is not fetched; pass it with `--archive-dir`): the other HP modules, CMT Tools and Zengrange Zenwand.
- J-F Garnier's site, https://www.jeffcalc.hp41.eu/emu71/index.html: `jpcromf.zip` (JPC ROM Version F, revision F05), `symbolix.zip` (Joe Horn's Symbolix ROM) and `pirate71.zip` (Scott Adams's Pirate Adventure ROM).

The module images of the last two sources are not committed. Before a build, install them (the check that runs before every asset merge fails without them):

```sh
python3 -I tools/fetch-bundled-assets.py --archive-dir DIR   # DIR holds 71B.ROMs.with.LIFs.zip; the rest downloads
python3 -I tools/fetch-bundled-assets.py --members-dir DIR   # or: DIR holds the 14 module files under their installed names; each is checked against its SHA-256
python3 -I tools/fetch-bundled-assets.py --check
```

The HP 5061-7246 Diagnostic ROM is a hard-wired replacement of the system ROM: Modules adds it to Port 1 only (HRD at 00000, 4 chips), where it shows HP's SELECT TEST menu. With Port 1 emptied again, ON brings the HP-71B back.

| Installed file | Module | Archive (source) | SHA-256 |
| --- | --- | --- | --- |
| HP71B.ROM | HP-71B system ROM | rom71.zip (hpcalc.org (rom71.zip)) | `0863507b7cd8a326515ede1ce29bcd66b46857b261ec852d94559ed5ccb2576f` |
| FORTHROM.BIN | HP 82441A FORTH/Assembler ROM | rom71.zip (hpcalc.org (rom71.zip)) | `e3aa514c33dceccb8d0808cf3098f98b5ae22be3305775a37813fad6ff18d64b` |
| HRDFORTH.BIN | HP 82441A FORTH/Assembler ROM | rom71.zip (hpcalc.org (rom71.zip)) | `54dc30db630cd91fbc7d4367847d146119ae8ad940829708472b3663457d43cb` |
| Hpilrom.bin | HP 82401A HP-IL Interface | rom71.zip (hpcalc.org (rom71.zip)) | `2b7f7c32e2a5a0740af49665d3b5fa004450f62a5ed14f787b813a4575090d36` |
| MATHROM.BIN | HP 82480A Math Pac | rom71.zip (hpcalc.org (rom71.zip)) | `bf3138e832f110b73241b297cf61fbf177a8ba39220ce995d5857c81b70bf78e` |
| HP-5061-7246_DIAGNOSTIC_ROM.BIN | HP 5061-7246 Diagnostic ROM | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `06a55989d548b5a62bcda337550953aa2739762611ba8f1bc91e278e328a980f` |
| CMT_CMTTOOLS_ROM.BIN | CMT Tools | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `7d188bd3ff5d3732ef472d55937220801b4ad423f0893d7c314446d2876b75bc` |
| HP-5953-5622_DEMONSTRATION_ROM.BIN | HP 5953-5622 Demonstration ROM | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `47784496dacdaddca4b97fba44c30f92d1ea9e1b85bfb82a5c9c5955694a7d00` |
| HP-82479A_DATA-ACQUISITION_ROM.BIN | HP 82479A Data Acquisition Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `85edf621aee17fe30d9a224454e56f479cd90393b434e2051b15ac503fe0a14e` |
| HP-82481A_AC-CIRCUIT_ROM.BIN | HP 82481A Circuit Analysis Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `8aec509798b3be353192e059bc328507602c3b65ddb1546a7fe1a23d92b968f2` |
| HP-82482A_FINANCE_ROM.BIN | HP 82482A Finance Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `de1a136619835865f65b480edb3600cb68cb8c75fa74067407c9dfc57eed33ce` |
| HP-82483A_SURVEYING_ROM.BIN | HP 82483A Surveying Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `a08dc35f818350e4d7247352b26c9ec2f10eb70476c8db18a037f323b25a435e` |
| HP-82484A_CURVE-FITTING_ROM.BIN | HP 82484A Curve Fitting Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `a63fca33cd832e5157778e59f1a78a396fb57b137dab742efb37d4ee29edfef6` |
| HP-82485A_TEXT-EDITOR_ROM.BIN | HP 82485A Text Editor | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `954edb8cbe257820062d49b86cab2dca900c4c4d7a272871975f8ba6716bd1dd` |
| HP-82488A_DATA-COMMUNICATIONS_ROM.BIN | HP 82488A Data Communications Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `c121374e853ba0397071cc0d2c80f394678d8acf60d2d4bfe7d41e0437e87723` |
| HP-82489A_AMPI-STATISTICS_ROM.BIN | HP 82489A AMPI Statistics Library | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `a5b1c2738b33791527442a9a6b1a3293fc3f589a086eeb41f453268ef9537562` |
| HP-82490A_HP-41-TRANSLATOR_ROM.BIN | HP 82490A HP-41 Translator Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `f54af5e678a5542dc81e6f6b9b61d2394c61d7218b9894e8460d5bd9ff90fa59` |
| HP-82490A_HP-41-TRANSLATOR_HRD.BIN | HP 82490A HP-41 Translator Pac | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `f36fa8fbbdfbd0a1c99dab9d1b23451e6abd6abfd1028e157d10dc6a0457989e` |
| ZENGRANGE_ZENWAND-71_ROM.BIN | Zengrange Zenwand | 71B.ROMs.with.LIFs.zip (Sylvain Côté's HP-71 Compendium) | `f99d231d25b5d06b7aeae3b9376132e36c803d983db3c9912687e33457d34324` |
| JPCF05.BIN | JPC ROM Version F | jpcromf.zip (J-F Garnier's site (jeffcalc.hp41.eu)) | `5f71aaac3d07104bbf0c61f7da272d6c1094669d89b42c2c62d2783cca8eb210` |
| SYMBOLIX.BIN | Joe Horn's Symbolix ROM | symbolix.zip (J-F Garnier's site (jeffcalc.hp41.eu)) | `d501a2e566ad359d2a813cab03117227f92b1a77b0879a245c711fa53a0b89a7` |
| PIRATE.BIN | Scott Adams's Pirate Adventure ROM | pirate71.zip (J-F Garnier's site (jeffcalc.hp41.eu)) | `1c4fb8598ef702e9e0b5122d88f0ce8f0ec1ba1dd9da3041b18d02c9cb857a21` |
