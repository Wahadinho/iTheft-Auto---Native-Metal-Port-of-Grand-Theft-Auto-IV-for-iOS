# gamefiles/

Put your own copy of **Grand Theft Auto IV for Xbox 360** here: the contents of the game disc,
unmodified. reliberty contains no game code or data; the build recompiles the game from these files
and the game reads its data from them at run time.

```
gamefiles/
  default.xex
  audio.rpf
  common.rpf
  xbox360.rpf
  common/
  xbox360/
```

Get them by extracting the disc image (ISO) of a copy you own, e.g. with `extract-xiso`.
`$SystemUpdate/` from the disc is not needed.

Instead of this folder you can use any of these (the first one containing `default.xex` wins):

1. the folder in `$RELIBERTY_GAMEFILES` (or `--gamefiles <folder>` when starting the game)
2. `gamefiles/` next to the `reliberty` binary
3. `~/.local/share/reliberty/gamefiles` (`$XDG_DATA_HOME/reliberty/gamefiles`)

Everything in this folder except this README is ignored by git. Never commit or share game files,
or anything built from them: the `build/` folder and the `reliberty` binary contain code
recompiled from your `default.xex`.
