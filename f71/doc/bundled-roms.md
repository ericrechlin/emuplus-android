# Bundled HP-71B ROMs

The APK contains the five files below: the system ROM (HP71B.ROM, used by every Adaptive and Photo KML) and the four files of three plug-in modules. Port Configuration > **Modules** lists the modules by name, and a choice adds every part of the module to the port, set up as the Emu71 manual (9.1.2.7-9.1.2.11) says (the FORTH/Assembler ROM has a hard-wired part at E0000; the HP-IL Interface is an HPIL module). Other module images can be loaded from your own files. These HP-71B packages contain no ROM patch directives or external ROM patch files.

All five come from https://www.hpcalc.org/other/pc/rom71.zip and are committed. To install them again or check them:

```sh
python3 -I tools/fetch-bundled-assets.py
python3 -I tools/fetch-bundled-assets.py --check
```

| Installed file | Module | Archive (source) | SHA-256 |
| --- | --- | --- | --- |
| HP71B.ROM | HP-71B system ROM | rom71.zip (hpcalc.org (rom71.zip)) | `0863507b7cd8a326515ede1ce29bcd66b46857b261ec852d94559ed5ccb2576f` |
| FORTHROM.BIN | HP 82441A FORTH/Assembler ROM | rom71.zip (hpcalc.org (rom71.zip)) | `e3aa514c33dceccb8d0808cf3098f98b5ae22be3305775a37813fad6ff18d64b` |
| HRDFORTH.BIN | HP 82441A FORTH/Assembler ROM | rom71.zip (hpcalc.org (rom71.zip)) | `54dc30db630cd91fbc7d4367847d146119ae8ad940829708472b3663457d43cb` |
| Hpilrom.bin | HP 82401A HP-IL Interface | rom71.zip (hpcalc.org (rom71.zip)) | `2b7f7c32e2a5a0740af49665d3b5fa004450f62a5ed14f787b813a4575090d36` |
| MATHROM.BIN | HP 82480A Math Pac | rom71.zip (hpcalc.org (rom71.zip)) | `bf3138e832f110b73241b297cf61fbf177a8ba39220ce995d5857c81b70bf78e` |
