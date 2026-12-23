---
name: protoboard
description: Prototype a UI element as several live variants and have the user review them in protoboard's window (keep, draw on, pin and comment each), then iterate or build the chosen one. Use when the user wants to design, prototype, redesign or change how part of a Qt Quick app's UI looks or behaves.
---

# Prototype rounds with protoboard

The user reviews UI as **rounds**: you write several prototypes of one element, protoboard
shows them live in the app's own engine, the user keeps, draws on, pins and comments, and
their answer comes back as files. Formats are in [formats.md](formats.md); read it before
writing your first round.

## 0. Find the host's setup

The project's own notes on protoboard (a project skill or its `CLAUDE.md`) say how to build
the app with protoboard, the command that starts a round, where rounds live, the app's
data sources, and what to do after a build. Follow them over the defaults here. If the
app has no protoboard yet, the integration takes a few lines: [../../README.md](../../README.md),
*Adding protoboard to an app*. Offer it, then continue.

Done when you know the build command, the launch command, the rounds folder, and the data
sources the host declares (the adapters its `main.cpp` passes to `protoboard::open()`).

## 1. Know the element

Read the element's code and every place it is used. Write down:

- the **canvas**: its size where it lives (in a layout, compute it), what it sits on, and
  whether it is the app's whole window (a page, `"window": true`) or a part of it;
- the **data** it shows and where that comes from (properties, singletons, models). For
  data from singletons or models, find the **source** the host declares for each. When
  one is missing, add its adapter to the host once, in C++ (README: *Feeding the app's
  data*), and add it to the project's notes; never rebuild the app's data format inside
  a round;
- the **scenarios** that matter: typical, empty or missing data, extremes (long text, big and
  small numbers), and its distinct states (loading, error, charging, playing, a menu open…).

Done when each of the three is written down with numbers and names, not guesses.

## 2. Write the round

One folder per round: `<rounds>/<element-slug>/round-<n>/`, so earlier feedback stays readable.

- **Current.** When the element exists, the first prototype is the element as the app uses
  it (`"baseline": true`), built from the real component, not a copy, so it shows what
  changes. `"type": "<Module>.<Component>"` loads it straight from the app's module.
- **Prototypes.** Each one makes a different design choice (layout, emphasis, density,
  interaction), not a tweak of another. Three to five in a first round; two or three when
  the brief is narrow; in later rounds, variations on what was kept. Name each by its
  choice and give it a one-line `summary` that says what it tries.
- **Scenarios.** Every scenario from step 1, with data in [formats.md](formats.md#data-sources):
  `sources` for the host's data sources, `properties` for what the element takes as
  properties (every prototype declares the same ones as the current version, which then
  needs no wrapper file; a `required` one still needs a wrapper), `data` for a prototype's
  `property var scenario`, and a `setup` file only for what none of these covers. Before writing data, look in the data
  library (`.protoboard/data/`) and use an entry that fits by name (`{"$use": "…"}`, with
  `set` or `add` for an edge case). Write new data with generators, not long point lists,
  and put any that another round or element could use into the library, named for what it
  shows.
- **Files.** A prototype is plain QML importing the app's modules. New parts go in the
  round folder beside it, named in PascalCase, and are used by name.
- **Brief.** `brief` says what the user asked and, from round 2 on, what changed in answer
  to which note.

Done when `round.json` names every file it lists and every scenario from step 1.

## 3. Check every prototype

Run the round in check mode, offscreen (no window on the user's desktop):

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi <app> --protoboard <round> --protoboard-check
```

It renders every prototype in every scenario into `<round>/check/` and exits 1 if any
failed to load, a scenario's data was bad (each error names the scenario, the source and
the place in the file) or round.json has a key or value protoboard does not know, with the
errors on stdout. Fix what failed. Then look at every render
yourself and judge it as the user will (one caught still loading needs a `settle` on its
prototype): clipped or overlapping text, wrong data, empty
areas, something that does not match its summary. QML's warnings, on stderr, that name a
round file are bugs too. Fix and check again.

Done when the check exits 0, no warning names a round file, and you have looked at every
image in `check/` and would show each one.

## 4. Present and wait

Start the review in the background so you are woken when it ends:

```bash
<app> --protoboard <round>
```

Tell the user the window is open: the prototypes by letter with what each tries, and the
scenarios. Then end your turn. The window closing is your signal; there is nothing to poll.

## 5. Read the answer

On exit, read `<round>/feedback.json` and look at every note's `image`: the drawing
carries meaning the text leaves out (what is circled, where an arrow points), and a drawing
with no text is a note too. Coordinates are canvas pixels on that image. It shows the
prototype in the state the note was made on, which may differ from note to note; when that
state matters and the image does not tell it (a camera's angle, a scroll position), look it up
in the note's `state` file.

- `another-round`: what was kept is the direction, the notes are the changes. Write the
  next round (step 2) with `round` + 1, carrying the Current baseline, and say in `brief`
  how each note was answered. Check, present, read again.
- `build`: put what was kept into the app's real code. Several kept prototypes mean
  "combine these"; when the notes do not say how, ask. Then the project's after-build steps.
- `cancelled` (exit 2): the window was closed. The notes so far are in the file; ask the
  user how to go on.

Exit 1 means there was no review, or its answer could not be saved: a `feedback.json` in the
folder is then an earlier review's. The output says why (round.json does not open, another
window has the round open, the folder cannot be written). Put it right and present again; what
the round's draft holds of the user's notes comes back.

When a note is ambiguous, ask about that note, quoting its number, before building on a guess.
