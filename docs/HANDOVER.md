# Hand-over notes

Dead to Rights: Retribution, disc for USA and Europe (En, Fr, Es, It), title ID 4E4D07F5, media ID 5ECF6978, entry
829495C8, image base 0x82000000, 692 files. Template: Afro Samurai 0.2.0.

| Functions hooked | File | Why |
|---|---|---|
| sub_828A4828 | dtr_fps.cpp | the game's step: even steps near the wanted rate |
| sub_8252E4C8 | dtr_movies.cpp | "are there startup logos?" (ffIsIntroSplashAvailable) |
| sub_82580AB8, sub_8289AF80 | dtr_camera.cpp | mouse 1:1; field of view, aiming view, ultrawide cameras |
| sub_825C9BA8, sub_825E0A28, sub_825E4A30 | dtr_cheats.cpp | cheats for the one the camera follows; hits; start any chapter (tests) |
| sub_822903D0 and the filters listed in the file | dtr_effects.cpp | strength of glow, blurs, colours, camera shake |
| sub_82779D08 | dtr_words.cpp | neutral wording, in memory only |

The head of each file says how it works and where the values are. Prompts: prompts.cpp, dtr_prompt_icons.h.

Causes worth knowing
- The game goes by the clock (main loop sub_8291E168, update sub_8291E050), so any frame rate runs at the right speed;
  walking and turning were measured the same at 30, 60 and 120.
- V-Sync at half the frame rate would come from pictures shown on every second vblank (`kVblanksPerFrame`, options.cpp).
- The camera conductor is *(8300EBEC): +444 camera, +848 / +864 where and what it looks at, +884 field of view, +892 shakers.
- A character: +24 control, +740 health, +1040 / +1044 tilt and turn, +1504 focus.
- Script functions have a table: function, hash of the name, factory, name.
- Reconfiguring CMake puts the Xenia patch back: regenerate `patches/xenia-dtr.patch` after any edit there.
- After a new hook, rebuild `ci/stub_ppc` from the undefined `sub_` symbols (llvm-nm).

Launcher and F1 menu
- Pictures in `launcher/art` come from `tools/make_menu_art.py` and the project's artwork. The letters are the game's own,
  read from the player's disc by `launcher/gameart.h` (font in `Packages/<language>/w_main_world.xen`: 87 pixels, DXT3,
  not tiled, bytes swapped); without the disc, Arial narrowed. The percent sign is cut off in the game's font and
  is completed there. None of it is in the repository.

Test switches: `DTR_AUTOPRESS` with `DTR_AUTOPRESS_DELAY`, `DTR_CHAPTER=n` (0 to 11: which chapter a chosen level starts),
`DTR_DUMP_FRAMES`, `DTR_MOVE_LOG=1`, `DTR_CAMERA_LOG=1`, `DTR_EFFECTS_LOG=1`, `DTR_NO_TEXT_PATCH=1`.

Not checked: whole chapters, bosses, fights above 60 FPS, camera shake at 0, sound by ear, long sessions, a real
ultrawide monitor, handhelds, Linux, clang-cl. One start in over two hundred hung once, without a cause found. On the main menu the
game's "Save Folder" prompt does nothing: saves always go to `game/hdd`.
