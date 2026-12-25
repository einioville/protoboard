import QtQuick
import QtWebSockets

// The DevTools of one page: commands to it, answered in turn, and its events.
WebSocket {
    id: tools

    // The command sent last, and what waits for an answer, by the command's number.
    property int last: 0
    property var waiting: ({})

    signal event(string method, var params)

    // Sends a command; `then`, if given, gets its result, or {failure} with why there is none.
    function send(method, params, then) {
        const id = ++last
        if (then)
            waiting[id] = then
        sendTextMessage(JSON.stringify({ id: id, method: method, params: params || {} }))
    }
    // Has the page work out `expression`; `then` gets its value, a promise's once it has one.
    function evaluate(expression, then) {
        send("Runtime.evaluate", { expression: expression, returnByValue: true, awaitPromise: true }, answer => {
            if (then)
                then(answer.result && !answer.exceptionDetails ? answer.result.value : undefined, answer)
        })
    }

    onTextMessageReceived: message => {
        const answer = JSON.parse(message)
        if (answer.id === undefined) {
            event(answer.method, answer.params)
            return
        }
        const then = waiting[answer.id]
        delete waiting[answer.id]
        if (then)
            then(answer.error ? { failure: answer.error.message } : answer.result)
        else if (answer.error)
            console.warn("protoboard: DevTools: " + answer.error.message)
    }
}
