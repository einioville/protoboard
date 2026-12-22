# protoboard

A review board for UI prototypes in Qt Quick apps, made for working with a coding agent.
The agent writes several prototypes of one UI element; protoboard shows them **live, inside
your own app**, and you keep the ones worth pursuing, draw on them, pin numbered notes and
comment. Your answer goes back to the agent as files, and it makes another round or builds
the one you chose.

![The review window: two prototypes side by side, a note on show, the notes in the sheet on the right](docs/review-window.png)

## How a round goes

1. You ask the agent to design or change part of the UI.
2. It writes a **round**: a `round.json` and one QML file per prototype, plus the element as
   it is today when there is one, and the **scenarios** to show them in (typical, empty,
   long text, error…) with fake data for each: plain values, generated time series, or
   named data from a library shared by every round.
3. It checks the round offscreen: every prototype in every scenario rendered to an image it
   looks at itself, so you never get one that fails to load.
4. It opens the review window and waits. You switch prototypes and scenarios, use each one
   (tap, swipe, watch it move), compare two side by side, and in draw or pin mode mark them
   up. Each drawing and pin becomes a numbered note with its own text, made on the prototype
   as it was at that moment: a turned 3D scene, an open page. The stage shows a note only
   while you make it; click it in the sheet to bring it back, with the prototype in that
   state, and go on from there by using it.
5. **Another round** or **Build it** writes `feedback.json` and an image of every note, closes
   the window, and wakes the agent. Closing the window counts as cancelled; your notes so far
   still reach it, images and all, and reopening the round restores them.

In the window, **PgUp** / **PgDn** step through the prototypes, **Ctrl+PgUp** / **Ctrl+PgDn**
through the scenarios, **1**–**4** pick use, draw, pin and erase, **K** keeps the prototype on
the stage, **C** shows it side by side with another (**Shift+PgUp** / **Shift+PgDn** pick
which), **D** opens the data the scenario feeds, **Enter** finishes a note, **Ctrl+Z** undoes
the last mark of the note on show, and **Tab** reaches Keep and the two ways out.

The file formats are in [skills/protoboard/formats.md](skills/protoboard/formats.md).

## The Claude Code plugin

The repository is a Claude Code plugin whose `protoboard` skill runs the rounds above. Install
it once:

```
/plugin marketplace add einioville/protoboard
/plugin install protoboard@protoboard
```

The skill reads the project's own notes for how to build and start the app, so put a few
lines in the project's `CLAUDE.md` (or a project skill): the build command, the launch command,
where rounds go (a gitignored folder), and how to fake the app's data.

## Adding protoboard to an app

protoboard is a static QML module linked into your app, so prototypes load in your app's own
QML engine with your modules, components and singletons. It needs Qt 6.8 or newer and CMake.

1. Bring the sources in, e.g. as a git submodule, and add them to the build, ideally behind
   an option that is off by default, since a review window loads arbitrary QML files:

   ```cmake
   option(MYAPP_PROTOBOARD "Build in the protoboard review window" OFF)
   if(MYAPP_PROTOBOARD)
       add_subdirectory(tools/protoboard ${CMAKE_CURRENT_BINARY_DIR}/protoboard)
       target_link_libraries(myapp PRIVATE Protoboard::Protoboard)
       target_compile_definitions(myapp PRIVATE MYAPP_PROTOBOARD)
   endif()
   ```

2. In `main.cpp`, import the static plugin and open a review instead of your main window
   when the app is started with `--protoboard <round folder>`:

   ```cpp
   #include <QtQml/QQmlExtensionPlugin>
   #include <protoboard.hh>
   Q_IMPORT_QML_PLUGIN(ProtoboardPlugin)

   // after the engine is set up and your QML types are registered:
   if (const QString round = protoboard::roundDir(app.arguments()); !round.isEmpty()) {
       return protoboard::open(engine, round) ? QGuiApplication::exec() : 1;
   }
   engine.loadFromModule("MyApp", "Main");
   ```

