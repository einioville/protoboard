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
// Qt goes on placing it as if it were in the overlay, and the app's QML reads `x` and `y` that
// say so. For both to hold, the layer's coordinates are the window's wherever the stage is and
// at whatever scale, and what is shown elsewhere or smaller is so by a transform of the
// popup's own item, which Qt's placing does not look at.
//
// Out of the overlay, Qt no longer tells a popup of a press outside it, so what the overlay
// does with one is done here: closing by the popup's `closePolicy`, and keeping input from
// what a modal one covers.
class Popups : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    // From now on shows the popups opened from inside `prototype` in `layer`. `holder` is an
    // item with the prototype in it, and the layer's sibling in an item of the canvas's size;
    // the sizes of the two must matter to nothing. `overlay` is the window's. A press outside
    // a popup closes it only while the layer's `live` is true.
    void host(QQuickItem *prototype, QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay);
    // Esc, as the app gets it, when the keyboard is in a prototype that has a popup open:
    // returns whether something there took it.
    bool escape();
    // Whether the keyboard is in an open menu or list, where letters and arrows choose.
    bool choosing() const { return m_choosing; }

signals:
    void choosingChanged();

private:
    struct Host {
        QPointer<QQuickItem> prototype;
        QPointer<QQuickItem> holder;
        QPointer<QQuickItem> layer;
        bool shown = false;
    };
    const Host *hostOf(const QQuickItem *item) const;
    QQuickItem *layerOf(const QObject *popup) const;
    void adopt();
    void place();
    void look();

private slots:
    void keepHeader();

private:
    QList<Host> m_hosts;
    QPointer<QQuickItem> m_overlay;
    bool m_choosing = false;
};

}  // namespace protoboard
