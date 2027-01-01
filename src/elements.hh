#pragma once

#include <QList>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QVariantList>

class QQuickItem;

namespace protoboard {

// What of a prototype is where on its canvas, at one moment: for the reviewer to point at a part
// of it, and for a note to name that part as the state it was made on does (objecttree.hh).
//
// An element is an item written in QML of the round or the app, or a control. What Qt's own
// QML puts into a control (a button's label, its background) counts as the control, since that
// is what there is to change in the code. One that draws nothing (a layout, a MouseArea over all)
// is not found itself, only as what another is in.
class Elements {
public:
    Elements() = default;
    // Those of `prototype` on show, its open popups too. `canvas` is the item of the canvas's
    // size that has it and its popups in it.
    Elements(QObject *prototype, const QQuickItem *canvas);

    // The element drawn on top at `point` of the canvas, then what it is in, out to the prototype
    // or the popup, each {path, id, type, text, box}: `box` is [x, y, width, height], as much
    // as is on the canvas; `text` what it says, or its title, and that and `id` "" when it has none.
    // One that is gone by now has no `id`.
    QVariantList at(const QPointF &point) const;
    // What `box` of the canvas touches, each as at() has it: what is drawn and seen there, as a
    // whole, but not what all of the box is in, which it only picks parts of. The prototype itself
    // never is one.
    QVariantList within(const QRectF &box) const;

private:
    struct Element {
        QString path;
        QPointer<const QObject> object;  // for its id, slow to look up for each
        QString type, text;
        QRectF box;
        int around;  // the element it is in, -1 when none
    };
    // Something drawn, turned as it may be, and the element it counts as.
    struct Drawn {
        QPolygonF shape;
        QRectF clip;
        int element;
        bool outline;  // nothing inside its border
        int around;    // the element it is in, or a part of
    };
    struct Walk;

    // Whether `element` is in `other`, as any is in -1.
    bool isIn(int element, int other) const;
    QVariantMap described(const Element &element) const;

    QList<Element> m_elements;  // one before what is in it
    QList<Drawn> m_drawn;  // as painted: the last is on top
};

// Where the object at `path` of `prototype` is written, as "<file>:<line>", a file on disk by its
// path and else by its URL; for one of Qt's own, where what it is in is. "" when nothing says.
QString sourceOf(QObject *prototype, const QString &path);

}  // namespace protoboard
