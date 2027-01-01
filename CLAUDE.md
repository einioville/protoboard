# protoboard — working on the code

What it is and how a host uses it: [README.md](README.md). The round, feedback and check
formats: [skills/protoboard/formats.md](skills/protoboard/formats.md); change them together with
`Store.feedback()`, `UiState`, `page.js` (a page's state), `Review.check()` and
`Session::finishCheck()`, which write them, `validate()` and `Session::resolveAnswers()`, which read
`round.json`, `WebProject`, which reads `web.json`, and `ScenarioData`, which reads scenarios' `sources`. What *Another round* and *Build it* promise is said three times:
`SubmitPanel.qml`, the skill's step 5 and the README.

## Layout

```
src/protoboard.{hh,cpp}  the host API: roundDir(), open()
src/session.{hh,cpp}     one round folder: reads round.json and the draft, writes feedback/check files, exits;
                         feeds the host's data sources each scenario's data, the reviewer's own scenario's
                         too, and answers their requests; collects a check's warnings by view
src/sourceadapter.{hh,cpp}  the host's side of a data source (SourceAdapter), and PropertySource
src/scenariodata.{hh,cpp}   scenarios' `sources` resolved: files, the data library, generators, errors
src/convert.{hh,cpp}     a round's plain value as the type a property takes
src/popups.{hh,cpp}      prototypes' popups moved from the window's overlay onto the stage
src/uistate.{hh,cpp}     a prototype's state: every object's properties captured, and put back
src/objecttree.{hh,cpp}  what each object of a prototype is called, its path: the same in a state and in a note
src/elements.{hh,cpp}    the elements of a prototype: what is at a point of the canvas or in a box, and where one is written
src/web.{hh,cpp}         the host API for web pages, and src/webproject.{hh,cpp} a web project: web.json, its
                         sources, its files served; both only in Protoboard::Web (PROTOBOARD_WEB)
web/main.cpp             protoboard-web, the host of a project with no Qt app
src/noteimage.{hh,cpp}   a note's image: a capture's picture with that note painted on it
qml/ReviewWindow.qml     the window: stage column + ReviewSheet; keyboard (ShortcutsHelp.qml lists it); check mode's start
qml/Review.qml           shared state: current prototype/scenario, the reviewer's own scenario, tool, zoom, making
                         and opening a note, submit, check
qml/Store.qml            what the reviewer said: kept, notes per view (pins and drawings), the one on show, undo, draft
qml/ReviewSheet.qml      the right side: Brief, AnswersPanel, the prototypes (PrototypeStrip when low), NotesPanel, SubmitPanel
qml/ScenarioBar.qml      the scenarios (a ScenarioChip each), the reviewer's own apart from them, and DataButton
qml/DataPanel.qml        under the stage: the scenario's values (a DataField each), to change in the reviewer's own,
                         what its sources hold, and data saved for the next round
qml/Stage.qml            one prototype in one scenario at canvas size; keeps each prototype built once shown;
                         zooms and moves it; takes captures and shows the picture of the note on show
qml/WebPage.qml          a prototype that is a web page: loads it with the scenario's data, answers its requests,
                         has it read and restore its state; over DevTools.qml, its DevTools connection
qml/page.js              runs in every page first: `window.protoboard`, and the state of a page
qml/DeviceMarks.qml      the clock, island and home indicator over a page's safe area
qml/AnnotationLayer.qml  the marks of the note on show over a stage, in canvas pixels, the pen, and
                         the element pointed at
skills/protoboard/       the Claude Code skill and formats.md; .claude-plugin/ makes the repo a plugin
example/                 a minimal host and rounds, built when this is the top-level project; PowerHistory
                         and its source show a singleton-backed element fed from .protoboard/data/;
                         web/ is a web project for protoboard-web
```

## Loop

Build the example (`cmake -S . -B build -DCMAKE_PREFIX_PATH=<kit> && cmake --build build`),
then run it with `PROTOBOARD_QML_DIR=$PWD/qml` so QML edits need no rebuild:
`build/example/protoboard_example --protoboard example/round`. To see a change without a
window, the check mode renders every view: add `--protoboard-check` and
`QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi`, then look at `example/round/check/`;
`example/graph-round` and `example/peak-round` exercise the data sources, `example/scene-round`
the notes on a 3D scene that turns itself back, `example/popup-round` popups.
`build/web/protoboard-web --protoboard example/web/round` is the same for pages, when the kit has
Qt WebEngine (`PROTOBOARD_WEB`, on by itself then); build without it too, since most hosts are.
A new QML file goes into `QML_FILES` in `CMakeLists.txt`, a C++ file into `SOURCES`.

On a machine with no display, `xvfb-run -a` goes in front of a check (offscreen takes its GL from one).

## Invariants and traps

- **The QML never imports `Protoboard`.** The window reaches the C++ session only as its
  `session` initial property, so the same files load from the compiled module or, with
  `PROTOBOARD_QML_DIR`, from disk, where an import of the module would bring in a second
  copy of every type under the same names.
- **Never name an id or a property after an `Item` property**: `palette` and `layer` shadowed Qt's own
  (`QQuickItemLayer` ate `layer.polyline()`), and a property `top` keeps the file from loading.
- **Typing does not bump `Store.rev`.** Views rebuild on `rev`, and a rebuilt note row would
  lose the field being typed in; text edits change the note in place and only save the draft.
  Keeping a prototype, or its overall note turning empty or not, bumps `protoRev` instead,
  which no note row binds to.
- **A new note row takes focus one event-loop pass later** (`Qt.callLater`): in
  `Component.onCompleted` the Repeater has not put it in the scene yet, and the focus is lost.
  The request is one-shot (`Store.takeFocus()`), so a row rebuilt later does not take it again.
- **`Stage` reads whether a prototype declares `scenario` once, on load.** A `Binding` whose
  `when` tests the property it writes loops.
- **A note is made on a capture** (`Session::capture()`): the prototype's state, read in the
  press that begins the note, and a picture, the stage's `content` item grabbed with the next
  frame. From then on the picture covers the prototype, which may move on (a timer, an
  animation), so marks are always over what they were drawn over. A note begun while another is
  on show takes that one's capture, since it is its picture the reviewer sees.
- **A note's image is painted from its capture on submit** (`noteimage.cpp`), never grabbed from
  the stage: it needs no view shown again, and what paints there and in `AnnotationLayer` must
  look the same (a pin's badge flips at the edges in `Style.pinBadge()` and `drawPin()`; an element's
  frame and badge are `Style.elementFrame()`, `elementBadge()` and `drawElements()`). Only a
  note whose capture is missing (it failed, or the draft is from before captures) has its view
  shown and captured then.
- **An element is picked from the picture on show**: `Session` keeps what was where in the capture last
  taken (`m_takenElements`), since the prototype under it moves on. A note opened again has just had the
  prototype put back, so what is there now will do, and a web page is always asked what it has now
  (`WebPage.elementsAt()`), which comes after the press.
- **A pick is made when the button is up** (`AnnotationLayer.picking`), since until then it may become a
  drag; its capture is from the press, like any note's. What a box takes is worked out twice, to the
  same rule, and must stay so: `Elements::within()` and `within()` in `page.js`.
- **Only a warning says where an object is written** (`sourceOf()`): one is made with `qmlWarning()` and
  heard from the engine, not printed. A host that listens to `QQmlEngine::warnings` hears it too, so it is
  made as a note is, never while pointing.
- **A capture is written after the stroke** (`Session::keepCapture()`), from memory until then:
  the press only reads the state, since writing would hold up the pen. The picture goes to
  `Session` as an image as soon as it is grabbed (`setPicture()`): before Qt 6.10.1 the grab's
  result is gone once its callback returns.
- **A view stays while a mark is being made** (`Review.marking`): changed from the keyboard in
  the middle of a stroke, it would file the note under the new one.
- **The window's overlay sits with the canvas** (`Popups::fit()`), where the app's window is
  (`Review.appWindow()`: the canvas itself for a page, else a window of a common size with the
  canvas in its middle), so what a prototype takes from it (its size, a place mapped to it) is
  as in the app, whatever the stage does. Two stages share it: it goes to the one with the
  pointer, the keyboard or an opening popup, or whose scenario is being applied
  (`Popups::seat()`). A popup that is placed in the window stays where it was while the overlay
  is with a canvas whose window has another size. A size in a round may be no number: a NaN
  set on an item is a change each time, so nothing that listens to one may set it.
- **Popups do not stay in the overlay** (`popups.cpp`), or they would close on a press in the
  sheet and a modal one would lock the review: each goes into a layer of its `Stage` slot as it
  opens (`aboutToShow`, before Qt places it), and the review's own into one over all. There Qt no
  longer closes them on a press outside, nor keeps input from what a modal one is over: a
  `Behind` item under each does. It takes hover only for a modal one, since whatever takes
  hover, accepted or not, keeps it from its siblings.
- **Qt places every popup, with the app's numbers.** While it does, as a popup opens
  (`aboutToShow` to `visibleChanged`) and in the polish before a frame (`Popups::Cue`, polished
  first), the prototypes are, by a transform, where the app has them in its window, at 100 %
  (`Popups::go()`), and back before anything is drawn or gets the pointer (`comeBack()`). A
  popup Qt moved at any other time is placed again in `Popups::place()`. In between, the layer
  has the review window's coordinates, since Qt computes a popup's `x` and `y` as if its item's
  parent had them, and `Behind::show()` puts the popup's item where the stage has it. One the
  prototype moves then (a drag) is within the overlay's size, but at the stage's place, until
  the next frame: with `margins` on a small page its `x` and `y` may read wrong that long.
- **A drawer goes to the canvas's edges** (`Behind::drawerPlace()`), also of a part, where Qt's
  place for it, at the app window's, is not seen; its parent has the canvas's size.
- **Each prototype has its own canvas size at all times** (`Stage`'s slots), shown or not: a
  scenario is applied before the view changes, and what it opens is placed by it.
- **Prototype code runs while Qt places popups**: handlers of `x` and sizes, a list making its
  rows, each with popups of its own. So nothing of Qt's may be swapped or resized for it. A
  spare overlay for that moment had popups join one and leave the other, and crashed; another
  size of the overlay has every binding on it look again, and a dialog that was dragged jump
  back.
- **A popup must not notice that it is out of the overlay.** The styles' dialogs show their
  title only while the item is a child of `Overlay.overlay`, so its signals are blocked while
  it moves, or their bindings would look again.
- **To check a change of where popups are**, open the same ones in a plain `ApplicationWindow` of
  the canvas's size and compare: a check has them all as there, since it has the window to itself
  (`Stage.bare`), and so has the review but for what goes by `Window.height`.
- **Esc goes to a prototype with an open popup first** (`Popups::escape()`), item by item from
  the one with the keyboard, since a combo box closes its own list. In an open menu or list
  the keys that are typed or step are the prototype's too (`Session.choosing`).
- **The window has no `palette`**: prototypes' controls inherit the window's, and popups only
  that. The review's own tooltips (`Tip`, not the attached `ToolTip`, which the prototypes
  share) and scroll bars set their colours. Its popups at an item say where they are to be
  (`wanted`): Qt's own place for them goes by the overlay, which is with the canvas. For the same
  reason none takes a size from the overlay (`ShortcutsHelp.room`).
- **A check fails on a key of `round.json` it does not know** (`mistakesIn()`): a new key goes there
  too, besides `validate()` and the formats.
- **A web page is its app's whole window** (`Review.appWindow()`), so a check gives it a window of
  its size; the browser's own dialogs (`confirm()`) are popups like any other, in the page's layer.
- **A note field saves whatever differs from the store**, focused or not: with its context menu
  open the field has no focus, and a paste from it must be kept.
- **Restoring a state must leave the prototype able to go on** (`uistate.cpp`): only what differs
  is written, with `QMetaProperty::write()`, which keeps a QML binding, and not at all where a
  bindable property has one (there it would not); Behaviors and Transitions are off meanwhile;
  what follows from the rest (sizes, `visible`) is written last and only if it still differs,
  since a width written once no longer follows the text. `visible` and `enabled` read false
  under a hidden parent and are then neither kept nor written. Finite animations and one-shot
  timers are stopped, or they would carry it off again; none is ever started.
- **An object's path in a state holds from run to run**: ids and types, never a QML type's
  generated number (`_QMLTYPE_12`), so a draft's captures restore in a new process.
- **A view changes only through `Review.select()`**, which closes the note on show, has the
  session feed the new scenario's sources before the ids change, and changes `scenarioId`
  before `protoId`, so a prototype built or a setup loaded by the switch reads that
  scenario's data. The first scenario is fed in `Session`'s constructor, before the window
  loads. Every switch resets every source, then applies.
- **A view is checked once it settles** (`Review.settle`): a frame drawn, then none for
  250 ms, no sooner than the round's or prototype's `settle`, or the longest wait. Not a
  fixed delay: a static view is quick, an animated one waits for its animation.
- **`busy` locks every change to the notes** (drawing, erasing, removing, undo) while their
  images are written.
- **A restored draft is copied into JavaScript objects** (`Store.restore()`): a list inside a
  `QVariantMap` from C++ is a new copy at every read, so a stroke pushed onto it is lost.
- **Scenario `properties` go through a `Binding` per property** (`Stage`), never a plain
  assignment: turning it off when a scenario leaves the property out puts back the
  prototype's own value or binding, so a view does not depend on what was shown before.
  A Binding drops a value it cannot write without a word, so each one is checked first
  against the property's metadata (`Session::checkProperty()`), and the Binding gets the
  value as converted there (a Binding alone would turn "false" into true).
- **Nothing of an earlier review is deleted unless a usable draft says so**: a draft that
  cannot be read or restored goes, with its feedback, into `review-recovered-<n>/` (a move
  that fails partway is undone, and the round does not open); one with notes on ids the
  round no longer has is copied there (all its captures, or nothing) and restored without
  them. `review.lock` keeps a second window off a round that is open, and `check.lock` a
  second check; a process refused either writes nothing. A capture never overwrites another: each
  gets a name no file has. What no note names any more is removed only once `feedback.json` is
  written (`Session::tidy()`).
- **The draft crosses into C++ as JSON text** (`JSON.stringify()`): handing over the object
  converts every stroke point and is several times slower.
- **A closed window does not close at once**: `onClosing` refuses the close, and once the
  reviewer says so `Review.cancel()` writes the notes' images first, then `Session::finish()` exits.
- **A pulled source is answered on the next event-loop pass**, as a backend would; a reply
  inside the component's own `request()` would land before it marks itself loading. A
  request made while that source is being applied is dropped: the apply answers it.
- **A prototype `type` is a constant `sourceComponent`** beside the `source` binding: a
  `sourceComponent` that changed to null after a file loaded would unload it.
- **A round that cannot be opened gets no window**: `open()` has the session say why
  (`Session::refuse()`) and returns false, so the agent, who can mend it, is not kept waiting.
- **Every change to a view's notes calls `Store.remember()` first**: undo puts back the view's
  whole list as it was, sharing the strokes' points, which nothing changes once drawn. Text typed
  in one visit to a field is one step, and so is all one drag of the eraser takes.
- **The round's scenarios never change; the reviewer's values go into one of their own**,
  `custom` (`Review.customId`, `kCustom`), a copy of the one it started `from` with what was
  `adjusted`. `Review.setCustom()` is the one way in, to the session (record sources) and to
  `Review.properties` (the stages' Bindings) at once. Each note on it keeps that data, and opening
  the note sets it before the view changes; changing data closes the note on show, since its
  picture is of other data.
- **`base`, `properties` and `dataKey` in `Review` read `scenarioId` and `custom`, not each other**:
  a switch would else work them out from half of the scenario before, and load a setup twice.
- **Never name a property `on` + a capital** (`onCustom`): QML takes it for a signal handler, and
  it reads as undefined without a word.
- **What a list in the window is built from must not change while it is used**: `DataPanel`'s
  fields come from the round's own values (`Review.base`), not from what `adjust()` changes, and `NotesPanel`
  has a group for every scenario, hidden when empty, not for the one on show; else a click into
  a field would rebuild the field under it.
- **The stage cuts at the canvas** (`content`, and the strokes in `AnnotationLayer`), as captures
  and checks do: the reviewer must not see what the agent cannot.
- **`protoboard-prototype:<id>` is the `objectName` of the item each prototype is in**: by it the
  session tells which prototype a warning is of (one shown earlier takes each scenario's data
  too, out of sight) and whether the keyboard is in one (`takesKeys()`).
- **Only `WebPage.qml` and `DevTools.qml` import Qt WebEngine and WebSockets**, and `Stage` loads the first by
  its file, never by its type: a type is resolved with the file that names it, and the window
  would then not open in a host without them. `session.web` is null there, and a round with pages is refused.
- **Everything a page sees of the review goes through its DevTools** (`WebPage`): the screen it is on,
  the scripts before its own, answers to its requests. `emulate()` and the scripts come before `Page.navigate`, in
  that order, since a page reads both as it starts.
- **A page's state comes after the press** (`Stage.readPage()`): the page is another process. The capture
  is named at once, and `Session::setCaptured()` puts the state into it, written already or not.
- **A page is `loading` from the moment its data changes** (`WebPage.change()`), before it is told of it, or
  a view would settle on the page of the scenario before. A page out of sight waits until it is shown.
- **What a page says is heard only of its latest load** (`WebPage.run`): one that was left goes on talking.
- **The review ends only through `Session`**: `open()` turns off quit-on-last-window-closed, so
  a closed window asks (`EndDialog`), then goes through `Review.cancel()` and still writes
  `feedback.json`. A submit whose `feedback.json` cannot be written stays open and says so; a
  close during a submit turns it into `cancelled`.
- **Round ids are checked in `Session`** (`validate()`): letters, digits, `_` and single `-`,
  so `<prototype>|<scenario>` keys and `<prototype>--<scenario>--<n>.png` names never collide.
