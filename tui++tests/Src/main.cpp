// tui++tests: the automated unit tests.
//
// Without arguments every unit test runs, then the program exits. Arguments do
// not run anything: they print where the interactive tools live.
//
//   tui++demo [text|sixel] [--page ID]            the component browser
//   tui++themes [text|sixel]                      the theme editor
//
// The interactive demos live in the tui++demo browser; the font tools run as
// its Symbols and Sixel font pages.
//
// Run the pack by hand with stdout piped or redirected: the text screen takes
// its geometry from the console on stdout, and the paint suites assume the
// 80x24 fallback a non-console stdout selects. stderr keeps the failure
// diagnostics; piping stdout (`... | cat`) also keeps the PASS lines visible.
// The build's regression targets capture stdout already, so they need none.

#include <tui++/Clipboard.h>
#include <tui++/KeyStroke.h>
#include <tui++/terminal/Terminal.h>

#include <cstdio>
#include <string_view>

using namespace tui;

void test_utf8();
void test_Env();
void test_Char();
void test_EnumMask();
void test_KeyStroke();
void test_EventSource();
void test_Event();
void test_atomic_ptr();
void test_CharIterator();
void test_Action();
void test_Color();
void test_Palette();
void test_CellValue();
void test_SixelFont();
void test_SixelEncoder();
void test_SixelGraphics();
void test_Menu();
void test_MenuKeyboard();
void test_MenuSubmenu();
void test_MenuAccelerators();
void test_MenuBarHoverSwitch();
void test_FocusTraversal();
void test_TextBuffer();
void test_TreeModel();
void test_Tree();
void test_TreeUI();
void test_TableModel();
void test_Table();
void test_TableEditor();
void test_TableUI();
void test_TreeTable();
void test_ScrollPane();
void test_SplitPane();
void test_TabbedPane();
void test_List();
void test_ColumnLayout();
void test_Theme();
void test_ThemeDocument();
void test_LiveReinstall();
void test_TextArea_editing();
void test_TextAreaErgonomics();
void test_TextScreen_scroll();
void test_TextScreen_horizontal_scroll();
void test_TextScreen_popup_over_scroll();
void test_TextScreen_scroll_keeps_fixed_ui_out_of_band();
void test_TextScreen_popup_close_erasure();
void test_TextScreen_combo_arrow_repaint();
void test_TextScreen_clipped_border_repaint();
void test_TextScreen_repaint_over_unknown_content();
void test_TextScreen_scrollbar_repaint();
void test_TextScreen_wide_glyph_at_the_viewport_edge();
void test_TextScreen_control_character_draw();
void test_TextArea_caret();
void test_TextArea_tab_glyph();
void test_TextArea_selection();
void test_TextArea_find_all();
void test_TextArea_occurrences();
void test_ButtonFocus();
void test_IconButton();
void test_ToggleFace();
void test_CheckBoxIndicator();
void test_IndicatorAlignment();
void test_MouseCellHit();
void test_InputTranslation();
void test_BracketedPaste();
void test_win32_input_decode();
void test_PushToTalk();
void test_text_field();
void test_Widgets();
void test_BusyIndicator();
void test_StatusBar();
void test_TerminalFocus();
void test_SearchField();
void test_PathField();
void test_FileChooser();
void test_FilteredTableModel();
void test_PaintSnapshot();
void test_EmojiWidth();
void test_ColorChooser();
void test_ColorDepth();
void test_Slider();
void test_LevelBar();
void test_ProgressBar();
void test_SignalWave();
void test_GraphView();
void test_GraphViewKeyboardTraversal();
void test_GraphViewHighlight();
void test_Audio();
void test_AudioDuplex();
void test_AudioDevice();
void test_VoiceRecorder();
void test_Camera();
void test_VideoView();
void test_Shadow();
void test_Opacity();
void test_ContextMenu();
void test_Dialog();
void test_Window();
void test_TextLayout();
void test_Hyperlink();
void test_Image();
void test_ImageView();
void test_TextImageEncoder();
void test_TextMetrics();
void test_Markdown();
void test_MarkdownOutline();
void test_MarkdownView();
void test_MarkdownPlugin();
void test_MarkdownEmbed();
void test_Syntax();
void test_TextAreaSyntax();
void test_ToolTip();

