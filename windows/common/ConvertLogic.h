#pragma once

#include <string>

// Thin wrapper around ttime_convert_directed (Auto / EWTS→Unicode / Unicode→EWTS).
namespace ttime_convert_logic {

enum class Direction : int {
    Auto = 0,
    ToTibetan = 1,
    ToWylie = 2,
};

struct Result {
    std::wstring text;
    Direction used = Direction::ToTibetan;
};

// `precomposed` should match OutputPrecomposed(). Empty input → empty text.
Result Convert(const std::wstring &input, Direction direction, bool precomposed);

bool ContainsTibetan(const std::wstring &text);

}  // namespace ttime_convert_logic
