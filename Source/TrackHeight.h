#pragma once
#include <array>

namespace composer::trackHeight
{
inline constexpr int minimum = 24, normal = 38, maximum = 320, step = 4;
inline constexpr std::array<int, 5> presets { minimum, 30, normal, 76, 152 };
inline constexpr std::array<const char*, 5> names { "Micro", "Mini", "Normal", "Big", "Jumbo" };
inline constexpr const char* property = "composerTrackHeight";
}
