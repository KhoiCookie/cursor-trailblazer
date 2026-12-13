// What the app window can see and change. Portable: no Windows headers.
#pragma once
#include "trail.h"

struct Model {
    trail::Settings s;
    bool dot = true;
    bool paused = false;
    bool toTray = true;    // closing the window keeps the app running in the tray
    bool startup = false;  // start with Windows
};

struct Host {
    virtual ~Host() = default;
    virtual Model& model() = 0;
    virtual void apply() = 0;  // save the model and put it into effect
    virtual void toggleStartup() = 0;
    virtual void quit() = 0;
    virtual void closeWindow() = 0;
    virtual void minimizeWindow() = 0;
    virtual void toggleMaximize() = 0;
};
