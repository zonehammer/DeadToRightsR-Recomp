// The F1 menu and what else is drawn over the picture (menu.cpp): the hooks of app::GameInfo.
#pragma once

namespace xam { struct Prompt; struct TextPrompt; }

namespace dtr::menu
{
    void Window(void* hwnd);     // the game's window is up, the fonts' texture not made yet
    void TextureMade();          // it is, and no renderer has taken it yet
    void Draw(double fps);
    bool ShowAchievements();
    bool ShowMessageBox(const xam::Prompt& box);
    bool ShowKeyboard(const xam::TextPrompt& ask);
}
