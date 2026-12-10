# protoboard — working on the code

What it is and how a host uses it: [README.md](README.md). The round, feedback and check
formats: [skills/protoboard/formats.md](skills/protoboard/formats.md); change them together with
`Store.feedback()`, `Review.check()` and `Session::finishCheck()`, which write them.

## Layout

```
src/protoboard.{hh,cpp}  the host API: roundDir(), open()
src/session.{hh,cpp}     one round folder: reads round.json and the draft, writes feedback/check files, exits
qml/ReviewWindow.qml     the window: stage column + ReviewSheet; keyboard; check mode's start
qml/Review.qml           shared state: current prototype/scenario, tool, snapshots on leaving a view, submit, check
qml/Store.qml            what the reviewer said: kept, notes per view (pins and drawings), draft save/restore
qml/Stage.qml            one prototype in one scenario at canvas size; keeps each prototype built once shown
qml/AnnotationLayer.qml  strokes, pins and their numbered badges over a stage, in canvas pixels
skills/protoboard/       the Claude Code skill and formats.md; .claude-plugin/ makes the repo a plugin
example/                 a minimal host and a round, built when this is the top-level project
```

## Loop

Build the example (`cmake -S . -B build -DCMAKE_PREFIX_PATH=<kit> && cmake --build build`),
then run it with `PROTOBOARD_QML_DIR=$PWD/qml` so QML edits need no rebuild:
`build/example/protoboard_example --protoboard example/round`. To see a change without a
window, the check mode renders every view: add `--protoboard-check` and
`QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi`, then look at `example/round/check/`.
A new QML file goes into `QML_FILES` in `CMakeLists.txt`.

## Invariants and traps

- **The QML never imports `Protoboard`.** The window reaches the C++ session only as its
  `session` initial property, so the same files load from the compiled module or, with
  `PROTOBOARD_QML_DIR`, from disk, where an import of the module would bring in a second
  copy of every type under the same names.
- **Never name an id after an `Item` property**: `palette` and `layer` shadowed Qt's own
  (`QQuickItemLayer` ate `layer.polyline()`).
- **Typing does not bump `Store.rev`.** Views rebuild on `rev`, and a rebuilt note row would
  lose the field being typed in; text edits change the note in place and only save the draft.
- **A new note row takes focus one event-loop pass later** (`Qt.callLater`): in
  `Component.onCompleted` the Repeater has not put it in the scene yet, and the focus is lost.
- **`Stage` reads whether a prototype declares `scenario` once, on load.** A `Binding` whose
  `when` tests the property it writes loops.
- **A snapshot is the stage's `frame` item grabbed**, which renders at canvas size whatever
  the stage's scale, with the notes on it. A view is snapshotted when left with changed notes,
  and on submit every view still changed since its last snapshot is shown and grabbed in turn.
- **The review ends only through `Session`**: `open()` turns off quit-on-last-window-closed, so
  a closed window goes through `Review.cancel()` and still writes `feedback.json`.
