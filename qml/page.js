// Runs in every page of a review before the page's own scripts (WebPage.qml): the page's
// `protoboard`, and what the window asks of the page, in `__protoboard`. `start` is
// {run, look, content}: which load this is, the round's `web` settings, and the scenario on
// show as {scenario, properties, data, sources}.
//
// A state (capture(), restore()) has the form of a QML prototype's (uistate.hh): the elements
// of the page by path, a CSS selector, with " >>> " into a shadow root.
(function (start) {
    "use strict"
    if (window.top !== window)
        return
    const post = window.protoboardHost
    delete window.protoboardHost
    const tell = message => post(JSON.stringify(Object.assign({ run: start.run }, message)))
    const opened = location.href
    const listeners = []
    const responders = {}
    let appState = null
    let content = start.content

    window.protoboard = Object.freeze({
        // The scenario on show: its id, its `properties` and `data` as round.json has them (with
        // the reviewer's values in Custom), and what it feeds each source.
        get scenario() { return content.scenario },
        get properties() { return content.properties },
        get data() { return content.data },
        get sources() { return content.sources },
        // Calls `listener(protoboard)` when any of them changes, in place of loading the page anew.
        onChange(listener) {
            listeners.push(listener)
            tell({ type: "live" })
        },
        // What requests for the source `name` get, when that is not the source's data itself:
        // `responder(data, request)` returns the body, or a promise of it. `request` is
        // {url, method, body}.
        respond(name, responder) {
            responders[name] = responder
            tell({ type: "responds", source: name })
        },
        // What a note should remember of the page beyond its elements: `get()` returns it, as
        // JSON can hold it, and `set(value)` puts the page back into it.
        state(get, set) { appState = { get: get, set: set } }
    })

    // What an iPhone has and the browser does not emulate.
    if (start.look.touch)
        Object.defineProperty(Navigator.prototype, "maxTouchPoints", { get: () => 5, configurable: true })
    if (start.look.standalone !== undefined)
        Object.defineProperty(Navigator.prototype, "standalone", { get: () => start.look.standalone, configurable: true })
    if (start.look.standalone) {
        const ask = window.matchMedia.bind(window)
        window.matchMedia = query => {
            const list = ask(query)
            const mode = /^\s*\(\s*display-mode\s*:\s*([\w-]+)\s*\)\s*$/.exec(query)
            if (mode)
                Object.defineProperty(list, "matches", { get: () => mode[1] === "standalone" })
            return list
        }
    }

    // --- Elements by path

    const into = " >>> "
    function nameOf(element, root) {
        if (element.id && root.querySelectorAll("#" + CSS.escape(element.id)).length === 1)
            return "#" + CSS.escape(element.id)
        const tag = element.localName
        const alike = element.parentNode ? Array.from(element.parentNode.children).filter(e => e.localName === tag) : []
        return CSS.escape(tag) + (alike.length > 1 ? ":nth-of-type(" + (alike.indexOf(element) + 1) + ")" : "")
    }
    // The path of what is called `name` in the element at `path`: an id starts anew in its root.
    const under = (path, name) => name.startsWith("#") ? path.slice(0, path.lastIndexOf(into) + 1 ? path.lastIndexOf(into) + into.length : 0) + name
                                                       : path + " > " + name
    function pathOf(element) {
        if (element === document.body)
            return "body"
        const root = element.getRootNode()
        const name = nameOf(element, root)
        return element.parentElement ? under(name.startsWith("#") && root === document ? "" : pathOf(element.parentElement), name)
                                     : pathOf(root.host) + into + name
    }
    // Calls `visit(element, path)` for every element drawn, those of open shadow roots too.
    function walk(visit) {
        const below = (element, path, root) => {
            visit(element, path)
            if (element.localName === "svg")
                return
            const inner = element.shadowRoot
            if (inner) {
                for (const child of inner.children)
                    below(child, path + into + nameOf(child, inner), inner)
            }
            for (const child of element.children)
                below(child, under(path, nameOf(child, root)), root)
        }
        if (document.body)
            below(document.body, "body", document)
    }
    function find(path) {
        let root = document, element = null
        for (const part of path.split(into)) {
            // A shadow root has no element of its own to start from.
            const steps = part.split(" > ")
            element = root === document || steps[0].startsWith("#") ? root.querySelector(steps[0])
                                                                    : Array.from(root.children).find(e => e.matches(steps[0])) || null
            for (const step of steps.slice(1))
                element = element && Array.from(element.children).find(e => e.matches(step)) || null
            if (!element)
                return null
            root = element.shadowRoot || root
        }
        return element
    }

    // --- What a note remembers of the page

    const speaking = new Set(["a", "button", "canvas", "dialog", "iframe", "img", "input", "meter", "progress", "select", "svg", "textarea", "video"])
    const isField = e => e.localName === "input" || e.localName === "textarea" || e.localName === "select"
    const isToggle = e => e.localName === "input" && (e.type === "checkbox" || e.type === "radio")
    const opens = e => e.localName === "details" || e.localName === "dialog"
    function textOf(element) {
        let text = ""
        for (const node of element.childNodes) {
            if (node.nodeType === Node.TEXT_NODE)
                text += node.data
        }
        return text.replace(/\s+/g, " ").trim()
    }
    function seen(element, box) {
        return box.width > 0 && box.height > 0 && box.right > 0 && box.bottom > 0 && box.left < innerWidth && box.top < innerHeight
            && element.checkVisibility({ opacityProperty: true, visibilityProperty: true })
    }
    // A box of the page as [x, y, width, height] in canvas pixels, as a note's coordinates are. A
    // page wider than the screen (one that sets no viewport), or pinched, is drawn scaled.
    function onCanvas(box) {
        const view = window.visualViewport
        return [box.x - view.offsetLeft, box.y - view.offsetTop, box.width, box.height].map(v => Math.round(v * view.scale * 10) / 10)
    }
    // What there is to say of an element, or null: `box` only when it is on the screen.
    function describe(element) {
        const values = {}
        const text = textOf(element)
        if (text)
            values.text = text.slice(0, 120)
        const label = element.getAttribute("aria-label")
        if (label)
            values.label = label
        if (element.getAttribute("role"))
            values.role = element.getAttribute("role")
        if (isToggle(element))
            values.checked = element.checked
        else if (isField(element) && element.type !== "password" && element.type !== "file")
            values.value = element.value
        if (opens(element))
            values.open = element.open
        if ((element.scrollTop || element.scrollLeft) && element !== document.scrollingElement)
            values.scroll = [element.scrollLeft, element.scrollTop]
        if (Object.keys(values).length === 0 && !speaking.has(element.localName) && !element.id)
            return null
        const box = element.getBoundingClientRect()
        if (seen(element, box))
            values.box = onCanvas(box)
        // Out of sight, only what restoring needs.
        else if (!("value" in values || "checked" in values || "open" in values || "scroll" in values))
            return null
        return values
    }
    function capture() {
        const objects = {}
        walk((element, path) => {
            const values = describe(element)
            if (values)
                objects[path] = values
        })
        const page = { url: location.href, document: opened, title: document.title, size: [innerWidth, innerHeight],
                       scroll: [Math.round(scrollX), Math.round(scrollY)] }
        if (appState) {
            try {
                page.app = JSON.parse(JSON.stringify(appState.get()))
            } catch (error) {
                console.error("protoboard.state: " + error)
            }
        }
        return { format: "protoboard-state/1", page: page, objects: objects }
    }

    // The element drawn at (x, y) of the canvas and then what it is in, out to the body, each as
    // Elements::at() has a QML prototype's; a drawing (svg) as one.
    function at(x, y) {
        const view = window.visualViewport
        const place = [x / view.scale + view.offsetLeft, y / view.scale + view.offsetTop]
        let element = deepest(...place)
        const chain = []
        while (element && element !== document.documentElement) {
            element = element.ownerSVGElement || element
            const shown = common(element.getBoundingClientRect(), viewport())
            if (shown)
                chain.push(named(element, shown))
            element = element.parentElement || element.getRootNode().host
        }
        return chain
    }

    // What `box` of the canvas, [x, y, width, height], touches, each as at() has it: what is drawn
    // and seen there, as a whole, but not what all of the box is in, which it only picks parts of
    // (Elements::within()).
    function within(x, y, width, height) {
        const view = window.visualViewport
        const box = new DOMRect(x / view.scale + view.offsetLeft, y / view.scale + view.offsetTop, width / view.scale, height / view.scale)
        const found = []
        const look = (element, clip) => {
            const style = getComputedStyle(element)
            if (style.display === "none" || style.opacity === "0")
                return
            // What is fixed is not cut by what it is in.
            const room = style.position === "fixed" ? viewport() : clip
            const own = element.getBoundingClientRect()
            const shown = common(own, room)
            const part = shown && common(shown, box)
            const whole = shown && shown.left <= box.left + 0.5 && shown.top <= box.top + 0.5
                && shown.right >= box.right - 0.5 && shown.bottom >= box.bottom - 0.5
            if (part && !whole && draws(element, style) && showsIn(element, part)) {
                found.push(named(element, common(own, viewport())))
                return
            }
            if (element.localName === "svg")
                return
            const left = style.overflow === "visible" || style.display === "contents" ? room : shown
            for (const child of left ? [...(element.shadowRoot ? element.shadowRoot.children : []), ...element.children] : [])
                look(child, left)
        }
        for (const element of document.body.children)
            look(element, viewport())
        return found
    }
    function viewport() { return new DOMRect(0, 0, innerWidth, innerHeight) }
    // What two boxes of the page share, null when nothing.
    function common(a, b) {
        const left = Math.max(a.left, b.left), top = Math.max(a.top, b.top)
        const width = Math.min(a.right, b.right) - left, height = Math.min(a.bottom, b.bottom) - top
        return width > 0 && height > 0 ? new DOMRect(left, top, width, height) : null
    }
    function named(element, shown) {
        return { path: pathOf(element), id: element.id, type: element.localName,
                 text: (textOf(element) || element.getAttribute("aria-label") || element.getAttribute("alt") || "").slice(0, 120),
                 box: onCanvas(shown) }
    }
    // Whether there is something of the element itself to see, not only what is in it.
    function draws(element, style) {
        if (style.visibility !== "visible")
            return false
        return speaking.has(element.localName) || textOf(element) !== "" || style.backgroundImage !== "none" || style.boxShadow !== "none"
            || !/^rgba\(.*, 0\)$|\/ 0\)$/.test(style.backgroundColor)
            || ["Top", "Right", "Bottom", "Left"].some(side => parseFloat(style["border" + side + "Width"]) > 0)
    }
    // The element at a point of the page, in whatever shadow roots that is.
    function deepest(x, y) {
        let element = document.elementFromPoint(x, y)
        for (let inner = element; inner && inner.shadowRoot;) {
            inner = inner.shadowRoot.elementFromPoint(x, y)
            if (inner === element)
                break
            element = inner || element
        }
        return element
    }
    // Whether the element is not hidden in all of `part` by another, as a dialog does the page.
    function showsIn(element, part) {
        const isIn = (inner, outer) => {
            while (inner && inner !== outer)
                inner = inner.parentElement || inner.getRootNode().host
            return inner === outer
        }
        const spots = [[0.5, 0.5], [0.05, 0.05], [0.95, 0.05], [0.05, 0.95], [0.95, 0.95]]
        return spots.some(([x, y]) => {
            const top = deepest(part.left + x * part.width, part.top + y * part.height)
            return top && (isIn(top, element) || isIn(element, top))
        })
    }

    // Frameworks keep a field's value themselves: they hear of another only from its events, and
    // some only when it was not set through the element's own property.
    function give(element, value) {
        const own = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(element), "value")
        own.set.call(element, value)
        element.dispatchEvent(new Event("input", { bubbles: true, composed: true }))
        element.dispatchEvent(new Event("change", { bubbles: true, composed: true }))
    }
    // Puts back what differs. Returns how much that was.
    function apply(state) {
        let changed = 0
        for (const path in state.objects) {
            const was = state.objects[path]
            if (!("value" in was || "checked" in was || "open" in was || "scroll" in was))
                continue
            const element = find(path)
            if (!element)
                continue
            if ("checked" in was && element.checked !== was.checked && (was.checked || element.type === "checkbox")) {
                element.click()
                changed++
            }
            if ("value" in was && element.value !== was.value) {
                give(element, was.value)
                changed++
            }
            if ("open" in was && element.open !== was.open) {
                if (element.localName === "details")
                    element.open = was.open
                else if (was.open)
                    element.showModal()
                else
                    element.close()
                changed++
            }
            if ("scroll" in was && (Math.abs(element.scrollLeft - was.scroll[0]) > 1 || Math.abs(element.scrollTop - was.scroll[1]) > 1)) {
                element.scrollTo({ left: was.scroll[0], top: was.scroll[1], behavior: "instant" })
                changed++
            }
        }
        const [x, y] = state.page.scroll
        if (Math.abs(scrollX - x) > 1 || Math.abs(scrollY - y) > 1) {
            window.scrollTo({ left: x, top: y, behavior: "instant" })
            changed++
        }
        return changed
    }
    // What was on the screen in `state` and is not now, or says something else, or the other way
    // round, as a reader would call it; of what is inside something else that is listed, nothing.
    // A number alone may differ: a clock goes on.
    function differing(state) {
        const now = capture().objects
        const boxed = objects => Object.keys(objects).filter(path => objects[path].box)
        const wording = values => (values.text || "").replace(/\d+/g, "0")
        const gone = boxed(state.objects)
            .filter(path => !(now[path] && now[path].box) || wording(now[path]) !== wording(state.objects[path])).map(path => [path, state.objects[path]])
        const added = boxed(now).filter(path => !(state.objects[path] && state.objects[path].box)).map(path => [path, now[path]])
        const all = gone.concat(added)
        const paths = all.map(entry => entry[0])
        return all.filter(([path]) => !paths.some(other => other !== path && path.startsWith(other + " ")))
            .slice(0, 6).map(([path, values]) => {
                const tag = path.split(/ > | >>> /).pop().replace(/:nth-of-type.*$/, "")
                const says = values.text || values.label
                return says ? tag + " “" + says.slice(0, 30) + "”" : tag
            })
    }
    let restoring = 0
    // Puts the page back into `state`, over a second at most: what it then builds or fetches comes
    // later. Resolves to {missing}, as differing() has them, or to {go}, when the page shown then
    // was another document: the window opens that address and asks again, with `there`.
    async function restore(state, there) {
        const mine = ++restoring
        if (!there && state.page.document !== opened)
            return { go: state.page.url }
        if (appState && state.page.app !== undefined)
            await appState.set(state.page.app)
        if (state.page.url !== location.href && new URL(state.page.url).origin === location.origin) {
            const from = location.href
            history.pushState(history.state, "", state.page.url)
            dispatchEvent(new PopStateEvent("popstate", { state: history.state }))
            dispatchEvent(new HashChangeEvent("hashchange", { oldURL: from, newURL: state.page.url }))
        }
        let quiet = 0
        for (let pass = 0; pass < 12 && quiet < 2 && mine === restoring; pass++) {
            quiet = apply(state) > 0 || differing(state).length > 0 ? 0 : quiet + 1
            await new Promise(resolve => setTimeout(resolve, 80))
        }
        return { missing: mine === restoring ? differing(state) : [] }
    }

    window.__protoboard = Object.freeze({
        capture: capture,
        at: at,
        within: within,
        restore: restore,
        // The same state once more, at once; nothing after that.
        again(state) {
            restoring++
            apply(state)
        },
        async update(next) {
            content = next
            for (const listener of listeners)
                await listener(window.protoboard)
            await painted()
        },
        async respond(name, request) { return JSON.stringify(await responders[name](content.sources[name], request)) }
    })

    // --- What the window hears of the page

    // Two frames on, what was changed last has been drawn. A page out of sight draws none.
    function painted() {
        return new Promise(resolve => {
            setTimeout(resolve, 400)
            requestAnimationFrame(() => requestAnimationFrame(resolve))
        })
    }
    addEventListener("load", async () => {
        await document.fonts.ready
        await painted()
        const entry = performance.getEntriesByType("navigation")[0]
        tell({ type: "ready", status: entry ? entry.responseStatus : 0 })
    })
    const takesText = e => e && (e.isContentEditable || e.localName === "textarea" || e.localName === "select"
        || (e.localName === "input" && !/^(button|checkbox|color|file|image|radio|range|reset|submit)$/.test(e.type)))
    addEventListener("focusin", event => tell({ type: "typing", typing: !!takesText(event.composedPath()[0]) }), true)
    addEventListener("focusout", () => tell({ type: "typing", typing: false }), true)
})
