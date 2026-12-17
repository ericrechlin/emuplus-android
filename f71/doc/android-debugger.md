# Android Saturn debugger

Open **Debugger / Disassembler** in the navigation drawer (under **Tool**) with a
calculator loaded. Opening pauses the Saturn engine before its next instruction and
displays registers, disassembly, breakpoints, and memory in a layout adapted to the
screen width (tabbed view on portrait phones; side-by-side panes on tablets).

- **Execution controls:** Run / Stop (`F5`/`F11`), Step Into (`F7`), Step Over (`F8`),
  Step Out (`F9`), and long-press a disassembly line for Run To (`F6`), Set PC, or
  Show in Memory. All commands drive the core `engine.c` debugger state machine.
- **Disassembly:** Uses the core `DISASM.C` disassembler directly in both **HP** and
  **Class** mnemonic syntaxes, with Go to Address, At PC, Next page, and tap-to-toggle
  code breakpoints.
- **Registers:** Shows hardware Saturn registers (`A`–`D`, `R0`–`R4`, `D0`, `D1`, `P`,
  `PC`, `OUT`, `IN`, `ST`, `CY`, `Mode`, `HST` bits `MP/SR/SB/XM`, interrupt/shutdown
  flags, 8-entry return stack, and 64-bit cycle counter) with changed-field
  highlighting, copy to clipboard, and quick editing for `PC`, `D0`, `D1`, and `P`.
- **Breakpoints:** Up to 256 session and state-persisted breakpoints supporting Code
  (`BP_EXEC`) and memory Read/Write/Access (`BP_READ`/`BP_WRITE`/`BP_ACCESS`), plus
  enable/disable, remove, and clear all.
- **Memory:** Uses core `DISMEM.C` mappings (`MMU` and module views), address entry,
  quick jumps (`PC`, `D0`, `D1`, Prev/Next page), hex + Saturn ASCII dump, and nibble
  writes through the `MMU` view.

Closing the panel, rotating, or backgrounding the activity ends the debug session so
normal emulation resumes without breakpoint overhead.
