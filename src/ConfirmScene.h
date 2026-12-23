#pragma once

#include "Menu.h"

extern Scene confirmScene;

// Call just before push_scene(&confirmScene, ...): that question shows only
// a red No and a green Yes, with no orange Back (used by Strip Z code and Delete file).
void confirm_no_back();
