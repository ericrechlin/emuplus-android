# Taking in changes from the original Android apps

This repository contains the full history of Régis Cosnier's four apps (dgis/emu28android, emu42android, emu48android, emu71android), each under its folder. To bring in his later commits:

```sh
git fetch <url-of-his-repository> master
git merge -X subtree=f48/ FETCH_HEAD     # f28/, f42/ or f71/ for the others
```

Git finds the folder by itself and keeps his authors. Conflicts are the files both sides changed (about twenty for Emu48 version 3.2 against our tree); resolve them as usual.
