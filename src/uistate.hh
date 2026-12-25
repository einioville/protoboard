#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>

namespace protoboard {

// The state of a prototype on the stage, as the properties of every object in it: taken
// when a note is made, so the prototype can be put back as it was when the note is opened.
//
// A state is {format, objects}: by each object's path from the prototype's root ("" the
// root, "car/camera": an id where it has one, else its type), the values of its writable
// properties. What is not a property of an object in the prototype's own tree is not in it:
// a singleton's, or what a C++ item or a JavaScript closure keeps to itself.
//
// A web page's state has the same form, with the elements for objects and a `page` beside
// them, but the page itself writes and restores it (page.js).
class UiState : public QObject {
    Q_OBJECT

public:
    explicit UiState(QObject *parent = nullptr);

    static QJsonObject capture(QObject *root);
    // A state as the JSON text of its file: an object of the prototype to a line, so one is
    // found by its path without reading the rest.
    static QByteArray toText(const QJsonObject &state);

    // Puts `root` back into `state`: what can be written is at once, and what follows from
    // it (a page a Loader then builds, a layout) over the next few frames.
    void restore(QObject *root, const QJsonObject &state);
    // The same state once more, at once: for what moved since on its own.
    void again();
    void forget();

signals:
    // Restoring is done, but for these: what was on show then and is not there now, and what is
    // on show now and was not there then, by path (a page pushed on a StackView, a row of a
    // ListModel). No property says how to make them, so the prototype is not quite as it was.
    void restored(const QStringList &missing);

private:
    void follow();

    QPointer<QObject> m_root;
    QJsonObject m_state;
    QTimer m_timer;
    int m_passes = 0;
    int m_quiet = 0;
};

}  // namespace protoboard
