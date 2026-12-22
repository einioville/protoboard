#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

namespace protoboard {

// The prototypes' popups (a Popup, Menu, Dialog or ToolTip, a ComboBox's list), each shown on
// its own prototype. Qt Quick Controls puts every open popup into the window's overlay, over
// the whole window: outside the prototype's picture, at its own scale, over the marks and
// over the next prototype too, and a modal one keeps the reviewer from the review itself.
// Here one is moved into a layer of its prototype as soon as it opens.
//
// Out of the overlay, Qt no longer tells a popup of a press outside it, so what the overlay
// does with one is done here: closing by the popup's `closePolicy`, and keeping input from
// what a modal one covers.
class Popups : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // From now on shows the popups opened from inside `prototype` in `layer`: an item of the
    // overlay's size, centred on the prototype, so a popup is placed (kept inside the window,
    // flipped, centred on the overlay) as if the prototype were in the middle of the app's
    // window. `overlay` is that window's. A press outside a popup closes it only while the
    // layer's `live` is true.
    void host(QQuickItem *prototype, QQuickItem *layer, QQuickItem *overlay);
    // What Esc does in the app: closes the popup of `layer` that has the keyboard, if its
    // policy says so. Returns whether it did.
    bool escape(const QQuickItem *layer) const;

private:
    struct Host {
        QPointer<QQuickItem> prototype;
        QPointer<QQuickItem> layer;
    };
    void adopt();
    void place();
    QQuickItem *layerOf(const QObject *popup) const;

    QList<Host> m_hosts;
    QPointer<QQuickItem> m_overlay;
};

}  // namespace protoboard
