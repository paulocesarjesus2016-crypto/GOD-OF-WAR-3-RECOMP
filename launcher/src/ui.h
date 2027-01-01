#pragma once
#include "util.h"
#include "app.h"

// Creates the launcher window and runs its message loop until it is closed.
// Requires GDI+ and COM (STA) to be initialised by the caller.
int RunLauncherWindow(HINSTANCE hInst, AppState& app, int nCmdShow);
