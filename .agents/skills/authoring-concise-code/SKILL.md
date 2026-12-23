---
name: authoring-concise-code
description: Write and refactor C++ in the tui tree concisely - one type instead of two, one function instead of an overload pair, one representation per fact, no converter, proxy or adapter. Load before a change adds a conversion helper, a second overload or near-duplicate function, a proxy class, a casting re-slice or a mirrored field; when the user asks for concise, reduced or simplified code; for any comment-only change, including translation or reflow, because the Comments checklist is part of the gate; when a change invalidates a statement in a README or doc; before adding a callback, listener, observer or notification hook; when deciding where a behaviour, painting or state belongs; when adding a component type or a themed sub-part, because its theme defaults, theme-file blocks and loading tests belong to the same change; and before reporting any change finished, because the checklist is the gate.
---

# Concise code in tui

## When this applies

| Change touches | Apply |
| --- | --- |
| any C++ change in this tree, before it is reported finished | the checklist at the end - every change, refactor or not |
| the shape of a type, function, branch, field or virtual | rules 1-10, 15 and 16 |
| a new callback, listener, observer or notification | rule 15 |
| a design decision about where painting, behaviour or state lives | rule 16 |
| a new component type or a themed sub-part | rule 17 |
| a check or a test | rule 9 and `building-and-testing` |
| a condition, predicate or preprocessor test | rule 18 |
| a comment written or deleted | rules 11-13 |
| a text and sixel variation | rule 14 |
| a `log_*_ln` call, an `operator<<`, or a line's wording | *Log lines* |
| a README or doc statement | *Documents follow the final code* |

The rules hold for every project in the tree, not only `tui++`; the examples come mostly from the library.

## What "concise" means here

Fewer *concepts*, not shorter functions and not fewer comments. The reductions this project makes delete
mechanisms: a second type, a converter, a proxy class, a duplicated field, a restated predicate, an
unreachable check. A change is concise when the reader has one thing to hold in their head where there
used to be two.

Comments are the opposite of fat: every deleted mechanism leaves a comment - or a `static_assert` -
behind that says what enforces the invariant now.

## Rules

1. **One type extends the other; never convert between them.** A widget hierarchy that already carries the
   state should be narrowed, inherited or parameterized, not copied into a second type that a helper
   converts. Before writing a converter, ask whether the two types should be one.

2. **Narrow the parameter to the fields the function reads.** A paint, layout or event helper takes the
   smallest type that carries what it uses (`Graphics &`, `Rectangle`, `Insets`, `Dimension`), so callers
   pass without a wrapper.

3. **Reuse the predicate instead of restating it.** Before writing a condition, grep for the function that
   already answers it (`is_visible`, `is_enabled`, `is_selected`, `contains`). A second spelling of the
   same test drifts when one of them changes.

4. **A convenience overload is one line forwarding to the one path, never a second body.** A named form
   that differs only in a default value forwards to the full function.

5. **Delete checks the type has made unreachable.** Re-read the guards whenever a representation changes:
   a null pointer that cannot exist, an empty collection the type now guarantees non-empty, a bounds check
   the owner already made.

6. **One representation per fact.** A field, flag or container that mirrors another is the smell. If the
   layout already knows the size, do not cache it beside it; if the model carries the selection, do not
   mirror it in the view.

7. **Named accessors beat proxy types.** An accessor that returns the value the caller wants
   (`line_height()`, `get_text()`, `size()`) is clearer than an `operator[]` returning a proxy with an
   implicit conversion. Keep the packed representation inside the header that owns it.

8. **Ownership follows the data.** A callback must not read a container the enclosing loop keeps
   rewriting. Hand the callback the data it needs, by value or by a stable reference, and replace the
   container rather than clear-and-refill it if another reader is alive.

9. **A check the compiler can make is a `static_assert`, not a runtime test.** Layouts, packing,
   encoded lengths, value semantics and predicates belong in a namespace-scope `static_assert`: the build
   is the run, no fixture is needed, and `-DNDEBUG` cannot skip it. A runtime `assert` is a test's tool:
   put it in `tui++tests/Src/test_*.cpp`, not in library code. An invariant only the runtime can see is a
   comment where the value is established. Build values in `constexpr` lambdas, name the `constexpr bool`
   after the fact it checks, and use `std::bit_cast` rather than `memcpy` for bytes.

10. **Two bodies that differ only in a value are one body taking the value.** A color, limit, channel,
    index, literal or option goes into the one path; each named form stays a one-line forward (rule 4).
    Diff the second body against the first before writing it.

