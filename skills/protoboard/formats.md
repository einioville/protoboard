# protoboard file formats

A **round** is one folder: the agent writes `round.json` and the QML files it names;
protoboard writes back into the same folder. Paths in `round.json` are relative to it.

```
<round>/
  round.json            the round (agent)
  current.qml, A.qml …  prototypes (agent); for the web, A.html … and what they load
  data/<name>.json      data entries only this round uses, if any (agent)
  scenarios/…           scenario setup files, if any (agent)
  review-draft.json     the reviewer's work so far, restored on reopening (protoboard)
  review-recovered-<n>/ a draft that could not be used, moved aside with the feedback.json,
                        feedback/ and captures/ it went with, or a copy of one with notes on ids
                        the round no longer has (protoboard; the review goes on without them)
  review.lock           held while a review window has the round open; a second window on
                        it does not start (protoboard)
  check.lock            the same for a check: a second check of the round exits 1 and
                        leaves the running one's check/ and check.json alone (protoboard)
  feedback.json         the review's outcome (protoboard, on submit or close)
  feedback/*.png        an image per note (protoboard, on submit or close)
  captures/             what the notes were made on: the prototype at that moment, as a state
                        (.json) and a picture without the note (.png) (protoboard)
  check.json, check/    a check's renders and errors (protoboard, check mode)

<project>/.protoboard/data/<name>.json   the data library, shared by every round (agent)
<project>/.protoboard/web.json           a web project's setup, once (see Web pages)
```

## round.json

```json
{
    "format": "protoboard-round/1",
    "title": "Home car card",
    "round": 1,
    "brief": "What the user asked for and what this round tries, in two or three sentences.",
    "canvas": { "width": 625, "height": 464, "background": "#000000", "backdrop": "backdrop.qml" },
    "scenarios": [
        { "id": "parked", "label": "Parked", "description": "Tooltip text",
          "sources": { "grid-phases": { "$use": "evening-load" }, "car": { "Gear": "P", "BatteryLevel": 72 } },
          "properties": { "title": "Model 3", "range": 412 },
          "data": { "speed": 0 }, "setup": "scenarios/parked.qml" }
    ],
    "prototypes": [
        { "id": "current", "label": "Current", "baseline": true, "type": "Tesla.Home.CarCard",
          "summary": "One line: the design choice this prototype makes." },
        { "id": "A", "label": "Ring gauge", "file": "A.qml", "summary": "…", "width": 700, "height": 464 }
    ],
    "ranges": { "properties": { "range": { "min": 0, "max": 600 } },
                "sources": { "car": { "BatteryLevel": { "min": 0, "max": 100 } } } },
    "answers": [ { "note": "A/parked/1", "text": "The bar is 12 px now", "in": ["A"] } ]
}
```

