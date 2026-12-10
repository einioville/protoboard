# protoboard

A review board for UI prototypes in Qt Quick apps, made for working with a coding agent.
The agent writes several prototypes of one UI element; protoboard shows them **live, inside
your own app**, and you keep the ones worth pursuing, draw on them, pin numbered notes and
comment. Your answer goes back to the agent as files, and it makes another round or builds
the one you chose.

![The review window: two prototypes side by side, notes in the sheet on the right](docs/review-window.png)

## How a round goes

1. You ask the agent to design or change part of the UI.
2. It writes a **round**: a `round.json` and one QML file per prototype, plus the element as
   it is today when there is one, and the **scenarios** to show them in (typical, empty,
   long text, error…) with fake data for each.
3. It checks the round offscreen: every prototype in every scenario rendered to an image it
   looks at itself, so you never get one that fails to load.
4. It opens the review window and waits. You switch prototypes and scenarios, use each one
   (tap, swipe, watch it move), compare two side by side, and in draw or pin mode mark them
   up. Each drawing and pin becomes a numbered note with its own text.
5. **Another round** or **Build it** writes `feedback.json` and a snapshot of every marked-up
   view, closes the window, and wakes the agent. Closing the window counts as cancelled; your
   notes so far still reach it, and reopening the round restores them.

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

[example/](example/) is a complete host in about twenty lines with a round to try:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=<Qt kit>   # builds the example when top-level
cmake --build build
build/example/protoboard_example --protoboard example/round
```

**Checking a round** without a window: `--protoboard-check` renders every prototype in every
scenario into `<round>/check/` and exits non-zero if one failed to load. Run it offscreen
on the GPU renderer, or shader effects drop out:
`QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi <app> --protoboard <round> --protoboard-check`.

## Working on protoboard

`PROTOBOARD_QML_DIR=<checkout>/qml` makes a host load the review window from that folder
instead of its compiled copy, so edits to the window's QML show on the next start with no
rebuild. [CLAUDE.md](CLAUDE.md) has the code's layout and its traps.

## Licence

MIT, see [LICENSE](LICENSE).
