# The Windows cores

The four calculators run the cores of the Windows programs Emu28+, Emu42+, Emu48+ and Emu71+. This folder says which commit of each repository is vendored and what we changed on top.

- `cores.ini`: the repository base, and per core the pinned `commit`, the vendored folder (`dir`), files in that folder that are not the core's (`ignore`), and files taken from upstream as they are (`take_upstream`).
- `<core>/files.txt`: vendored path, a tab, path in the upstream repository.
- `<core>/patches/*.patch`: our changes, one `git diff` per file against the pinned commit.
- `VENDOR-MANIFEST.txt`: the checksum of each vendored folder.

```sh
python3 tools/cores.py verify --upstream   # every vendored tree is the pinned commit plus the patches
python3 tools/cores.py status [--to main]  # what is new upstream, and how our patches would merge
python3 tools/cores.py update --to main --write
```

A local clone can be used instead of fetching: `EMU48PLUS_REPO=/path/to/emu48plus`. Changes that only Android needs go into the emu*plus repositories behind `#ifdef __ANDROID__` (the Windows programs stay the same), and the patches here shrink as those are merged.