3. In a review run, leave out what fights a desktop review: connections to live data that
   would overwrite the scenarios' fake data, and an on-screen keyboard forced through
   `QT_IM_MODULE` (with no input panel in the review window, Qt Virtual Keyboard opens a
   window of its own and takes the focus from every note field).

### Feeding the app's data

A component that takes its data as properties gets it straight from a scenario. Most read
it from the app instead: a singleton, a model, a history a backend fills. Declare each such
place once as a **data source**, and a round feeds it by name, without ever touching the
format the app takes in:

```cpp
#include <sourceadapter.hh>

// Turns the plain data a round gives into what the app consumes, here the backend's packet.
class GridPhasesSource : public protoboard::SourceAdapter {
public:
    explicit GridPhasesSource(Charging *charging, QObject *parent = nullptr)
        : SourceAdapter("grid-phases", Kind::Series, /*pulled=*/true, parent), m_charging(charging) {
        // The graph asks for its history as it is shown; protoboard answers with apply().
        connect(charging, &Charging::historyRequested, this, &SourceAdapter::requested);
    }
    QString apply(const QVariant &series) override {   // [{label, points: [[ms, value], …]}, …]
        m_charging->onHistoryReply(encodeHistoryPacket(series.toList()));
        return {};                                     // or why the data was refused
    }
    void reset() override { m_charging->clearHistory(); }   // the app with no data yet
private:
    Charging *m_charging;
};

// in main.cpp's review branch, with the singleton instances the app's QML sees:
auto *charging = engine.singletonInstance<Charging *>("Tesla", "Charging");
auto *car = engine.singletonInstance<Car *>("Tesla", "Car");
return protoboard::open(engine, round, {
    new GridPhasesSource(charging, &engine),
    new protoboard::PropertySource("car", car, &engine),   // a record written into properties
}) ? QGuiApplication::exec() : 1;
```

The kinds are `series` (time–value channels), `record` (fields) and `list` (rows).
`PropertySource` is the whole adapter for an object with writable properties. A round's
scenarios then say only what to show:

```json
"sources": {
    "grid-phases": { "$use": "evening-load" },
    "car": { "Gear": "P", "BatteryLevel": 72 }
}
```

with `evening-load` written once in the project's data library, `.protoboard/data/`, and
series generated from a line each (noise, steps, ramps, spikes, on/off cycles) at times
relative to now. [formats.md](skills/protoboard/formats.md#data-sources) has it all; note the
sources in the project's `CLAUDE.md` so the agent knows them.

[example/](example/) is a complete host with rounds to try: `round` feeds a tile through
its properties; `graph-round` and `peak-round` show two elements reading one singleton,
`PowerHistory`, fed through its source from the shared library in `example/.protoboard/data/`;
`scene-round` is a 3D scene to turn and draw on (it needs Qt Quick 3D in the kit);
`popup-round` a row with a menu, a list and a dialog to open and draw on:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt kit>   # builds the example when top-level
cmake --build build
build/example/protoboard_example --protoboard example/round
build/example/protoboard_example --protoboard example/graph-round
```

**Checking a round** without a window: `--protoboard-check` renders every prototype in every
scenario into `<round>/check/`, each once it has stopped changing, and exits non-zero if
round.json is malformed or has a misspelled key, one failed to load, or a scenario's data,
setup or properties were bad. Run it offscreen
on the GPU renderer, or shader effects drop out:
`QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi <app> --protoboard <round> --protoboard-check`.

## Working on protoboard

`PROTOBOARD_QML_DIR=<checkout>/qml` makes a host load the review window from that folder
instead of its compiled copy, so edits to the window's QML show on the next start with no
rebuild. [CLAUDE.md](CLAUDE.md) has the code's layout and its traps.

## Licence

MIT, see [LICENSE](LICENSE).
