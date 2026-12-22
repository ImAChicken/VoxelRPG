#pragma once
#include <cstdint>
// What the menus' stand-in mouse did this frame, for its sound (ui/PadNav.h takeCue; audio/Moments.h)
enum class NavCue : uint8_t { None, Move, Click, Back, Slide, Choice };
