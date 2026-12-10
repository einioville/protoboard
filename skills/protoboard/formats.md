# protoboard file formats

A **round** is one folder: the agent writes `round.json` and the QML files it names;
protoboard writes back into the same folder. Paths in `round.json` are relative to it.

```
<round>/
  round.json            the round (agent)
  current.qml, A.qml …  prototypes (agent)
  scenarios/…           scenario setup files, if any (agent)
  review-draft.json     the reviewer's work so far, restored on reopening (protoboard)
  feedback.json         the review's outcome (protoboard, on submit or close)
  feedback/*.png        a snapshot per view with notes (protoboard)
  check.json, check/    a check's renders and load errors (protoboard, check mode)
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
          "data": { "speed": 0 }, "setup": "scenarios/parked.qml" }
    ],
    "prototypes": [
        { "id": "current", "label": "Current", "baseline": true, "file": "current.qml",
          "summary": "One line: the design choice this prototype makes." },
        { "id": "A", "label": "Ring gauge", "file": "A.qml", "summary": "…", "width": 700, "height": 464 }
    ]
}
```

- `canvas`: the size the element has where it lives in the app, in its own pixels; every
  prototype is created at this size (a prototype's own `width` / `height` override it).
  `background` is a colour drawn under it; `backdrop` a QML file drawn under it instead, for
  what the element sits on in the app (a wallpaper, a glass panel's backdrop).
- `scenarios`: the states every prototype is shown in. A prototype whose root declares
  `property var scenario` gets the scenario's `data` object there, and again on every switch.
  `setup` is a QML file (root: an `Item`) created while the scenario is shown, for data the
  prototype reads from elsewhere, such as the host's singletons; its `Component.onCompleted`
  sets that data. With no scenarios there is one, `default`.
- `prototypes`: shown in this order. `baseline: true` marks the element as the app has it
  today; it is listed with a dot, the others get the letters A, B, C… The `id` names the
  prototype in `feedback.json` and in snapshot names.
- A prototype file is ordinary QML loaded from disk in the host's own engine: it imports the
  host's modules (and so its singletons and components), and QML files beside it in the round
  folder are available to it by name, so a prototype can be split into parts.

## feedback.json

```json
{
    "format": "protoboard-feedback/1",
    "title": "Home car card",
    "round": 1,
    "decision": "another-round",
    "roundNote": "Note for the whole round",
    "prototypes": [
        {
            "id": "current", "label": "Current", "selected": true,
            "note": "Overall note on this prototype",
            "views": [
                {
                    "scenario": "parked",
                    "image": "feedback/current--parked.png",
                    "notes": [
                        { "n": 1, "kind": "pin", "text": "Battery bar could be thicker", "at": [330, 38] },
                        { "n": 2, "kind": "drawing", "text": "Merge these", "box": [425, 400, 190, 56], "color": "#ff4f5e" }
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
- `views`: only the scenarios with notes. `image` is the prototype in that scenario with the
  notes drawn on it, at canvas size, taken as the reviewer left it (a turned 3D view, an open
  page); it is empty if no snapshot could be taken.
- `notes`: numbered as on the image. A pin's `at` is its spot; a drawing's `box` is
  `[x, y, width, height]` round its strokes, both in canvas pixels. A drawing may carry no
  text: the strokes are the note (a circle round something, an arrow, a crossed-out part).

## check.json

```json
{ "format": "protoboard-check/1",
  "views": [ { "prototype": "A", "scenario": "parked", "image": "/abs/path/check/A--parked.png", "error": "" } ] }
```

One entry per prototype × scenario; `error` is the QML load error, empty when it loaded.

## Exit codes

| Run | 0 | 1 | 2 |
|---|---|---|---|
| review (`--protoboard <round>`) | submitted: `another-round` or `build` | the window did not load | closed: `cancelled` |
| check (`… --protoboard-check`) | every prototype loaded | a prototype failed to load (or the window did not) | — |