int main(int argc, char *argv[]) {
  // stderr/stdout are file-buffered when redirected; abort() would lose the
  // buffer, hiding which test failed. Unbuffered output keeps the diagnostics.
  setvbuf(stderr, nullptr, _IONBF, 0);
  setvbuf(stdout, nullptr, _IONBF, 0);

  // Every suite runs on each build; a copy must not replace the developer's
  // OS clipboard with test strings. The tests assert the in-process store.
  Clipboard::set_system_enabled(false);

  // The tests decode truecolor SGR, so the environment's TERM/COLORTERM must
  // not change the text screen's depth under them.
  terminal.set_color_depth(Terminal::ColorDepth::TRUECOLOR);

  test_utf8();
  test_Env();
  test_Char();
  test_EnumMask();
  test_KeyStroke();
  test_EventSource();
  test_Event();
  test_atomic_ptr();
  test_CharIterator();
  test_Action();
  test_Color();
  test_Palette();
  test_CellValue();
  test_SixelFont();
  test_SixelEncoder();
  test_SixelGraphics();
  test_Menu();
  test_MenuKeyboard();
  test_MenuSubmenu();
  test_MenuAccelerators();
  test_MenuBarHoverSwitch();
  test_FocusTraversal();
  test_TextBuffer();
  test_TreeModel();
  test_Tree();
  test_TreeUI();
  test_TableModel();
  test_Table();
  test_TableEditor();
  test_TableUI();
  test_TreeTable();
  test_ScrollPane();
  test_SplitPane();
  test_TabbedPane();
  test_List();
  test_ColumnLayout();
  test_Theme();
  test_ThemeDocument();
  test_LiveReinstall();
  test_TextArea_editing();
  test_TextAreaErgonomics();
  test_TextScreen_scroll();
  test_TextScreen_horizontal_scroll();
  test_TextScreen_popup_over_scroll();
  test_TextScreen_scroll_keeps_fixed_ui_out_of_band();
  test_TextScreen_popup_close_erasure();
  test_TextScreen_combo_arrow_repaint();
  test_TextScreen_clipped_border_repaint();
  test_TextScreen_repaint_over_unknown_content();
  test_TextScreen_scrollbar_repaint();
  test_TextScreen_wide_glyph_at_the_viewport_edge();
  test_TextScreen_control_character_draw();
  test_TextArea_caret();
  test_TextArea_tab_glyph();
  test_TextArea_selection();
  test_TextArea_find_all();
  test_TextArea_occurrences();
  test_ButtonFocus();
  test_IconButton();
  test_ToggleFace();
  test_CheckBoxIndicator();
  test_IndicatorAlignment();
  test_MouseCellHit();
  test_InputTranslation();
  test_BracketedPaste();
  test_win32_input_decode();
  test_PushToTalk();
  test_text_field();
  test_Widgets();
  test_BusyIndicator();
  test_StatusBar();
  test_TerminalFocus();
  test_SearchField();
  test_PathField();
  test_FileChooser();
  test_FilteredTableModel();
  test_PaintSnapshot();
  test_EmojiWidth();
  test_ColorChooser();
  test_ColorDepth();
  test_Slider();
  test_LevelBar();
  test_ProgressBar();
  test_SignalWave();
  test_GraphView();
  test_GraphViewKeyboardTraversal();
  test_GraphViewHighlight();
  test_Audio();
  test_AudioDuplex();
  test_AudioDevice();
  test_VoiceRecorder();
  test_Camera();
  test_VideoView();
  test_Shadow();
  test_Opacity();
  test_ContextMenu();
  test_Dialog();
  test_Window();
  test_TextLayout();
  test_Hyperlink();
  test_Image();
  test_ImageView();
  test_TextImageEncoder();
  test_TextMetrics();
  test_Markdown();
  test_MarkdownOutline();
  test_MarkdownView();
  test_MarkdownPlugin();
  test_MarkdownEmbed();
  test_Syntax();
  test_TextAreaSyntax();
  test_ToolTip();

  if (argc > 1) {
    // The modes that used to run here point at their new homes instead of
    // failing silently.
    std::fprintf(stderr, "The interactive tools are separate projects:\n"
                         "  tui++demo [text|sixel] [--page ID]\n"
                         "  tui++themes [text|sixel]\n");
    return 0;
  }

  std::fprintf(stderr, "Interactive tools: tui++demo, tui++themes.\n");
  return 0;
}
