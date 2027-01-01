---
name: protoboard
description: Prototype a UI element as several live variants and have the user review them in protoboard's window (keep, draw on, pin and comment each), then iterate or build the chosen one. Use when the user wants to design, prototype, redesign or change how part of a Qt Quick app's or a web app's UI (for iPhone or desktop) looks or behaves.
---

# Prototype rounds with protoboard

The user reviews UI as **rounds**: you write several prototypes of one element, protoboard
shows them live in the app's own engine (a web app's in a browser engine), the user keeps, draws on, pins, picks parts and comments, and
their answer comes back as files. Formats are in [formats.md](formats.md); read it before
writing your first round.

## 0. Find the host's setup

The project's own notes on protoboard (a project skill or its `CLAUDE.md`) say how to build
the app with protoboard, the command that starts a round, where rounds live, the app's
data sources, and what to do after a build. Follow them over the defaults here. If the
app has no protoboard yet, the integration takes a few lines: [../../README.md](../../README.md),
*Adding protoboard to an app*. Offer it, then continue.

**A web project** has no host of its own: `<app>` in the commands below is `protoboard-web`, built once
from protoboard's checkout ([../../README.md](../../README.md), *Web projects*). Its sources and dev
server are in the project's `.protoboard/web.json`; without one, write it with the user's word on the
dev server's command, and give each API request the element makes a source. Start the dev server
in the background before a check or a review, if it is not running.

Done when you know the build command, the launch command, the rounds folder, and the data
sources the host declares (the adapters its `main.cpp` passes to `protoboard::open()`, or
`web.json`'s `sources`).

## 1. Know the element

Read the element's code and every place it is used. Write down:

- the **canvas**: its size where it lives (in a layout, compute it), what it sits on, and
  whether it is the app's whole window (a page, `"window": true`) or a part of it. For a web
  page, the screen it is made for and what `web` says of it: [formats.md](formats.md#web) has the
  iPhones. When the project does not say which phone, or whether it runs in Safari or from the home
  screen, ask;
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
  changes. `"type": "<Module>.<Component>"` loads it straight from the app's module; for the web,
  `"url": "/path"` is the app's own page, and an HTML file that imports the component shows it alone.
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
- **Web files.** A prototype is an HTML file, with what it loads beside it, built on the app's own
  components, styles and tokens, in the app's framework when there is a dev server (`A.html` that
  loads `./A.tsx`). It asks for its data as the app does and `sources` answer, so write nothing fake into it.
  Its scenarios are also the request that fails, the one still loading (`responses`) and dark mode
  (`colorScheme`). For a phone: `viewport-fit=cover`, `env(safe-area-inset-*)`, targets of 44 px or
  more, and nothing that needs hovering. When a tab or a page matters to a note, keep it in the address or give it to
  `protoboard.state()`, so opening the note brings it back. [formats.md](formats.md#web-pages) has all of it.
- **Ranges.** Beside your scenarios the window has the user's own, Custom, where they try other
  values of a scenario's `properties` and records. Give each number with sensible ends a range ([formats.md](formats.md#ranges)), so it
  is a slider.
- **Brief.** `brief` says what the user asked and what this round tries.
- **Answers.** From round 2 on, `answers` says what became of **every** note of the round
  before, overall notes and the round's note included ([formats.md](formats.md#answers)): one
  line on what changed and which prototypes show it, or why it was not done. The window lists
  them beside the prototypes. Keep each round in `round-<n>/` beside the last, since that is
  where the notes are looked up.

Done when `round.json` names every file it lists, every scenario from step 1 and, from round 2
on, an answer to every note.

## 3. Check every prototype

Run the round in check mode, offscreen (no window on the user's desktop):

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=rhi <app> --protoboard <round> --protoboard-check
```

On a machine with no display at all (CI, SSH, a cloud session) this aborts with exit code 134
and writes no `check.json`: put `xvfb-run -a` in front of it.

It renders every prototype in every scenario into `<round>/check/` and exits 1 if any
failed to load, a scenario's data was bad (each error names the scenario, the source and
the place in the file) or round.json has a key or value protoboard does not know, with the
errors on stdout. Fix what failed. Then look at every render
yourself and judge it as the user will (one caught still loading needs a `settle` on its
prototype): clipped or overlapping text, wrong data, empty
areas, something that does not match its summary, content cut at the canvas edge (the user
sees it cut too: make the canvas larger for a shadow or a badge that sticks out). A view marked
`WARNED` lists what was logged while it was shown, `warnings` in `check.json`: one that names a
round file is a bug too, though the check passes. Fix and check again.

Done when the check exits 0, no view's `warnings` name a round file, no note is reported
without an answer, and you have looked at every image in `check/` and would show each one.

## 4. Present and wait

Start the review in the background so you are woken when it ends:

```bash
<app> --protoboard <round>
```

Tell the user the window is open: the prototypes by letter with what each tries, and the
scenarios. Then end your turn. The window closing is your signal; there is nothing to poll.
When the command exits 1 at once, no window opened: it printed what is wrong with the round.

## 5. Read the answer

On exit, read `<round>/feedback.json` and look at every note's `image`: the drawing
carries meaning the text leaves out (what is circled, where an arrow points), and a drawing
with no text is a note too. A note of kind `element` is on the parts the user picked, one or more:
`elements` names each, with the file and line it is written at (`source`), so those are what the
text is about, all of them alike unless it says otherwise. Without any text, ask what about them. Coordinates are canvas pixels on the image. It shows the
prototype in the state the note was made on, which may differ from note to note; when that
state matters and the image does not tell it (a camera's angle, a scroll position), look it up
in the note's `state` file. A web page's lists its elements with their boxes: find what a pin's `at` is
on there. Notes under the scenario `custom` are on data the user made: that of
the scenario it is `from`, with the `adjusted` values in it.

- `another-round`: write the next round (step 2) with `round` + 1. The window told the user
  what is in it, so hold to that:
  - **Current**, whenever this round had it.
  - **Each kept prototype, in a new version** with its notes done, and variations on it where
    the notes leave a choice open. Say in its `summary` which one it comes from.
  - **Nothing of a prototype that was not kept**: it does not come back. Its notes still count:
    what the user liked or disliked there goes into the new versions.
  - **With nothing kept** (or only Current), all-new prototypes, from what the notes say.
  - **Each of `scenarios`**, the data the user saved: a scenario of its own, the one it is
    `from` with its `adjusted` values in it.

  Answer every note in `answers`. Check, present, read again.
- `build`: put what was kept into the app's real code. Several kept prototypes mean
  "combine these"; when the notes do not say how, ask. Then the project's after-build steps.
- `cancelled` (exit 2): the window was closed. The notes so far are in the file; ask the
  user how to go on.

Exit 1 means there was no review, or its answer could not be saved: a `feedback.json` in the
folder is then an earlier review's. The output says why (round.json does not open, another
window has the round open, the folder cannot be written). Put it right and present again; what
the round's draft holds of the user's notes comes back.

When a note is ambiguous, ask about that note, quoting its number, before building on a guess.
