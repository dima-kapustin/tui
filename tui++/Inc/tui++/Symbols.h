#pragma once

#include <tui++/Char.h>

namespace tui::Symbols {

constexpr Char DOWN_AND_RIGHT_LIGHT = L'┌';
constexpr Char DOWN_AND_RIGHT_HEAVY = L'┏';
constexpr Char DOWN_AND_RIGHT_DOUBLE = L'╔';
constexpr Char DOWN_AND_RIGHT_ARC = L'╭';
constexpr Char DOWN_AND_LEFT_LIGHT = L'┐';
constexpr Char DOWN_AND_LEFT_HEAVY = L'┓';
constexpr Char DOWN_AND_LEFT_DOUBLE = L'╗';
constexpr Char DOWN_AND_LEFT_ARC = L'╮';
constexpr Char UP_AND_RIGHT_LIGHT = L'└';
constexpr Char UP_AND_RIGHT_HEAVY = L'┗';
constexpr Char UP_AND_RIGHT_DOUBLE = L'╚';
constexpr Char UP_AND_RIGHT_ARC = L'╰';
constexpr Char UP_AND_LEFT_LIGHT = L'┘';
constexpr Char UP_AND_LEFT_HEAVY = L'┛';
constexpr Char UP_AND_LEFT_DOUBLE = L'╝';
constexpr Char UP_AND_LEFT_ARC = L'╯';
constexpr Char VERTICAL_LIGHT = L'│';
constexpr Char VERTICAL_HEAVY = L'┃';
constexpr Char VERTICAL_DOUBLE = L'║';
constexpr Char VERTICAL_LIGHT_DOUBLE_DASH = L'╎';
constexpr Char VERTICAL_HEAVY_DOUBLE_DASH = L'╏';
constexpr Char VERTICAL_LIGHT_TRIPLE_DASH = L'┆';
constexpr Char VERTICAL_HEAVY_TRIPLE_DASH = L'┇';
constexpr Char VERTICAL_LIGHT_QUADRUPLE_DASH = L'┊';
constexpr Char VERTICAL_HEAVY_QUADRUPLE_DASH = L'┋';

constexpr Char HORIZONTAL_LIGHT = L'─';
constexpr Char HORIZONTAL_HEAVY = L'━';
constexpr Char HORIZONTAL_DOUBLE = L'═';
constexpr Char HORIZONTAL_LIGHT_DOUBLE_DASH = L'╌';
constexpr Char HORIZONTAL_HEAVY_DOUBLE_DASH = L'╍';
constexpr Char HORIZONTAL_LIGHT_TRIPLE_DASH = L'┄';
constexpr Char HORIZONTAL_HEAVY_TRIPLE_DASH = L'┅';
constexpr Char HORIZONTAL_LIGHT_QUADRUPLE_DASH = L'┈';
constexpr Char HORIZONTAL_HEAVY_QUADRUPLE_DASH = L'┉';

constexpr Char CROSS_LIGHT = L'┼';
constexpr Char CROSS_HEAVY = L'╋';
constexpr Char CROSS_DOUBLE = L'╬';
constexpr Char CROSS_HORIZONTAL_DOUBLE_VERTICAL_LIGHT = L'╪';
constexpr Char CROSS_HORIZONTAL_LIGHT_VERTICAL_DOUBLE = L'╫';

constexpr Char T_UP_LIGHT = L'┴'; // BOTTOM TEE in Alternative Character Set (ACS)
constexpr Char T_DOWN_LIGHT = L'┬'; // TOP TEE in Alternative Character Set (ACS)
constexpr Char T_LEFT_LIGHT = L'├'; // LEFT TEE in Alternative Character Set (ACS)
constexpr Char T_RIGHT_LIGHT = L'┤'; // RIGHT TEE in Alternative Character Set (ACS)

constexpr Char T_UP_HEAVY = L'┻';
constexpr Char T_DOWN_HEAVY = L'┳';
constexpr Char T_LEFT_HEAVY = L'┣';
constexpr Char T_RIGHT_HEAVY = L'┫';

constexpr Char T_UP_HORIZONTAL_LIGHT_VERTICAL_DOUBLE = L'╨';
constexpr Char T_DOWN_HORIZONTAL_LIGHT_VERTICAL_DOUBLE = L'╥';
constexpr Char T_RIGHT_HORIZONTAL_DOUBLE_VERTICAL_LIGHT = L'╞';
constexpr Char T_LEFT_HORIZONTAL_DOUBLE_VERTICAL_LIGHT = L'╡';

constexpr Char T_UP_HORIZONTAL_DOUBLE_VERTICAL_LIGHT = L'╧';
constexpr Char T_DOWN_HORIZONTAL_DOUBLE_VERTICAL_LIGHT = L'╤';
constexpr Char T_RIGHT_HORIZONTAL_LIGHT_VERTICAL_DOUBLE = L'╟';
constexpr Char T_LEFT_HORIZONTAL_LIGHT_VERTICAL_DOUBLE = L'╢';

constexpr Char T_UP_DOUBLE = L'╩';
constexpr Char T_DOWN_DOUBLE = L'╦';
constexpr Char T_RIGHT_DOUBLE = L'╠';
constexpr Char T_LEFT_DOUBLE = L'╣';

constexpr Char FACE_WHITE = L'☺';
constexpr Char FACE_BLACK = L'☻';

constexpr Char HEART = L'♥';
constexpr Char CLUB = L'♣';
constexpr Char DIAMOND = L'♦';
constexpr Char SPADES = L'♠';

constexpr Char BULLET = L'•';
constexpr Char BULLET_INVERSE = L'◘';

constexpr Char CIRCLE_WHITE = L'○'; // U+25CB
constexpr Char CIRCLE_BLACK = L'●'; // U+25CF
constexpr Char CIRCLE_INVERSE_WHITE = L'◙';

// Check/radio indicators. The check box pair (U+2610/U+2611) and the radio
// pair (U+25CB/U+25CF) are single glyphs that most terminal fonts provide
// (the toolkit measures them with the text metrics, so the layout adapts
// where a font renders them wider).
constexpr Char CHECK_MARK = L'✓'; // U+2713
constexpr Char SQUARE_ROOT = L'√'; // U+221A
constexpr Char BALLOT_BOX = L'☐'; // U+2610
constexpr Char BALLOT_BOX_WITH_CHECK = L'☑'; // U+2611
constexpr Char BALLOT_BOX_WITH_X = L'☒'; // U+2612

constexpr Char CHECK_BOX = BALLOT_BOX;
constexpr Char CHECK_BOX_CHECKED = BALLOT_BOX_WITH_X;

constexpr Char RADIO_BUTTON = CIRCLE_WHITE;
constexpr Char RADIO_BUTTON_CHECKED = CIRCLE_BLACK;

// The switch's horizontal track: the two rounded ends (the parens every font
// draws curved) and the round thumb that slides between them (see Switch).
constexpr Char SWITCH_TRACK_LEFT = L'(';
constexpr Char SWITCH_TRACK_RIGHT = L')';
constexpr Char SWITCH_THUMB = CIRCLE_BLACK;

constexpr Char SQUARE_SOLID = L'■';
constexpr Char SQUARE_SOLID_SMALL = L'▪';
constexpr Char SQUARE_OUTLINED = L'□';
constexpr Char SQUARE_OUTLINED_SMALL = L'▫';

constexpr Char FEMALE = L'♀';
constexpr Char MALE = L'♂';

constexpr Char ARROW_UP = L'↑';
constexpr Char ARROW_DOWN = L'↓';
constexpr Char ARROW_RIGHT = L'→';
constexpr Char ARROW_LEFT = L'←';

constexpr Char BLOCK_SOLID = L'█';
constexpr Char BLOCK_DENSE = L'▓';
constexpr Char BLOCK_MIDDLE = L'▒';
constexpr Char BLOCK_SPARSE = L'░';
constexpr Char TRIANGLE_RIGHT_POINTING_BLACK = L'►';
constexpr Char TRIANGLE_RIGHT_POINTING_SMALL_BLACK = L'▸'; // U+25B8
constexpr Char TRIANGLE_LEFT_POINTING_SMALL_BLACK = L'◂'; // U+25C2
constexpr Char TRIANGLE_UP_POINTING_SMALL_BLACK = L'▴'; // U+25B4
constexpr Char TRIANGLE_LEFT_POINTING_BLACK = L'◄';
constexpr Char TRIANGLE_UP_POINTING_BLACK = L'▲';
constexpr Char TRIANGLE_DOWN_POINTING_BLACK = L'▼';
constexpr Char TRIANGLE_DOWN_POINTING_SMALL_BLACK = L'▾'; // U+25BE

constexpr Char TRIANGLE_RIGHT_POINTING_MEDIUM_BLACK = L'⏵'; // U+23F5
constexpr Char TRIANGLE_LEFT_POINTING_MEDIUM_BLACK = L'⏴'; // U+23F4
constexpr Char TRIANGLE_UP_POINTING_MEDIUM_BLACK = L'⏶'; // U+23F6
constexpr Char TRIANGLE_DOWN_POINTING_MEDIUM_BLACK = L'⏷'; // U+23F7

// An optional window grow grip (U+25E2). The built-in default is the
// single-line corner (UP_AND_LEFT_LIGHT), which every terminal font carries;
// this triangle is for a theme whose font has it.
constexpr Char TRIANGLE_LOWER_RIGHT_BLACK = L'◢';

// The close control's glyph inside the brackets a theme may keep or drop. U+00D7
// is Latin-1, so every terminal font carries it.
constexpr Char MULTIPLICATION_SIGN = L'×';

constexpr Char PLUS_MINUS = L'±';
constexpr Char SQUARED_PLUS = L'⊞'; // U+229E
constexpr Char SQUARED_MINUS = L'⊟'; // U+229F
constexpr Char LESS_THAN_OR_EQUAL_TO = L'≤';
constexpr Char GREATER_THAN_OR_EQUAL_TO = L'≥';
constexpr Char NOT_EQUAL = L'≠';
constexpr Char DEGREES = L'°';
constexpr Char PI = L'π';

}

