#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

#include <optional>

namespace protoboard {

// Where a popup whose `parent` is the window has its place from, as far as that can be told when
// it opens: an item of the prototype, by its place in the window, or the window itself, along
// each axis by its middle (0), its left or top edge (-1) or the other (1). It stays with the
// popup, and in a state of its prototype (UiState), for when it opens again after it was
// dragged somewhere else.
struct PopupPlace {
    bool atItem = false;
    int sideX = 0;
    int sideY = 0;

    static std::optional<PopupPlace> of(const QObject *popup);
    void keepWith(QObject *popup) const;
};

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
    // a popup closes it only while the layer's `live` is true. With `windowed`, the canvas is
    // the app's whole window, and its edges are what popups are placed by.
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
    PopupPlace placeOf(QObject *popup, const QQuickItem *item, const QQuickItem *layer);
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
