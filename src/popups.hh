#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

#include <memory>

namespace protoboard {

// The prototypes' popups (a Popup, Menu, Dialog or ToolTip, a ComboBox's list), each shown on
// its own prototype. Qt Quick Controls puts every open popup into the window's overlay, over
// the whole window: outside the prototype's picture, at its own scale, over the marks and
// over the next prototype too, and a modal one keeps the reviewer from the review itself.
//
// So the overlay itself sits on the canvas, at its size: what the app's QML takes from it (its
// size, `item.mapToItem(Overlay.overlay, x, y)`) is as in an app whose window is the canvas,
// wherever the stage is and at whatever scale. The popups do not stay in it: each is moved
// into a layer of its prototype as it opens. The layer has the window's coordinates, since Qt
// computes a popup's `x` and `y` as if its item's parent had them; the popup is scaled as the
// stage is by a transform of its own item, which Qt's placing does not look at.
//
// Out of the overlay, Qt no longer tells a popup of a press outside it, so what the overlay
// does with one is done here: closing by the popup's `closePolicy`, and keeping input from
// what a modal one covers. The review's own popups come the same way, into a layer over all.
class Popups : public QObject {
    Q_OBJECT

public:
    explicit Popups(QObject *parent = nullptr);
    ~Popups() override;

    // From now on shows the popups opened from inside `prototype` in `layer`. `holder` has the
    // prototype in it and the canvas's size; it and the layer are in one item of that size, and
    // the holder's place and the layer's size must matter to nothing. `overlay` is the window's.
    // A press outside a popup closes it only while the layer's `live` is true. With
    // `windowed`, the canvas is the app's whole window, at whose edges popups are kept inside.
    void host(QQuickItem *prototype, QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay);
    // The same for the popups of the review, which are in `holder`, in a layer of the window's
    // size. One with a point `wanted` is there at its parent, kept inside the window. `spare` is
    // the overlay of another window, which is never shown (Room).
    void hostOwn(QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay, QQuickItem *spare);
    // Puts the overlay on the canvas of `layer`, for what opens there next.
    void seat(QQuickItem *layer);
    // Esc, as the app gets it, when the keyboard is in a prototype that has a popup open:
    // returns whether something there took it.
    bool escape();
    // Whether the keyboard is in an open menu or list, where letters and arrows choose.
    bool choosing() const { return m_choosing; }

    bool eventFilter(QObject *window, QEvent *event) override;

signals:
    void choosingChanged();

private:
    class Behind;
    class Room;
    struct Host {
        QPointer<QQuickItem> holder;
        QPointer<QQuickItem> layer;
        QPointer<QQuickItem> base;  // the window for what is placed in it: of the canvas's size
        bool own = false;
        bool shown = false;
    };
    void watch(QQuickItem *overlay);
    void giveBack();
    void fit();
    void meet();
    const Host *hostOf(const QQuickItem *item) const;
    const Host *hostFor(const QObject *popup) const;
    void putInWindow(QObject *popup, const Host &host);
    QSizeF room() const;
    static bool isExact(const Host &host);
    static QList<Behind *> openIn(const QQuickItem *layer);
    void place();
    void settle(const Host &host, const QList<Behind *> &open, bool all, const QSizeF &size);
    void look();

private slots:
    void adopt();
    void keepHeader();

private:
    QList<Host> m_hosts;
    QPointer<QQuickItem> m_overlay;
    QPointer<QQuickItem> m_spare;
    QPointer<QQuickItem> m_ofWindow;  // what the overlay was in
    QPointer<QQuickItem> m_seat;      // the layer of the canvas it is on
    std::unique_ptr<Room> m_room;
    bool m_roomy = false;  // whether room() gave a size for the last frame
    bool m_choosing = false;
};

}  // namespace protoboard
