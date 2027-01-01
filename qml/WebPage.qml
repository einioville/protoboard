import QtQuick
import QtWebEngine
import QtWebSockets

// A prototype that is a web page, in the scenario on show. The page gets the scenario as
// `protoboard` (page.js), and as answers to the requests of the project's sources; the round's
// `web` settings make its surroundings those of a phone. All of that goes through the page's
// DevTools: what a page sees is then what a browser would show it, with nothing in the page's own
// code for it.
//
// A page is loaded the first time it is on show, and again whenever the scenario's data is
// another, unless it takes that itself (protoboard.onChange()). One out of sight is left alone
// until it is shown again.
Item {
    id: page

    required property Review review
    required property var proto
    // Whether it is on a stage in sight; the stage binds it.
    property bool shown: false

    readonly property var web: review.session.web
    readonly property var address: web.address(proto.url || "", proto.file || "")
    readonly property var look: review.look
    readonly property string setup: /\.m?js$/.test(review.base.setup || "") ? review.base.setup : ""

    // Why the page is not there, "" when it is or is on its way.
    property string fault: address.error
    // Whether what is on show is yet to be that of the scenario.
    readonly property bool loading: shown && address.error === "" && (stale || navigating || updating)
    // A field of the page has the keyboard, for text.
    readonly property bool pageTyping: view.activeFocus && typing

    property bool stale: true
    property bool navigating: false
    property bool updating: false
    property bool typing: false
    // The page takes a scenario's data itself.
    property bool live: false
    // The sources whose answers the page works out from their data.
    property var responders: []
    // Which load is on: what an earlier one still says is not heard.
    property int run: 0
    // What the page was last given, as {content, look, setup, scenario}, the first three as text.
    property var given: null
    // The scripts the page has before its own, as DevTools names them.
    property var scripts: []
    // The state to put the page back into once it is there, {state, there, done}; and the one it
    // was last put back into.
    property var pending: null
    property string restored: ""
    // The addresses answered here, whose failures are meant.
    property var answered: ({})

    readonly property string roundUrl: web.address("", proto.file || "round.json").url.replace(/[?#].*$/, "").replace(/[^/]*$/, "")

    onShownChanged: if (shown) refresh()
    onSetupChanged: change()
    onLookChanged: change()
    Connections {
        target: page.review
        function onPropertiesChanged() { page.change() }
        function onDataKeyChanged() { page.change() }
    }
    Connections {
        target: page.web
        function onDataChanged() { page.change() }
    }

    // The scenario's data may be another. It changes piece by piece, so it is given once all of
    // it has.
    function change() {
        stale = true
        pending = null
        restored = ""
        refresh()
    }
    function refresh() { if (shown) Qt.callLater(give) }

    function give() {
        if (!shown || !stale || address.error !== "" || tools.status !== WebSocket.Open)
            return
        const next = {
            content: JSON.stringify({ scenario: review.scenarioId, properties: review.properties,
                                      data: review.base.data || {}, sources: web.data }),
            look: JSON.stringify(look),
            setup: setup,
            scenario: review.scenarioId
        }
        const same = given && fault === "" && next.content === given.content && next.look === given.look && next.setup === given.setup
        if (same) {
            stale = false
            return
        }
        // Values changed one after another (a slider) load the page one after another; another
        // scenario does not wait for the one before.
        if (navigating && next.scenario === given.scenario)
            return
        stale = false
        if (live && !navigating && fault === "" && next.setup === given.setup) {
            given = next
            updating = true
            const mine = run
            emulate()
            tools.evaluate("__protoboard.update(" + next.content + ")", () => {
                if (mine === run)
                    updating = false
            })
            return
        }
        const anew = given !== null
        given = next
        load(anew)
    }

    // What the page sees of the device it is on.
    function emulate() {
        const area = look.safeArea || {}
        const touch = !!look.touch
        tools.send("Emulation.setDeviceMetricsOverride", { width: Math.round(width), height: Math.round(height),
                                                           deviceScaleFactor: look.pixelRatio || 2, mobile: touch })
        tools.send("Emulation.setSafeAreaInsetsOverride", { insets: { top: area.top || 0, right: area.right || 0,
                                                                      bottom: area.bottom || 0, left: area.left || 0 } })
        tools.send("Emulation.setTouchEmulationEnabled", { enabled: touch, maxTouchPoints: touch ? 5 : 1 })
        // The mouse is then a finger: a drag scrolls and flings.
        tools.send("Emulation.setEmitTouchEventsForMouse", { enabled: touch, configuration: touch ? "mobile" : "desktop" })
        tools.send("Emulation.setEmulatedMedia", { features: [{ name: "prefers-color-scheme", value: look.colorScheme || "light" }] })
        tools.send("Emulation.setUserAgentOverride", { userAgent: look.userAgent || "" })
    }

    function load(anew) {
        run++
        const mine = run
        navigating = true
        updating = false
        live = false
        typing = false
        responders = []
        answered = {}
        fault = ""
        patience.restart()
        emulate()
        for (const id of scripts)
            tools.send("Page.removeScriptToEvaluateOnNewDocument", { identifier: id })
        scripts = []
        const add = (name, text) => tools.send("Page.addScriptToEvaluateOnNewDocument",
                                               { source: text + "\n//# sourceURL=" + name },
                                               answer => scripts.push(answer.identifier))
        add("protoboard/page.js", web.read(Qt.resolvedUrl("page.js")).trim()
            + "(" + JSON.stringify({ run: run, look: look, content: JSON.parse(given.content) }) + ")")
        for (const script of web.scripts())
            add(script.name, script.text)
        if (setup !== "")
            add(setup, web.read(review.session.url(setup)))
        // What the page kept while another scenario was on show is not this one's.
        if (anew)
            tools.send("Storage.clearDataForOrigin", { origin: address.url.replace(/^(\w+:\/\/[^/?#]*).*$/, "$1"), storageTypes: "all" })
        tools.send("Page.navigate", { url: address.url }, answer => {
            if (mine !== run)
                return
            if (answer.failure || answer.errorText)
                fail(qsTr("%1 did not load: %2").arg(address.url).arg(explain(answer.failure || answer.errorText)))
            else if (!answer.loaderId)
                // To the same address with a fragment, a page only scrolls.
                tools.send("Page.reload")
        })
    }
    function explain(failure) {
        return failure === "net::ERR_CONNECTION_REFUSED" ? qsTr("nothing answers there. Is the project's dev server running?")
             : failure === "net::ERR_HTTP_RESPONSE_CODE_FAILURE" ? qsTr("the server answered with an error, such as 404 for an address it does not have")
             : failure
    }
    function fail(why) {
        patience.stop()
        navigating = false
        updating = false
        fault = why
    }

    // --- Notes: the page's state, which it reads and restores itself

    // `done` gets the state, as text; "" when the page has none to give.
    function capture(done) {
        if (tools.status !== WebSocket.Open || fault !== "") {
            done("")
            return
        }
        tools.evaluate("JSON.stringify(__protoboard.capture())", text => done(text || ""))
    }
    // `done` gets the elements at (x, y), from the innermost out (Stage.elementsAt()).
    function elementsAt(x, y, done) {
        if (tools.status !== WebSocket.Open || fault !== "" || loading)
            done([])
        else
            tools.evaluate("__protoboard.at(" + x + ", " + y + ")", elements => done(elements || []))
    }
    // `done` gets those that `box` touches (Stage.elementsWithin()).
    function elementsWithin(box, done) {
        if (tools.status !== WebSocket.Open || fault !== "" || loading)
            done([])
        else
            tools.evaluate("__protoboard.within(" + [box.x, box.y, box.width, box.height].join(", ") + ")", elements => done(elements || []))
    }
    // Puts the page back into `state`, once it is there; `done` gets what could not be.
    function restore(state, done) {
        pending = state === "" ? null : { state: state, there: false, done: done }
        if (!loading)
            resume()
    }
    function resume() {
        if (!pending || fault !== "")
            return
        const job = pending
        restored = job.state
        tools.evaluate("__protoboard.restore(" + job.state + ", " + job.there + ")", answer => {
            if (pending !== job)
                return
            if (answer && answer.go) {
                job.there = true
                navigating = true
                patience.restart()
                tools.send("Page.navigate", { url: answer.go })
                return
            }
            pending = null
            job.done(answer ? answer.missing : [])
        })
    }
    // The same state once more, for the reviewer to go on from.
    function again() {
        pending = null
        if (restored !== "")
            tools.evaluate("__protoboard.again(" + restored + ")")
        restored = ""
    }

    // --- The page's requests

    // Whether `url` is one of the source's `pattern`: a path on any server, or a whole address,
    // `*` standing for anything. A query counts only when the pattern has one.
    function matches(pattern, url) {
        const parts = /^(\w+:\/\/[^/?#]*)([^?#]*)(\?[^#]*)?/.exec(url)
        if (!parts)
            return false
        const subject = (pattern.startsWith("/") ? "" : parts[1]) + parts[2] + (pattern.includes("?") ? parts[3] || "" : "")
        return new RegExp("^" + pattern.replace(/[.+?^${}()|[\]\\]/g, "\\$&").replace(/\*/g, ".*") + "$").test(subject)
    }
    function answer(paused) {
        const request = paused.request
        const source = web.answering.find(s => matches(s.url, request.url))
        const reply = (status, type, body) => {
            const origin = request.headers.Origin || request.headers.origin || "*"
            tools.send("Fetch.fulfillRequest", {
                requestId: paused.requestId, responseCode: status, body: body,
                responseHeaders: [{ name: "Content-Type", value: type }, { name: "Cache-Control", value: "no-store" },
                                  { name: "Access-Control-Allow-Origin", value: origin },
                                  { name: "Access-Control-Allow-Credentials", value: "true" },
                                  { name: "Access-Control-Allow-Methods", value: "GET, HEAD, POST, PUT, PATCH, DELETE" },
                                  { name: "Access-Control-Allow-Headers", value: request.headers["Access-Control-Request-Headers"] || "*" }]
            }, () => {})
        }
        if (source) {
            respond(source.name, request, reply)
        } else if (web.served && request.url.startsWith(web.origin + "/")) {
            const file = web.serve(request.url)
            // A browser asks for it by itself.
            if (file.status === 404 && /\/favicon\.ico$/.test(request.url))
                reply(204, "image/x-icon", "")
            else
                reply(file.status, file.type, file.body)
        } else {
            tools.send("Fetch.continueRequest", { requestId: paused.requestId }, () => {})
        }
    }
    function respond(name, request, reply) {
        const how = (look.responses || {})[name] || {}
        const mine = run
        if (request.method === "OPTIONS") {
            reply(204, "text/plain", "")
            return
        }
        answered[request.url] = true
        if (how.pending)
            return
        const send = (status, body) => {
            const now = () => { if (mine === run) reply(status, "application/json", web.encode(body)) }
            if (how.delay)
                later.createObject(page, { interval: how.delay, then: now })
            else
                now()
        }
        const status = how.status || 200
        const value = web.data[name]
        if (how.body !== undefined || status >= 400) {
            send(status, JSON.stringify(how.body === undefined ? {} : how.body))
        } else if (value === undefined) {
            warn(qsTr("%1 was requested, but the scenario feeds no source \"%2\"; it was answered with 404").arg(request.url).arg(name))
            send(404, "{}")
        } else if (responders.includes(name)) {
            const asked = { url: request.url, method: request.method, body: request.postData || null }
            tools.evaluate("__protoboard.respond(" + JSON.stringify(name) + ", " + JSON.stringify(asked) + ")", (text, answer) => {
                if (text === undefined) {
                    warn(qsTr("protoboard.respond(\"%1\") failed: %2").arg(name).arg(reason(answer.exceptionDetails) || qsTr("it returned nothing")))
                    send(500, "{}")
                } else {
                    send(status, text)
                }
            })
        } else {
            send(status, JSON.stringify(value))
        }
    }
    Component {
        id: later
        Timer {
            property var then
            running: true
            onTriggered: { then(); destroy() }
        }
    }

    // --- What the page says

    function warn(line) { review.session.warn(proto.id, line) }
    function reason(details) {
        if (!details)
            return ""
        const thrown = details.exception || {}
        return (thrown.description || (thrown.value !== undefined ? String(thrown.value) : "") || details.text || "").split("\n")[0]
    }
    // "A.html:12: …", a file of the round by its name there.
    function placed(url, line, text) {
        const file = (url || "").replace(/[?#].*$/, "")
        const name = roundUrl !== "" && file.startsWith(roundUrl) ? decodeURIComponent(file.slice(roundUrl.length)) : file
        return name === "" ? text : name + (line === undefined ? "" : ":" + (line + 1)) + ": " + text
    }

    DevTools {
        id: tools

        onStatusChanged: now => {
            if (now === WebSocket.Error)
                page.fail(qsTr("The page's DevTools cannot be reached: %1").arg(errorString))
            if (now !== WebSocket.Open)
                return
            send("Page.enable")
            send("Runtime.enable")
            send("Log.enable")
            send("Runtime.addBinding", { name: "protoboardHost" })
            // A service worker would answer requests before they get here.
            send("Network.enable")
            send("Network.setBypassServiceWorker", { bypass: true })
            const patterns = page.web.answering.map(s => (s.url.startsWith("/") ? "*" : "") + s.url.replace(/\?/g, "\\?") + "*")
            if (page.web.served)
                patterns.push(page.web.origin + "/*")
            if (patterns.length > 0)
                send("Fetch.enable", { patterns: patterns.map(p => ({ urlPattern: p })) })
            page.refresh()
        }
        onEvent: (method, params) => {
            if (method === "Fetch.requestPaused") {
                page.answer(params)
            } else if (method === "Runtime.bindingCalled") {
                page.hear(JSON.parse(params.payload))
            } else if (method === "Runtime.exceptionThrown") {
                const details = params.exceptionDetails
                page.warn(page.placed(details.url, details.lineNumber, page.reason(details)))
            } else if (method === "Runtime.consoleAPICalled" && ["error", "warning", "assert"].includes(params.type)) {
                const at = params.stackTrace && params.stackTrace.callFrames[0] || {}
                page.warn(page.placed(at.url, at.lineNumber, params.args.map(a => a.value !== undefined ? String(a.value) : a.description || a.type)
                                                                  .join(" ").split("\n")[0]))
            } else if (method === "Log.entryAdded" && params.entry.level === "error" && !page.answered[params.entry.url]
                       && !/^chrome-error:|\/favicon\.ico$/.test(params.entry.url || "")) {
                page.warn(page.placed(params.entry.url, undefined, params.entry.text))
            }
        }
    }
    function hear(message) {
        if (message.run !== run)
            return
        if (message.type === "live") {
            live = true
        } else if (message.type === "responds") {
            responders.push(message.source)
        } else if (message.type === "typing") {
            typing = message.typing
        } else if (message.type === "ready") {
            patience.stop()
            navigating = false
            if (message.status >= 400)
                fail(qsTr("%1 did not load: the server answered %2").arg(address.url).arg(message.status))
            if (stale)
                give()
            else
                resume()
        }
    }

    // A page that never finishes loading would keep a check, or a note, waiting for ever.
    Timer {
        id: patience
        interval: 20000
        onTriggered: page.fail(qsTr("%1 did not finish loading in 20 s").arg(page.address.url))
    }

    WebEngineView {
        id: view

        anchors.fill: parent
        profile: page.web.newProfile()
        url: "about:blank"
        // Where the page has no colour of its own, what the element sits on shows.
        backgroundColor: page.review.canvas.backdrop ? "transparent" : page.review.canvas.background || "white"
        // A phone has two or three pixels to one of the canvas's: shown at that or less, or in a
        // picture, they are averaged, not skipped, or small text comes out ragged.
        layer.enabled: true
        layer.mipmap: true
        layer.smooth: true
        layer.textureSize: Qt.size(width * (page.look.pixelRatio || 2), height * (page.look.pixelRatio || 2))
        onLoadingChanged: {
            // Its DevTools are there once it has loaded something.
            if (!tools.active) {
                tools.url = "ws://127.0.0.1:" + page.web.devToolsPort + "/devtools/page/" + devToolsId
                tools.active = true
            }
        }
        // The page's console goes to the check, not to the app's log.
        onJavaScriptConsoleMessage: {}
        onRenderProcessTerminated: (status, code) => page.fail(qsTr("The page's process ended (exit code %1)").arg(code))
        onContextMenuRequested: request => request.accepted = true
        // Nobody is there to answer one while a round is checked.
        onJavaScriptDialogRequested: request => {
            if (page.review.session.checking) {
                request.accepted = true
                request.dialogAccept()
            }
        }
    }
}
