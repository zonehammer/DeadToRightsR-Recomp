#include "app/app.h"
#include "dtr/host.h"
#include "dtr/input.h"
#include "dtr/menu.h"
#include "game_names.h"

// what the runtime asks of the game; strings must be set, hooks may stay null
// GAME_TITLE, GAME_EXE, GAME_XEX and GAME_LANGUAGES come from config/game.toml, L"" makes text wide
const app::GameInfo app::kGame = {
    .title = L"Dead to Rights Retribution",
    .short_title = L"Dead to Rights Retribution",
    .name = L"" GAME_EXE,
    .log = GAME_EXE,
    .settings = "settings.toml",
    .splash = L"splash",
    .missing = L"The game's files are missing. Put your own disc image (.iso) in the assets folder beside this program.",
    .images = {{GAME_XEX, GAME_EXE}},
    .releases = {},
    .options = {},
    .load = nullptr,
    .save = nullptr,
    .init = dtr::host::Init,
    .loaded = nullptr,
    .window = dtr::host::Window,
    .message = dtr::host::Message,
    .ui = dtr::host::Draw,
    .pad = dtr::PadHook,
    .rumble = dtr::RumbleHook,
    .talk_key = nullptr,
    .achievements = dtr::menu::ShowAchievements,
    .sign_in = nullptr,
    .live = nullptr,
    .message_box = dtr::menu::ShowMessageBox,
    .type_text = dtr::menu::ShowKeyboard,
    .font = nullptr,
    .picture_font = nullptr,
    .compiler_colours = {0xFF141212, 0xFFDEDCD8, 0xFFA6A3A0, 0xFF2C2929, 0xFFCC162C, 0xFFFFFFF6},
    .languages = {GAME_LANGUAGES},
    .frame_aspect = dtr::host::FrameAspect,
    .frame_colour = nullptr,
    .half_pixel_offset = false,
    .title_frame_rate = false,   // its own clock follows any rate
    .keyboard = true,            // src/dtr/input.cpp feeds it the keyboard and mouse
};
