# Changed for Dead to Rights: Retribution Recompiled

This folder is [Xbox 360 XEX Recomp](https://github.com/TGP482/Xbox360XEXRecomp) by TGP482 (MIT licence, see `LICENSE`)
at commit cdb3b72f367f03af5523e811ead017082cdb40fd, with changes for this game. Problems with this port belong in
this repository's issues, not in that project's.

To see every change, compare this folder with that commit. The larger ones:

- `runtime/gpu/between.h` and `threaded.cpp`: pictures in between the game's 30 steps a second
- `runtime/app/game_code.cpp`: preparing the game at the first start, with a retry
- `cmake/XexRecomp.cmake`: `XEX_TABLES`, to build the programs without the game's files
