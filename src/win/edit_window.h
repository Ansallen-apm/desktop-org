// Full-screen overlay for creating, moving and resizing zones.
#pragma once
#include "win.h"
#include "zone_editor.h"

// Runs until the user finishes. True = apply the changes in `editor`, False = discard them.
bool RunEditMode(ZoneEditor& editor);
