#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

namespace protoboard {

// The prototypes' popups (a Popup, Menu, Dialog or ToolTip, a ComboBox's list), each shown on
// its own prototype. Qt Quick Controls puts every open popup into the window's overlay, over
// the whole window: outside the prototype's picture, at its own scale, over the marks and
// over the next prototype too, and a modal one keeps the reviewer from the review itself.
//
// So the overlay itself sits with the canvas, where the app's window has its edges: what the
// app's QML takes from it (its size, `item.mapToItem(Overlay.overlay, x, y)`) is as in the app,
// wherever the stage is and at whatever scale. The popups do not stay in it: each is moved into
// a layer of its prototype as it opens. For the moment in which Qt places popups, the
// prototype goes to where it is in the app's window, at its size (go()), so that Qt has the app's
// numbers for everything. Between those, the layer has the review window's coordinates, since
// Qt computes a popup's `x` and `y` as if its item's parent had them, and the popup is shown where
// the stage has it by a transform of its own item, which Qt's placing does not look at.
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
    // prototype in it; it and the layer are in one item of the canvas's size, which is in one with
    // all that is on the stage; the holder's place and the layer's size must matter to nothing.
    // `overlay` is the window's. The layer tells by `appWindow`, a rect, where the app's
    // window is, as the canvas has it, and by `live` whether a press outside a popup may close it.
    void host(QQuickItem *prototype, QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay);
    // The same for the popups of the review, in a layer of the window's size. One with a point
    // `wanted` is there at its parent, kept inside the window.
    void hostOwn(QQuickItem *layer, QQuickItem *overlay);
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
    class Cue;
    struct Host {
        QPointer<QQuickItem> holder;
        QPointer<QQuickItem> layer;
        bool own = false;
        bool shown = false;
    };
    void watch(QQuickItem *overlay);
    void giveBack();
    void go();
    void comeBack();
    void comeBackForGood();
    bool isAway(const QQuickItem *layer) const;
    static void setLayer(QQuickItem *layer, const QMatrix4x4 &matrix);
    void toWindow();
    void meet();
    const Host *hostOf(const QQuickItem *item) const;
    const Host *hostFor(const QObject *popup) const;
    void putInWindow(QObject *popup, const Host &host);
    static QList<Behind *> openIn(const QQuickItem *layer);
    void place();
    void look();

private slots:
    void adopt();
    void fit();
    void opening();
    void opened();
    void keepHeader();

private:
    QList<Host> m_hosts;
    QPointer<QQuickItem> m_overlay;
    QPointer<QQuickItem> m_ofWindow;  // what the overlay was in
    QPointer<QQuickItem> m_seat;      // the layer of the canvas it is on
    QPointer<Cue> m_cue;
    QHash<QQuickItem *, QPointer<QObject>> m_moves;  // for go(): the transform of what a stage's canvases are in
    QList<QObject *> m_opening;  // by address only
    bool m_fitting = false;
    int m_there = 0;     // go() without comeBack() yet
    bool m_due = false;  // Qt will place some popup again before the next frame
    bool m_choosing = false;
};

}  // namespace protoboard
