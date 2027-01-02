// What the options, controls and hooks ask of the window and the picture (host.cpp, render.cpp, menu.cpp).
#pragma once
#include <cstdint>
#include <string>

namespace dtr::renderer
{
    void OptionsChanged();           // after every change and at the start: to the runtime's own settings
    void SetCursorHidden(bool hidden);
    void ToggleFullscreen();
    void SetFullscreen(bool on);
    void SaveScreenshot();           // the game's next frame, without menus
    bool OverlayOpen();
    void ToggleOverlay();
    void RefreshOverlay();
    // Ultrawide: how many times wider than 16:9 the picture is shown (1 = 16:9).
    float PictureWide();
    void NoteGameplayView();         // the game set up its 3D camera
    void NoteStoryScene(bool shown);
    void RecheckTextures();          // the button pictures changed
    void QuitGame();
}
