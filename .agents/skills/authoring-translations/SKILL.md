---
name: authoring-translations
description: Maintain the translation bundles the tui++ look-and-feel uses for the texts it draws - widget labels, menu rows and the locale switch - in Messages. Use whenever a translatable label is added, renamed or removed, when a bundle or properties file is edited, when a widget's text is data rather than a phrase and must opt out, when the fallback chain or a live locale switch changes, and when a README or demo comment describes the translation behavior.
---

# Maintaining translations

The toolkit translates the texts **it draws**, at the moment it measures and paints them. The translation
lives in the look-and-feel, not in the components: a component's own text (what a program sets and reads
back through `get_text`) is never changed. `Messages` (declared in `tui++/Inc/tui++/Messages.h`) owns the
bundles; `laf::displayed_text` (`tui++/Src/lookandfeel/Translations.cpp`) performs the lookup for the
look-and-feel paints.

## What is translated

| Text | Translated | Where |
| --- | --- | --- |
| button/toggle/check/radio label | yes | `ButtonUI`, `ToggleButtonUI` |
| menu bar, menu, menu item label | yes | `MenuBarUI`, `MenuUI`, `MenuItemUI` |
| switch text | yes | `SwitchUI` |
| table column header | yes | `Table::get_column_title` (`TableUI`, and sixel through it) |
| window/dialog title | no - program data | the program sets it |
| text field / text area content | no - program data | never touched |
| a program's own headings and status lines | no, unless the program looks them up | `Messages::get` by hand |

A widget whose text is data rather than a phrase opts out through the ordinary client property:

```cpp
button->set_client_property(Messages::TRANSLATABLE_PROPERTY, false);
```

The widget keeps its own text, and the look-and-feel paints it verbatim. This is the only switch; do not
add a translation API to `Component` or a second lookup path to a UI class.

## The key is the program's own text

The key of every lookup is the phrase the program wrote - `"Open"`, `"File"`, `"Word wrap"` - so a program
that installs no bundle behaves exactly as the strings it wrote, and a partial bundle leaves the rest in
the program's language. A key no bundle carries shows as itself.

- **Renaming a label renames the key.** Change the program's text and every bundle entry for that phrase
  in the same change; a stale entry is silently unused, a missing one silently falls back.
- **Keep keys stable while they live.** A bundle is a catalog of phrases, not of widget identities; two
  buttons with the same label share one entry on purpose.
- **Do not translate a key by changing it.** The translation is the value; the key stays the original
  phrase.
- **A translation may equal the key on purpose.** `Messages::has` answers whether a bundle carries it;
  `get` cannot, because a missing key and an identity translation both return the key.

## The fallback chain

A lookup searches, in order:

1. the current locale exactly (`Messages::set_locale`),
2. the language subtag of the current locale (`de_AT` -> `de`; `-` is accepted for `_`),
3. the default locale (`Messages::set_default_locale`), then its language subtag,
4. the base bundle `""`,
5. the key itself.

`set_locale` drops the layouts of the live windows and repaints them, so texts and the sizes they measure
follow at once, and an open popup is placed again under its component. A locale switch is therefore a
layout-changing operation, not a paint-only one; a widget whose preferred size depends on its text is
re-measured.

## Installing bundles

Two ways, both on `Messages`:

```cpp
Messages::put("de", "Open", "Öffnen");      // one translation
Messages::load("es", "messages_es.properties"); // a translator's file
```

The properties format is one `key=value` per line (`:` also separates), `#` and `!` start a comment, blank
lines are skipped, keys and values are trimmed, and the escapes `\n`, `\t`, `\r`, `\\`, `\=`, `\:`, `\#`
stand for themselves. The file is read as UTF-8. A line without a separator is a key with an empty
translation. `load` returns false when the file cannot be read and leaves the bundles as they were; the
translations of a file that is read replace the locale's entries for the same keys.

`tui++demo` installs its four non-English bundles (`de`, `fr`, `ru`, `zh`) with `put()` at startup;
English is the keys themselves, so the base bundle `""` stays empty. The Language menu then calls
`Messages::set_locale`. Use the `text-style` page as the worked example - it shows the menu bar, the
controls, the standard text menu and the dialog contents translated from one table.

## When a label is added, changed or removed

1. Edit the program's text where the widget is built; that string becomes the key.
2. Add or update the entry in every bundle that should translate it. A locale with no entry falls back -
   that is allowed, but say so if the English is shipping on purpose.
3. If the text is data rather than a phrase, set `TRANSLATABLE_PROPERTY` to false instead of adding a
   bundle entry.
4. Run the regression pack; `tui++tests/Src/test_Widgets.cpp` covers `put`, `load`, `get`, `has`, `size`,
   `clear`, the locale and default-locale chain, the subtag fallback and the opt-out property.
5. Run `tui++demo --page text-style` and switch through every language in the Language menu: the label, its
   measured size and the popup placement must follow (see `running-demos`).

## Verify

```sh
./build.sh
cmake --build build --target tui++tests_regression
build/tui++demo/tui++demo.exe text --page text-style
```

- `test_Widgets.cpp` is the automated check; it restores every locale and bundle it touches, so it leaves
  the global state clean.
- On the sixel backend the translated text is measured and drawn by the pixel UI; check one longer
  translation (German or Russian) there for clipping, because the text width differs from English.
- A translation change must not alter what `get_text()` returns. If it does, a lookup has leaked into the
  component instead of staying in the look-and-feel.
