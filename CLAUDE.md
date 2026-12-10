# protoboard — working on the code

What it is and how a host uses it: [README.md](README.md). The round, feedback and check
formats: [skills/protoboard/formats.md](skills/protoboard/formats.md); change them together with
`Store.feedback()`, `Review.check()` and `Session::finishCheck()`, which write them, and
`ScenarioData`, which reads scenarios' `sources`.

## Layout

```
src/protoboard.{hh,cpp}  the host API: roundDir(), open()
src/session.{hh,cpp}     one round folder: reads round.json and the draft, writes feedback/check files, exits;
                         feeds the host's data sources each scenario's data and answers their requests
src/sourceadapter.{hh,cpp}  the host's side of a data source (SourceAdapter), and PropertySource
src/scenariodata.{hh,cpp}   scenarios' `sources` resolved: files, the data library, generators, errors
qml/ReviewWindow.qml     the window: stage column + ReviewSheet; keyboard; check mode's start
qml/Review.qml           shared state: current prototype/scenario, tool, snapshots on leaving a view, submit, check
qml/Store.qml            what the reviewer said: kept, notes per view (pins and drawings), draft save/restore
qml/SourcesButton.qml    the Data chip after the scenarios: what the scenario on show feeds the host
qml/Stage.qml            one prototype in one scenario at canvas size; keeps each prototype built once shown
qml/AnnotationLayer.qml  strokes, pins and their numbered badges over a stage, in canvas pixels
skills/protoboard/       the Claude Code skill and formats.md; .claude-plugin/ makes the repo a plugin
example/                 a minimal host and rounds, built when this is the top-level project; PowerHistory
                         and its source show a singleton-backed element fed from .protoboard/data/
```

## Loop

Build the example (`cmake -S . -B build -DCMAKE_PREFIX_PATH=<kit> && cmake --build build`),
then run it with `PROTOBOARD_QML_DIR=$PWD/qml` so QML edits need no rebuild:
`build/example/protoboard_example --protoboard example/round`. To see a change without a
window, the check mode renders every view: add `--protoboard-check` and
`QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi`, then look at `example/round/check/`;
`example/graph-round` and `example/peak-round` exercise the data sources.
A new QML file goes into `QML_FILES` in `CMakeLists.txt`, a C++ file into `SOURCES`.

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
- **A view changes only through `Review.select()`**, which has the session feed the new
  scenario's sources before the ids change, so a prototype built or a setup loaded by the
  switch reads that scenario's data. The first scenario is fed in `Session`'s constructor,
  before the window loads. Every switch resets every source, then applies.
- **A pulled source is answered on the next event-loop pass**, as a backend would; a reply
  inside the component's own `request()` would land before it marks itself loading. A
  request made while that source is being applied is dropped: the apply answers it.
- **A prototype `type` is a constant `sourceComponent`** beside the `source` binding: a
  `sourceComponent` that changed to null after a file loaded would unload it.
- **The review ends only through `Session`**: `open()` turns off quit-on-last-window-closed, so
  a closed window goes through `Review.cancel()` and still writes `feedback.json`.