- `canvas`: the size the element has where it lives in the app, in its own pixels; every
  prototype is created at this size (a prototype's own `width` / `height` override it).
  `background` is a colour drawn under it; `backdrop` a QML file drawn under it instead, for
  what the element sits on in the app (a wallpaper, a glass panel's backdrop). `"window": true`
  says the canvas is the app's whole window (a page): menus, lists and tooltips then turn
  round or move inside at its edges, as they do in the app. Leave it out for a part of a
  window, and for a web page, which always is its whole window. What a prototype draws outside
  its canvas is cut, in the window as in every image: give an element with a shadow, a badge
  that sticks out or a menu that hangs over its edge a larger one.
- `scenarios`: the states every prototype is shown in, each with its fake data, given four
  ways. Use the first that fits:
  - `sources`: data for the host's **data sources** (its singletons, models and histories),
    by source name. See [Data sources](#data-sources) below.
  - `properties`: values for properties of each prototype's root, by name, set once it is
    created and again on every switch; a property a scenario leaves out keeps (or gets
    back) the prototype's own value or binding. For components that take their data as
    properties: the current version is then its `type` with no wrapper file, and each new
    prototype declares the same properties. A prototype whose root has no property of a
    name, has it read-only, or cannot convert the value to its type fails the check; data
    only some prototypes take goes in `data`. They are set after the prototype is created, so a
    `required` property, or one its `Component.onCompleted` reads, needs a wrapper file
    that passes it on.
  - `data`: a prototype whose root declares `property var scenario` gets this object there,
    and again on every switch.
  - `setup`: a QML file (root: an `Item`) created each time the scenario is shown, whose
    `Component.onCompleted` sets data no source covers. It runs after the sources are fed,
    also when the scenario before used the same file.

  With no scenarios there is one, `default`.
  A web page gets all four its own way: [Web pages](#web-pages).

- `prototypes`: shown in this order. `baseline: true` marks the element as the app has it
  today; it is listed with a dot, the others get the letters A, B, C… The `id` names the
  prototype in `feedback.json` and in image names. A prototype is a `file` of the round,
  or a `type` of the host's own QML modules, `"<module URI>.<Type>"`, so the current
  version needs no file at all, or, for the web, a `url`; it has one of the three.
- **Ids** of prototypes and of scenarios are letters and digits with single `-` or `_`
  between them (`current`, `A`, `near-fuse`), each used once in its list, ignoring case,
  since they make up file names. No scenario is called `custom`: that is the reviewer's own. A round with a bad id, no prototypes, or a prototype
  with none of `file`, `type` and `url` does not open: the review, like the check, prints what is
  wrong, where, and exits 1 at once, with no window. A key that is not in this section, or a value
  its key does not take (`"width": "300px"`), does not keep the round from opening, but fails the
  check.
- `ranges` and `answers`: below. `web`: what its pages are shown on ([Web pages](#web-pages)).
- `settle`: on the round or on a prototype (which wins), the least time in milliseconds
  a view takes before it is rendered for a check, for content that arrives after a pause
  (a loading timer, a slow reply). See [check.json](#checkjson).
- A prototype file is ordinary QML loaded from disk in the host's own engine: it imports the
  host's modules (and so its singletons and components), and QML files beside it in the round
  folder are available to it by name, so a prototype can be split into parts. Its root is
  an `Item`; a `Window`, a `Popup` or a `QtObject` fails the check, so put it inside one.
- What a prototype opens with a `Popup` (a menu, a combo box's list, a dialog, a tooltip) shows
  over it on the stage and in the images, where the app has it. `Overlay.overlay` is the app's
  window: the canvas itself with `"window": true`, and else one of 1600 × 980 (or the canvas's
  size, where that is larger) with the canvas in its middle. So a dialog centred in it is in
  the middle of a part too, but a toast at its bottom is off the canvas, and a position
  meant for a page needs the page's `"window": true`. A `Drawer` is at the canvas's edges
  either way. To place a popup in the window by an
  item, map with `item.mapToItem(Overlay.overlay, 0, 0)`, never to `null` or to the window's
  content item: in the review those are the review's own window, and such a popup is away from
  its item, though a check has it right. An app's component shown as it is (`type`) may do that;
  tell the user then. What does not fit on the canvas is cut off in the images: give a part a
  canvas with room for what it opens. To have a popup in a check's renders, give it a
  scenario that opens it.

### Ranges

The scenarios of the round stay as they are written. Beside them the window has one of the
reviewer's own, **Custom**: it starts from any of them, and there its `properties` and the fields
of its `record` sources can be given other values, for every prototype at once: a switch for true
or false, a field for a number, text or a `$time`, a colour picker for text like `"#rrggbb"`.
Lists and objects are only shown, as are `series` and `list` sources; `data` and `setup` are the
starting scenario's.

`ranges` gives a number its least and most, by property, and by source and field, whichever
scenario it starts from: it is then a slider beside its field. `step` is the slider's step (without one, 1
between whole numbers at least 10 apart, else a hundredth of the range). Text that reads as a
number may have a range too, and stays text. Each name must be one some scenario gives.

### Answers

What became of each note of the round before, one entry per note, shown beside the prototypes
with the note's own text and image:

- `note`: `"<prototype>/<scenario>/<n>"`, by the ids and number in that round's
  `feedback.json`; `"<prototype>"` for its overall note; `"roundNote"` for the whole round's.
- `text`: what was done, or why nothing was.
- `in`: the prototypes of this round that show it. Leave it out, or empty, when none does.

The notes are looked up in `../round-<n-1>/feedback.json`. When that is there, a check fails on
an answer to a note it does not have, and names the notes without an answer, as the window does.

## Web pages

A prototype is a web page when its `file` ends in `.html` (it may have a query, `"A.html?dense=1"`,
so one file can be several prototypes) or when it has a `url`: a path on the project's server, or a
whole address. `protoboard-web` shows them; everything else about a round is the same.

```json
{
    "canvas": { "width": 402, "height": 874 },
    "web": { "touch": true, "standalone": true, "pixelRatio": 3, "safeArea": { "top": 62, "bottom": 34 } },
    "scenarios": [
        { "id": "parked", "sources": { "car": { "battery": 72 } } },
        { "id": "dark", "web": { "colorScheme": "dark" }, "sources": { "car": { "battery": 8 } } },
        { "id": "failed", "web": { "responses": { "car": { "status": 503 } } } }
    ],
    "prototypes": [
        { "id": "current", "label": "Current", "baseline": true, "url": "/car" },
        { "id": "A", "label": "Ring", "file": "A.html", "summary": "…" }
    ]
}
```

### The project's web.json

`.protoboard/web.json`, in the nearest folder above the round that has one, says once what a QML
host says in C++. Every key may be left out:

- `server`: the dev server, `"http://localhost:5173"`, which has to be running. A `file` is loaded
  through it, at its path in the project, so `A.html` may load `./A.tsx` and import the app's own
  components. Without `server`, the project's files are served as they are, at the root of an
  origin of their own: `/app.css` is the project's `app.css`.
- `root`: the folder that is `/` there, relative to `web.json`. By default the one `.protoboard` is in.
- `sources`: the [data sources](#data-sources), by name: `{ "kind": "record", "url": "/api/car" }`. A
  request for `url` is answered with what the scenario on show feeds the source, as JSON. A `url`
  from `/` is that path on any server, else it is a whole address; `*` stands for anything, and a query
  counts only when the `url` has one. A source without a `url` is only in `protoboard.sources`.
- `scripts`: files beside `web.json` that run in every page before its own scripts: to shape
  answers (`protoboard.respond()`), or to stand in for what is no request, such as a `WebSocket`.

A request for no source goes to its server as always. One for a source the scenario does not feed is
answered with 404, and the check says so.

### `web`

What the pages are shown on, on the round, with a scenario's own `web` over it, key by key:

| Key | |
|---|---|
| `touch` | `true` for a touch screen: the mouse is a finger, a drag scrolls, `(pointer: coarse)` matches, and a page with no `<meta name="viewport">` is laid out 980 px wide, as on a phone |
| `safeArea` | `{ "top": 62, "bottom": 34 }` (`left`, `right`), what `env(safe-area-inset-*)` gives a page with `viewport-fit=cover`. The clock, the island and the home indicator are drawn over it, in every image too |
| `colorScheme` | `"light"` (the default) or `"dark"`, for `prefers-color-scheme` |
| `pixelRatio` | device pixels to one of the page's, 1 to 4; 2 by default |
| `standalone` | `true` as an app on the home screen, for `navigator.standalone` and `matchMedia("(display-mode: standalone)")`; `@media (display-mode: …)` in CSS does not see it |
| `userAgent` | what the browser says it is, for a page that asks |
| `responses` | by source, in place of its data: `{ "status": 503, "body": {…} }`, `{ "delay": 800 }` (ms), or `{ "pending": true }`, an answer that never comes, for a loading state |

An iPhone's screen, as an app on the home screen fills it, upright:

| | `canvas` | `safeArea` top, bottom | `pixelRatio` |
|---|---|---|---|
| SE | 375 × 667 | 20, 0 | 2 |
| 14, 16e | 390 × 844 | 47, 34 | 3 |
| 15, 16 | 393 × 852 | 59, 34 | 3 |
| 16 Pro, 17, 17 Pro | 402 × 874 | 62, 34 | 3 |
| 16 Pro Max, 17 Pro Max | 440 × 956 | 62, 34 | 3 |

In Safari itself its bars take some of the height, and the top inset is 0. For one element of a page,
the canvas is the element's own size, with no `safeArea`.

### What a page gets

The app's own code gets its data from its requests, and needs nothing more. A prototype may also read
the scenario directly, from `window.protoboard`, there before its first script runs:

| | |
|---|---|
| `scenario`, `properties`, `data`, `sources` | the id of the scenario on show, its `properties` and `data` as in `round.json`, and what it feeds each source. In Custom, with the reviewer's values |
| `onChange(listener)` | the page takes other data itself: `listener(protoboard)` is called for it, in place of loading the page anew |
| `respond(name, responder)` | what a request for source `name` gets, when that is not its data as it is: `responder(data, request)` returns the body (or a promise of it), `request` being `{url, method, body}` |
| `state(get, set)` | what a note is to remember of the page beyond its elements: `get()` returns it, `set(value)` puts the page back into it |

- A page is loaded anew, with its storage and cookies emptied, whenever the scenario's data changes,
  unless it uses `onChange`. Each prototype has a storage of its own.
- `setup` is a script (`.js`) for a page: it runs before the page's own, after the project's `scripts`.
- `canvas.background` shows where the page has no background of its own.
- The list a `<select>` opens is the browser's, in a window of its own: it is in no image, and on a
  phone it is another one anyway. Draw a list that matters to the design in the page itself.
- Unlike a QML prototype's, a page's `properties` are not checked: what a page does not read, it ignores.

### In the answer and the check

A note's `state` has the page's address and scroll position, and a line for each element that says
or holds something, by its CSS path (` >>> ` leads into a shadow root). `box` is where it was, in the
image's pixels, so what is under a pin's `at` can be looked up:

```json
{"format":"protoboard-state/1","page":{"url":"http://localhost:5173/car","scroll":[0,90],"title":"Car"},"objects":{
"#find":{"box":[34,225,334,49],"value":"cott"},
"#trips > li:nth-of-type(3)":{"box":[34,438,334,56],"text":"Shop"}
}}
```

Opening a note puts back the address, fields, ticks, open `<details>` and dialogs, and scrolling. What
only a script knows (the tab a component is on) comes back if it is in the address or given with
`protoboard.state()`; the window says what is not as it was.

In a check, a page that does not load (no server there, a 404, nothing after 20 s) is an `error`;
uncaught exceptions, `console.error` and `console.warn`, and requests that failed are `warnings`. A view settles
once the page, its fonts and what it draws then are done; an answer with a `delay` needs `settle`.

## Data sources

A host declares each place its components read data from once, as a **source** with a name
and a kind, in C++ (README: *Feeding the app's data*). A scenario's `sources` feed them plain
data by name; the host's adapter turns it into what the app takes in. On every switch of
scenario, every source is emptied and the new scenario's sources are fed, before anything
of that scenario is created. A **pulled** source is one the component asks for itself (its
history as it is shown, a refresh); protoboard answers each request from the scenario on
show, so a pulled source needs nothing more than its data.

The review window's **Data** chip, after the scenarios, opens what the scenario on show
feeds: each source, its kind, where its data comes from, what it holds, and its errors. Other
values go into the reviewer's own scenario ([Ranges](#ranges)).

### Kinds

| Kind | Data |
|---|---|
| `record` | an object of fields: `{ "Gear": "P", "BatteryLevel": 72 }` |
| `list` | an array of row objects: `[{ "id": "a", "value": 2 }, { "id": "b", "value": 4 }]` |
| `series` | an array of channels, each `{ "label": "L1", "points": [[time, value], …] }` or generated (below) |

Empty is valid: `{}`, `[]`, a channel with `"points": []`. Labels are unique within a source.

### Time

Times are **relative to now**, so data never goes stale: a number of seconds, or a string
with a unit, `"500ms"`, `"90s"`, `"15m"`, `"2h"`, `"1d"`; negative is the past, `0` is now.
A series point's time and a field written `{ "$time": "-5m" }` in a record or list row reach
the app as milliseconds since the epoch; `$time` is a field's value, never a whole record
or row. "Now" is when the review or check started, in whole
seconds, the same for every scenario; `PROTOBOARD_NOW` (milliseconds since the epoch, or an
ISO 8601 time) pins it, for a check whose renders show clock times.

### Generated series

A channel without `points` is generated: samples from `from` to `to` (default `0`, now),
every `step`, each the value of its generator `gen`; `add` sums more generators onto it
(onto a channel with `points` too), in order.

```json
{ "label": "L1", "from": "-1h", "step": "1m", "gen": "noise", "base": 450, "spread": 120,
  "add": [{ "gen": "spike", "at": "-44m", "for": "3m", "by": 2150 }] }
```

| `gen` | Parameters | Value at a sample at time `t` |
|---|---|---|
| `constant` | `value` | `value` |
| `noise` | `base`, `spread` ≥ 0, `seed` (optional) | `base` ± up to `spread`, uniform; the same on every run. Without a `seed`, each channel and term gets its own from its label |
| `steps` | `base`, `changes` `[[time, value], …]` | the value of the last change at or before `t`; `base` before the first |
| `ramp` | `start`, `end` | from `start` at the first sample to `end` at the last, in a straight line |
| `spike` | `at`, `for`, `by` | `by` from `at` until (not including) `at` + `for`; 0 elsewhere |
| `cycle` | `on`, `off`, `low`, `high` | `high` for `on`, then `low` for `off`, over and over from the first sample |

`at`, `for`, `on`, `off` and the times in `changes` are times as above. A source holds at
most 100 000 points.

### Files and the data library

- `{ "$file": "path.json" }` in place of a source's data, or of a channel's `points`, reads
  it from a JSON file. The path is relative to the file that names it (`round.json`, or a
  library entry).
- `{ "$use": "<name>" }` in place of a source's data takes the **data entry** `<name>.json`
  from the round's `data/` folder, else from the data library: `$PROTOBOARD_DATA` when it is
  set, else the nearest `.protoboard/data/` in a folder above the round. Write data any
  other round or element could use into the library, named for what it shows
  (`evening-load`, `car-charging`), so it is written once and reused by name.
- A data entry is `{ "kind": "series", "description": "One line on what it shows.", "value": … }`
  with `value` in its kind's form (generators and `$file` points included). Its kind must be
  the source's.
- Beside `$use`, a `record` takes `"set": { "BatteryLevel": 8 }` (fields replaced or added)
  and a `series` takes `"add": { "L1": [generators] }` (summed onto that channel), for an
  edge case of named data without a copy of it.

### Errors

A check reports each source whose data cannot be read, or whose adapter refused it, in the
`error` of every view of its scenario, one line each:

```
scenario "evening" source "grid-phases" at /scenarios/1/sources/grid-phases/0/points/3/0: expected strictly increasing time
scenario "evening" source "grid-phases" at data/evening-load.json#/kind: expected kind "series", got "record"
scenario "evening" source "car" at /scenarios/1/sources/car: unknown source (the host declares grid-phases, meter)
scenario "evening" source "meter" at /scenarios/1/sources/meter: apply failed: PowerHistory has no property "site2"
```

The place is a JSON pointer into `round.json`, or `<file>#<pointer>` into a file it names.

## feedback.json

```json
{
    "format": "protoboard-feedback/2",
    "title": "Home car card",
    "round": 1,
    "decision": "another-round",
    "roundNote": "Note for the whole round",
    "scenarios": [
        { "label": "Nearly empty", "from": "parked", "adjusted": { "sources": { "car": { "BatteryLevel": 2 } } } }
    ],
    "prototypes": [
        {
            "id": "current", "label": "Current", "selected": true,
            "note": "Overall note on this prototype",
            "views": [
                {
                    "scenario": "parked",
                    "notes": [
                        { "n": 1, "kind": "pin", "text": "Battery bar could be thicker", "at": [330, 38],
                          "image": "feedback/current--parked--1.png", "state": "captures/current--parked--1.json" },
                        { "n": 2, "kind": "drawing", "text": "Merge these", "box": [425, 400, 190, 56], "color": "#ff4f5e",
                          "image": "feedback/current--parked--2.png", "state": "captures/current--parked--2.json" },
                        { "n": 3, "kind": "element", "text": "Same size", "color": "#ff4f5e",
                          "elements": [
                              { "path": "header/title", "id": "title", "type": "Text", "text": "BATTERY", "source": "A.qml:18", "box": [18, 16, 64, 16] },
                              { "path": "header/unit", "id": "unit", "type": "Text", "text": "%", "source": "A.qml:24", "box": [90, 16, 12, 16] }
                          ],
                          "image": "feedback/current--parked--3.png", "state": "captures/current--parked--2.json" }
                    ]
                },
                {
                    "scenario": "custom",
                    "notes": [
                        { "n": 1, "kind": "pin", "text": "Nothing says it needs charging", "at": [40, 60],
                          "image": "feedback/current--custom--1.png", "state": "captures/current--custom--1.json",
                          "from": "parked", "adjusted": { "properties": { "range": 8 } } }
                    ]
                }
            ]
        }
    ]
}
```

- `decision`: `another-round` (make new prototypes from what was kept and said), `build` (put
  what was kept into the app), or `cancelled` (the window was closed: the notes so far, no
  decision). At least one prototype is `selected` when the decision is `build`.
- `selected`: kept. For `another-round`, the prototypes to go on from: the next round has a new
  version of each, next to the current one. The others do not come back, but their notes count.
- `scenarios`: data the reviewer saved for the next round, if any: the scenario it is `from`, with
  the `adjusted` values in place of its own (left out when all are its own).
- `views`: only the scenarios with notes, the reviewer's own, `custom`, last.
- `notes`: a pin's `at` is its spot; a drawing's `box` is `[x, y, width, height]` round its
  strokes, both in canvas pixels. A drawing may carry no text: the strokes are the note (a
  circle round something, an arrow, a crossed-out part).
- `elements`: what an `element` note is of, the parts of the UI the reviewer picked, one or more, each
  framed in the image, with the note's number at the first. What is not known of one is left out:
  - `path`: its name in the note's `state` ([State](#state)), for a web page a CSS path;
  - `type` and `id`: `"Text"`, `"title"`; for a web page the tag and the element's `id`;
  - `text`: what it said, or its title, up to 120 characters;
  - `source`: the file and line it is written at. A file of the round by its name there
    (`"A.qml:18"`), any other by its path, or the URL it has in the app
    (`"qrc:/qt/qml/Demo/StatusTile.qml:18"`). A row of a list or a `Repeater` has its delegate's, and
    its number in the `path` (`"rows/QQuickItem/TripRow[2]"`). A web page's elements have no `source`;
  - `box`: `[x, y, width, height]` in canvas pixels, as much of it as was on the canvas.

  A control of Qt's is one element, whatever its style makes it of; one inside another of Qt's (a
  row of a `ComboBox`'s list) has the `source` of that.
- `image`: the prototype with that one note on it, at canvas size, as it was when the
  reviewer began the note (a turned 3D view, an open page), so notes of one view may show it
  in different states. Empty if it could not be saved.
- `state`: the state the image shows (below). Notes made on the same picture share one.
- `from` and `adjusted`, on a note of `custom`: the data it was made on, which the image shows and
  which may differ from note to note: the scenario of the round it started from, and the values the
  reviewer gave instead of that one's, as `properties` and `sources` would give them (left out
  when there were none).

### State

What the prototype's properties were when a note was begun, for what the image does not
tell: the camera's angle, the page, the scroll position. A line to an object, so look up what
you need (`grep '"camera"'`) rather than read it whole:

```json
{"format":"protoboard-state/1","objects":{
"":{"page":2,"width":625},
"car":{"pitch":12.5,"yaw":141.2,"zoom":1.4},
"car/QQuick3DViewport/camera":{"position":[0,0,420]}
}}
```

- An object's path is from the prototype's root (`""`): its `id` where it has one, else its
  type, `[i]` for a delegate at that index, `#2` for the second of a name.
- Every writable property is there, as numbers, strings, `[x, y, z]` for vectors, a colour as
  `#aarrggbb`, a reference to another object as `{"$object": "<path>"}`. State kept elsewhere
  is not: in a singleton, a C++ item's own members, a JavaScript variable.
- Opening a note puts the prototype back into its state, but makes and removes no objects: a
  page pushed on a `StackView` since, or a row added to a `ListModel`, stays, and one that is gone
  does not come back. The window says so on the note. A prototype that picks its page by a
  property (a `StackLayout`'s `currentIndex`, a `Loader`'s `source`) comes back whole.

## check.json

```json
{ "format": "protoboard-check/1",
  "views": [ { "prototype": "A", "scenario": "parked", "image": "/abs/path/check/A--parked.png", "error": "",
               "warnings": [ "A.qml:12: TypeError: Cannot read property 'name' of undefined" ] } ],
  "unanswered": [ "A/low/1" ] }
```

One entry per prototype × scenario, scenario by scenario, each rendered at 100 % in a window
that has nothing else in it: for a canvas that is the app's whole window, one of its size, so
all that goes by the window is as in the app. The review places popups the same way, but
`Window.width` and `Window.height` are those of the review's window there, so a list that
takes its height from them (a `ComboBox`'s does) may be taller than the page.

`error` is everything wrong with that view, one per line: the prototype's load error, a backdrop
or setup file that did not load, `properties` the prototype has none of, the scenario's data
errors, and a render that could not be saved (its `image` is then empty). It is empty when
the view is good. Each view is rendered once it has settled: a frame drawn and none for a
quarter second after (pulled data answered, animations ended), or after 1.5 s for one that
never stops moving. That is a guess: content that comes after a quiet pause (a 600 ms loading
timer) is caught still loading unless the prototype or round sets `settle` to at least that
pause.

`warnings` is what the QML engine warned of in that view, each once: a binding's error, an image
that is not there. They do not fail the check, since the app's own components may have some, but
one that names a file of the round is a bug in it.

`error` beside `views` is what is wrong with round.json itself, one per line: why it could not
be opened (`views` is then empty), or, with the views rendered all the same, its unknown keys and
wrong values, and `answers` that name notes the round before does not have. It is absent when
round.json is good. `unanswered` lists the notes of that round without an answer, when there are any
and this one gives `answers`.

## Exit codes

| Run | 0 | 1 | 2 |
|---|---|---|---|
| review (`--protoboard <round>`) | submitted: `another-round` or `build` | round.json could not be opened (at once, with no window; the reason is on stdout), the window did not load, or `feedback.json` could not be written on close | closed: `cancelled` |
| check (`… --protoboard-check`) | round.json was good and every view loaded with good data | anything a view's or the round's `error` names, another check of the round is running, or the window did not load | — |