11. **A comment is about the code as it is, and only where the code does not say it.** Say what the line
    is for, which case it implements, why these arguments. No change log, no narration of the call, and
    nothing the enclosing class already says. A deletion leaves one line on what enforces the invariant
    now, not a paragraph on what the old mechanism cost; a comment pointing at a removed member or call is
    detached. Comment a group of fields once.

12. **A comment names what its own project knows.** A "see X" points inside the file's own project, at a
    neighbour the file already leans on: a `tui++` header may name another `tui++` type, a test the header
    it drives, a demo the API it exercises. A library header never names a demo or a test.

13. **A comment with more than one fact is written as a list.** Lead with the one-sentence contract; then
    one short `//   - ` line per case, component or figure - what a function decides between, why a branch
    is taken, the fields a group carries. Separate the contract and each group with a bare `//` line, and
    wrap the list at about 80 columns. This is the one shape where a comment may be longer than prose;
    rule 11 still governs each line.

14. **A text/sixel variation belongs to the implementation, not the caller.** The backend is chosen once
    in `Screen`/`Graphics`; a caller paints through the same virtual interface on both. An
    `if (sixel)` at a call site copies the variant into every caller, lets the tests exercise one path and
    the other backend ship broken. If a backend needs different behavior, override in the look-and-feel or
    screen class (`lookandfeel/text/`, `lookandfeel/sixel/`, `terminal/text/`, `terminal/sixel/`) and keep
    the calling code one path.

