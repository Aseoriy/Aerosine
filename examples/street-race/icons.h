// The addon's pictures, drawn by code: one sheet of 8 x 3 cells of 128 pixels, for draw_image_part.
#pragma once
#include <cstdint>
#include <vector>
namespace icons {
constexpr int kCell = 128, kCols = 8, kRows = 3, kWidth = kCell * kCols, kHeight = kCell * kRows, kCells = kCols * kRows;
enum Icon { Gold, Silver, Bronze, NoMedal, Trophy, Glow, Spare1, Spare2,          // row 0: in their own colours
            Flag, Watch, Ghost, Bolt, Star, Camera, Gate, UTurn, kAccent = 8 };   // row 1: white. + kAccent: the same in cyan (row 2)
void drawCell(std::vector<uint32_t>& sheet, int cell);  // one cell a frame: about 1 ms each
}
