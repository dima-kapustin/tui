# Symbols and font coverage

The toolkit paints its widget glyphs as single Unicode characters measured with
the text metrics (see `tui++/Inc/tui++/Symbols.h`). A text terminal draws a
character only when its font carries it; otherwise it shows a placeholder (a
boxed question mark, a rectangle, a dotted box, depending on the terminal).

The `symbols` page of `tui++demo` renders the symbols the toolkit uses, one line per glyph with
its code point, its UTF-8 bytes and its name, so the coverage of a terminal and
font can be checked directly:

```
build/tui++demo/tui++demo.exe [text|sixel] --page symbols
```

`Ctrl+A` selects the sheet, `Ctrl+C` copies it (the toolkit's `Clipboard`
publishes to the Windows clipboard on Windows; other platforms keep it
in-process), `Ctrl+Q` or `File > Exit` quits. The text backend draws through
the terminal's own font; the sixel backend draws through the embedded
outline face (see `tui++/Inc/tui++/terminal/sixel/SixelFont.h`) and does not
depend on the terminal font.

## Menu submenu arrow

A popup row that opens a submenu (`Menu` inside a `PopupMenu`) draws the arrow
at its right edge. The text look-and-feel uses `U+25B8 BLACK RIGHT-POINTING
SMALL TRIANGLE` (`▸`, UTF-8 `E2 96 B8`): it is the one right-pointing triangle
that rendered in both console fonts tested. The sixel look-and-feel draws the
same triangle from the same outline face.

## Tree handles and guides

The text tree draws its expand/collapse handles with `▸` (U+25B8) and `▾`
(U+25BE), and its ancestor guides and elbows with `│` (U+2502), `├` (U+251C),
`└` (U+2514) and `─` (U+2500). The box-drawing glyphs are the toolkit's
existing border symbols; the small triangles are the ones the menu arrow
already uses. The sixel tree draws the guides and elbows as pixel lines and
the handles from the embedded outline face. Both are listed in the symbols page,
which is the font-coverage check for the terminal in use.

## Window chrome

The window chrome (see `RootPaneUI`) is drawn from theme values. The text
themes draw it in the top border row: the title is embedded in the rule, the
close/maximize controls sit at its right edge and the bottom-right corner
carries the grow grip. Their default glyphs are `[×]` (U+00D7), `[↑]` (U+2191)
and `[↓]` (U+2193), with `RootPane.Grip.Glyph` defaulting to `┘` (U+2518), the
single-line corner every terminal font carries. A theme may drop the brackets,
use the frame's own corner glyph (`╝` for a double border, `╯` for a rounded
light one) so the grip recolors the corner instead of replacing it, or `◢`
(U+25E2) where the font has it.

The sixel themes draw a Material-style top app bar two lines tall with the
title at the left, without a frame border or a corner grip:

- `RootPane.Title.Height` is `2` and `RootPane.Title.Alignment` is `LEFT`;
- `RootPane.Close.Glyph`, `RootPane.Maximize.Glyph` and
  `RootPane.Maximize.RestoreGlyph` are bare `×`, `↑` and `↓`;
- `RootPane.Grip.Glyph` is empty, which hides the grip; a window can turn its
  grip off as well.

The controls and the grip draw in the frame border's colors by default;
`RootPane.Close.*`, `RootPane.Maximize.*` and `RootPane.Grip.*` color keys
(background, foreground, and the controls' pressed pair) override them.

All are listed in the symbols page with their code points; a font that lacks them
shows the terminal's placeholder.

## Image block glyphs

The text backend draws an image as 4x8 block art (`TextImageEncoder`). Its
default "safe" glyph set is the symbols the toolkit's own text theme already
uses (`█ ░ ▒ ▓` and the light box drawing) plus the half blocks `▀ ▄ ▌ ▐`.
A font that carries the full Block Elements range can render more detail by
switching the theme:

```
TextImage {
    Glyphs: "FULL"
}
```

in `.tui/laf/text/light.tui` or `dark.tui`, or with
`TUI_IMAGE_GLYPHS=FULL` for one run. The full set adds the vertical and
horizontal eighths, the quadrants and `▪`; a font without those ranges shows
the terminal's placeholder instead. The `image block glyphs (full set)`
section of the symbols page lists every code point the renderer can emit.

The observed coverage below was recorded before the image glyphs were added;
run the symbols page with the terminal font in use to check the image set.

## Observed coverage

Checked with the symbols page on the fonts below. A code point in the lists is
missing from the font and shows the terminal's placeholder instead of the
glyph.

### Consolas - boxed question mark

| Code | Glyph | UTF-8 | Name |
| --- | --- | --- | --- |
| U+23F4 | ⏴ | E2 8F B4 | TRIANGLE_LEFT_POINTING_MEDIUM_BLACK |
| U+23F5 | ⏵ | E2 8F B5 | TRIANGLE_RIGHT_POINTING_MEDIUM_BLACK |
| U+23F6 | ⏶ | E2 8F B6 | TRIANGLE_UP_POINTING_MEDIUM_BLACK |
| U+23F7 | ⏷ | E2 8F B7 | TRIANGLE_DOWN_POINTING_MEDIUM_BLACK |
| U+25B5 | ▵ | E2 96 B5 | WHITE UP-POINTING SMALL TRIANGLE |
| U+25B6 | ▶ | E2 96 B6 | BLACK RIGHT-POINTING TRIANGLE |
| U+25B7 | ▷ | E2 96 B7 | WHITE RIGHT-POINTING TRIANGLE |
| U+25B9 | ▹ | E2 96 B9 | WHITE RIGHT-POINTING SMALL TRIANGLE |
| U+25BB | ▻ | E2 96 BB | WHITE RIGHT-POINTING POINTER |
| U+25BF | ▿ | E2 96 BF | WHITE DOWN-POINTING SMALL TRIANGLE |
| U+25C0 | ◀ | E2 97 80 | BLACK LEFT-POINTING TRIANGLE |
| U+25C1 | ◁ | E2 97 81 | WHITE LEFT-POINTING TRIANGLE |
| U+25C3 | ◃ | E2 97 83 | WHITE LEFT-POINTING SMALL TRIANGLE |
| U+25C5 | ◅ | E2 97 85 | WHITE LEFT-POINTING POINTER |
| U+276E | ❮ | E2 9D AE | HEAVY LEFT-POINTING ANGLE QUOTATION MARK |
| U+276F | ❯ | E2 9D AF | HEAVY RIGHT-POINTING ANGLE QUOTATION MARK |

### Cascadia Code - rectangle

| Code | Glyph | UTF-8 | Name |
| --- | --- | --- | --- |
| U+23F4 | ⏴ | E2 8F B4 | TRIANGLE_LEFT_POINTING_MEDIUM_BLACK |
| U+23F5 | ⏵ | E2 8F B5 | TRIANGLE_RIGHT_POINTING_MEDIUM_BLACK |
| U+23F6 | ⏶ | E2 8F B6 | TRIANGLE_UP_POINTING_MEDIUM_BLACK |
| U+23F7 | ⏷ | E2 8F B7 | TRIANGLE_DOWN_POINTING_MEDIUM_BLACK |

`U+25B8` (`▸`, UTF-8 `E2 96 B8`) renders in both fonts, which is why the menu
arrow uses it. `U+25BA` (`►`) also renders in both but is the larger pointer.