15. **A new callback, listener, observer or notification needs explicit confirmation.** GUI behaviour
    is driven by the events components already dispatch (`ChangeEvent`, `ActionEvent`, `ItemEvent`,
    `KeyEvent`, ...) and by the look-and-feel's `ComponentUI` delegate. Before adding a `std::function`
    slot, a bespoke observer interface or a new notification, show what the existing events and the
    L&F hook carry. Introduce a new concept only when no existing event carries the fact, and say why;
    put it where the fact lives (the component's event source, or its UI delegate), not on an unrelated
    container such as `Scrollable`.

16. **All look and feel belongs to the `laf::ComponentUI` delegate; design in Swing's shape,
    adapted to tui++.** Visuals (theme defaults, `paint`) and interactions (mouse/key handlers,
    drag/toggle/focus behaviour and their listeners or observers, like Swing's
    `BasicSplitPaneUI.Handler`) are owned by the UI delegate: `install_ui` installs the defaults,
    key bindings (`InputMap`/`ActionMap`) and listeners, and `uninstall_ui` detaches them. A UI never
    calls another component's UI event handler (`editor_ui->key_pressed(e)`): input reaches a
    component through the framework's dispatch - focus ownership, a component or window listener,
    or its input maps - and a UI's own handlers are called only by its own forwarder/observer. A
    listener installed on a component or its model forwards through the weakly held component
    (`ComponentUI::forward_to_ui`), never a raw `this`: an event snapshot taken before a live UI
    reinstall must reach the current delegate, not a destroyed one. The component keeps its state,
    model and layout, not its interaction handlers: a pane-click focus rule or a divider drag lives
    in `SplitPaneUI`, not `SplitPane`. Behaviour another component needs notification of is
    attached through the component's event listeners (`add_listener`/`remove_listener`,
    `ChangeListener`), not a new virtual on an unrelated interface; a model (`*Model`) owns shared
    state and fires `ChangeEvent`; `Viewport` is the viewport-change source (Swing's `JViewport`);
    `ScrollPane`/`ScrollBar` keep their Swing responsibilities, `AbstractButton`'s model and action
    listeners mirror Swing's `AbstractButton.Handler`, and `List`/`Table`/`Tree` keep their model
    and selection listeners on the component. An extension module whose UI type core `LookAndFeel`
    cannot name constructs it in `create_ui()` (e.g. `WindowedGraphViewUI`). Theme values go through
    `LookAndFeel`/`Theme` and per-component client properties; a window listener follows
    displayability through `attach_to_window`/`detach_from_window` called from
    `add_notify`/`remove_notify`.

17. **A new component carries its theme, the way it carries its look.** A component is not finished
    when it paints. In the same change:
    - give every key it reads a built-in default in `TextTheme::init_component_defaults()` (the sixel
      theme overrides pixel values), so a bare theme works without a file;
    - add the block to every theme file, `.tui/laf/{text,sixel}/{light,dark}.tui`, with a nested block
      for each sub-part the component owns (`ComboBox { Popup { ... } }`);
    - have its `ComponentUI` install the values (`install_colors`, `install_border`,
      `LookAndFeel::install`) and read them through `LookAndFeel`/`Theme`, never from a hardcoded color;
    - extend `test_Theme` to load the example file and check the keys.
    A component with no face of its own says why in the answer instead of adding empty keys.

18. **Spell logical operators as words.** `and`, `or` and `not` are C++ keywords and read as prose;
    `&&` stays reserved for types (`T&&`, forwarding references), and `!=` is the only `!` spelling
    in a comparison. Conditions, constraints, `static_assert`s and preprocessor tests alike say
    `not defined(...)` and `a and b`; never `!`, `&&` or `||` for logic.

## Log lines

The `log_*_ln` macros are diagnostic, not the program's output: an `event_log`, `focus_log` or
`platform_log` that a demo enables with `--log-events`. Keep their wording when a refactor is not about the
log, because someone's reproduction notes may quote it.

- **Do not rewrite a line gratuitously.** Word order, punctuation and the numbers are the record of what
  was dispatched, painted or resized.
- **A gate moved past a log call is a log change**: the cases it drops stop being logged. Say in the answer
  what stops being written and what still is.
- **Warn before removing a log line with its code.** Name the lines that stop being written and what a
  reader loses; the user decides.
- **A new line joins its neighbours' voice**: the component's `to_string()`, the event's name, the
  millisecond timing already carried by the macro.

## Documents follow the final code

A README or `doc/*.md` describes the code as it is, so it is edited once the code is final. While a change
is researched, written, built and tested the design still moves; a doc edited then records a shape the
build may replace, and the file is read and rewritten twice.

- **Do not edit a document during the work.** Note each target the change invalidates - file, section,
  what it says now - in the answer, and leave the file untouched.
- **Update the documents from the final code, before any commit, on explicit approval.** When the code is
  final and tested, state which documents and sections the change invalidates and what each must say, then
  wait for the user's approval. Edit them against the final code; the doc edit belongs to the same change
  and is made before the commit, never as a follow-up.

## Checklist before finishing a change

Shape:

- Can the two types be one (inherit or narrow) instead of converting (rule 1)?
- Can the two overloads be one by narrowing the parameter (rule 2), with any convenience form a one-line
  forward (rule 4)?
- Is any field, flag or container a second copy of a fact that lives elsewhere (rule 6)?
- Is any check unreachable now that the type cannot express the bad state (rule 5)?
- Does every callback and lambda own what it reads (rule 8)?
- Does the change add a callback, listener, observer or notification where an existing component event
  or the L&F delegate carries the fact (rule 15)?
- Do the component's visuals and interactions both live in its `ComponentUI` delegate - theme
  defaults, painting, mouse/key handlers, drag/toggle/focus observers - with the component keeping
  only state, model and layout (rule 16)?
- Does any UI call another component's UI handler directly or bypass focus/listener/input-map
  dispatch (rule 16)?
- Does a new component have its built-in theme defaults, a block in every theme file, a UI that
  installs those values, and a `test_Theme` check (rule 17)?
- Did each deletion leave a comment or `static_assert` where the code used to enforce it (rule 11)?
- Did I state the cost where it matters - public header change, layout pass, extra repaint, terminal bytes?

Style:

- Are logical operators spelled `and`, `or`, `not`, with `&&` left to types and `!=` untouched
  (rule 18)?

Checks and tests:

- Is the check constant-evaluable? Prefer a namespace-scope `static_assert` over a runtime test (rule 9).
  No runtime `assert` outside `tui++tests`.
- Was the covering test extended in `tui++tests/Src/test_*.cpp` and wired into `main.cpp`
  (`building-and-testing`)?

Comments:

- Does every comment describe the code as it is (rule 11) - what the line is for, which case, why these
  arguments - with nothing about how it was before and nothing the name already says?
- Does every "see X" point inside the file's own project (rule 12)? Backstop:
  `grep -nE '\bsee [A-Za-z_]'` over every file the change touches.
- Does a comment with more than one fact read as bullets under one contract line (rule 13)?

Backends and documents:

- Does a text/sixel variation sit inside the screen or look-and-feel class, with the caller one path
  (rule 14)?
- Does the change invalidate a README or doc statement? Name each file, section and what it must say in
  the answer, and leave the file untouched until the code is final (*Documents follow the final code*).
