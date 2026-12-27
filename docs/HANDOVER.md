# Hand-over notes

Dead to Rights Retribution, European disc, title ID 4E4D07F5, image base 0x82000000. Template: Blades of Time.

| Functions hooked | File | Why |
|---|---|---|
| sub_826E3060, sub_826864A8 | dtr_fps.cpp | frame rate and game speed |
| sub_825AE580 | dtr_movies.cpp | startup logos |
| sub_827B20E8, sub_82805118, sub_827B9C58, sub_826B10E8 | dtr_camera.cpp | field of view, 1:1 mouse aim |
| sub_826620B8, sub_826622E0, sub_82733960 | dtr_cheats.cpp | health, focus, hits |
| sub_826FABA0, sub_826FB728, sub_827BB298, sub_827BB170 | dtr_cheats.cpp | bloom, depth of field, camera shake |
| sub_825C4260, sub_825C3A90, sub_825C3980 | dtr_words.cpp | neutral wording, stick and Start names |
| sub_8265F388 | dtr_custom.cpp | colour of the headband's tails |
| sub_827E4930 | dtr_waypoints.cpp | enemy stuck below its waypoint (combatintro only) |

Causes worth knowing
- Silent cutscene voices: an XMA packet in which no frame starts, last of its stream in the buffer. The stream's
  skip chain must be followed into the next buffer (xma_context_new.cc). `DTR_XMA_FOLLOW_CHAIN=0` turns it off.
- Black flicker on DTR's headband: Direct3D shrinks a constant depth offset on a float depth buffer, so two
  surfaces fought over which was in front. It is now added to the depth in the vertex shader, as the console does
  (draw_util, `DTR_FLAT_DEPTH_OFFSET=0` turns it off).
- V-Sync at half the frame rate: the game shows a picture on every second vblank (`kVblanksPerFrame` in options.cpp).
- Pacing: only new game frames are shown, and the game step is smoothed to the even frame time (drift is repaid).
  `DTR_OLD_PACING=1` turns both off, `DTR_PACE_CSV=file` records them.
- God mode is left as it is: the first boss has to beat the player, so the option only says to turn it off there.
- Black frames: EDRAM ranges are kept from wrapping (`DTR_RT_NO_EDRAM_WRAP=0` turns it off).
- A black-only pass draws DTR's hair; close story views never draw its colour. See the comment at IssueDraw in Xenia's
  command_processor.cc and `Hair` in dtr_custom.cpp.
- Reconfiguring CMake puts the Xenia patch back: regenerate `patches/xenia-dtr.patch` after any edit there.
- After a new hook, rebuild `ci/stub_ppc` from the undefined `sub_` symbols (llvm-nm).

Ultrawide (`ultrawide` in dtr.ini: 0 = 16:9, 1 = as the screen or window, 2 = 21:9, 3 = 32:9; `ultrawide_scenes`)
- The game still draws a 1280x720 picture. It is shown stretched to the wider shape, with more pixels across
  (`draw_resolution_scale_x`), and sub_826B10E8 widens every 16:9 camera by the same factor. Real cameras see more;
  flat ones (HUD, menus) keep their things in the middle 16:9.
- Layers that cover the whole 16:9 (pause, fades) are stretched to the sides in Xenia: `FrWidenLayer` in
  command_processor.cc. `DTR_LAYER_LOG=1` lists them. Films are left alone.
- Main menu, loading screens and, if chosen, story scenes are shown 16:9 (`DisplayAspect` in xenia_bridge.cpp). The
  menu is known by background_movie.bik, a level by its .nrm.bin. The loading screen is known by the first new camera
  after an `\interludes\*.nrm.bin` opens, and by the close view of the eyes (20.41 degrees, far 950): `Interlude`
  in dtr_camera.cpp. `DTR_FOV_LOG=1` lists cameras.
- Known: thin strips beside the split-screen panels in "seven" for about a second.

Edit mode (launcher > Customise; `custom_look` in dtr.ini, "Use my look" in the F1 menu)
- launcher/packed.h unpacks the .bin files, gamefile.h reads levels, models and textures, wardrobe.h knows what is
  where on them and saves, easel.h paints and draws, customise.h is the page.
- Saved in `game\hdd\customise`: `looks.txt`, `paint\`, and `game\*.look` for the game (format in dtr_custom.cpp).
  A texture is known by its fingerprint. Body, hair, sword and charm are the same data in all levels; Justice's
  arena also has DTR without his headband ("bare").
- The game's files are never written. `DTR_NO_CUSTOM_LOOK=1` ignores all of it.
- Not changed: `dtr_closeup.txd` (a 1024 x 512 picture in every level; where it is shown isn't known).

Test switches: `DTR_AUTOPRESS`, `DTR_AUDIO_DUMP`, `DTR_DARK_LOG=1` with `DTR_DUMP_FRAMES`,
`DTR_TEST_WAYPOINT=8`, `DTR_NO_WAYPOINT_FIX=1`, `DTR_NO_TEXT_PATCH=1`, `DTR_NO_SPLASH=1`.

Not checked: the edited look on DTR without his headband (late in the last chapter), whole levels, bosses, Lowdown East Pass at 60 FPS, long
sessions, handhelds, Linux. The stuck enemy fix was seen working in a real play session.
