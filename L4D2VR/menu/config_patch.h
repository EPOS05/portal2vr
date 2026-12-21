// Edits "Key=value  # comment" text in place: values change, comments / ordering / line endings stay.
// Platform independent on purpose so it is unit-tested on any machine (menu/test_menu.cpp).
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace menu {

// Returns `text` with every (key, value) applied. A key that isn't in the file is appended at the end.
std::string patchConfig(const std::string& text, const std::vector<std::pair<std::string, std::string>>& changes);

// 43.2 -> "43.2", 1 -> "1.0", 0.15 -> "0.15"  (same style as the shipped config.txt)
std::string formatConfigNumber(double v);

} // namespace menu
