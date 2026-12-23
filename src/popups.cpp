#include "popups.hh"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <tuple>
#include <utility>

namespace protoboard {

namespace {

// QQuickPopup::ClosePolicyFlag and Popup.Item, whose header is not public. A popup that closes
// on a release outside closes on the press here: only an item that keeps the press is told of
// the release, and this one passes it on.
constexpr int kCloseOutside = 0x01 | 0x04;
constexpr int kCloseOutsideParent = 0x02 | 0x08;
constexpr int kItemPopup = 0;

bool isPopup(const QObject *object) { return object && object->inherits("QQuickPopup"); }

void close(QObject *popup) { QMetaObject::invokeMethod(popup, popup->inherits("QQuickDialog") ? "reject" : "close"); }

bool holds(const QQuickItem *item, const QPointF &scene) { return item && item->contains(item->mapFromScene(scene)); }

bool has(const QQuickItem *item, const QQuickItem *descendant) {
    return item && descendant && (item == descendant || item->isAncestorOf(descendant));
}

QQuickItem *parentOf(const QObject *popup) { return popup->property("parent").value<QQuickItem *>(); }
QQuickItem *centreOf(const QObject *popup) {
    return QQmlProperty(const_cast<QObject *>(popup), QStringLiteral("anchors.centerIn")).read().value<QQuickItem *>();
}

// A transform for a popup's item, "Matrix4x4" having no public class.
std::unique_ptr<QObject> newTransform(const QQuickItem *item) {
    QQmlEngine *engine = qmlEngine(item);
    if (!engine) {
        return nullptr;
    }
    QQmlComponent component(engine);
    component.setData("import QtQuick\nMatrix4x4 {}", QUrl());
    return std::unique_ptr<QObject>(component.create());
}

// `rect`, where an open popup is on a canvas that is the app's whole window, as Qt would have it
// at the edges of that window: what QQuickPopupPositioner does, but for making one that is
// larger than the window smaller, which only it can.
QRectF keptInside(const QObject *popup, const QQuickItem *around, const QQuickItem *canvas, QRectF rect) {
    const bool list = around && around->inherits("QQuickComboBox");
    const bool tip = popup->inherits("QQuickToolTip");
    const bool submenu = popup->inherits("QQuickMenu") && popup->property("cascade").toBool() && isPopup(popup->parent())
        && popup->parent()->inherits("QQuickMenu");
    const auto along = [](double at, double size, double room, bool flips, double from, double to, double before, double after) {
        constexpr double kSame = 1e-3;  // what went through the stage's scale and back
        const double low = std::max(0.0, before), high = room - std::max(0.0, after);
        const auto inside = [&](double start) { return std::min(start + size, high) - std::max(start, low); };
        if (flips && (at < low - kSame || at + size > high + kSame)) {
            if (const double flipped = from + to - at - size; inside(flipped) > inside(at) + kSame) {
                at = flipped;
            }
        }
        if ((flips || after >= 0) && at + size > high) {
            at = high - size;
        }
        if ((flips || before >= 0) && at < low) {
            at = low;
        }
        return at;
    };
    const QRectF at = around ? canvas->mapRectFromItem(around, QRectF(QPointF(), around->size())) : QRectF(QPointF(), canvas->size());
    const auto margin = [&](const char *name) { return popup->property(name).toDouble(); };
    rect.moveTo(along(rect.x(), rect.width(), canvas->width(), submenu || tip, at.left(), at.right(), margin("leftMargin"), margin("rightMargin")),
                along(rect.y(), rect.height(), canvas->height(), list || tip, at.top(), at.bottom(), margin("topMargin"), margin("bottomMargin")));
    return rect;
}

}  // namespace

// Under one open popup and over all else of the prototype: what the overlay does with input
// that did not go into the popup. Gone when the popup's own item leaves the layer.
class Popups::Behind : public QQuickItem {
public:
    Behind(QObject *popup, QQuickItem *popupItem, QQuickItem *layer, const QQuickItem *base)
        : QQuickItem(layer), m_popup(popup), m_item(popupItem), m_base(base), m_own(!base) {
        setAcceptedMouseButtons(Qt::AllButtons);
        // As far as the stage is seen, which clips it.
        setPosition(QPointF(-kFar, -kFar));
        setSize(QSizeF(2 * kFar, 2 * kFar));
        connect(popup, &QObject::destroyed, this, &QObject::deleteLater);
        const auto *header = popup->property("header").value<QQuickItem *>();
        m_headerShown = header && header->isVisible();
    }
    ~Behind() override { unturn(); }

    QObject *popup() const { return m_popup; }
    QQuickItem *item() const { return m_item; }
    bool headerShown() const { return m_headerShown; }
    bool isDimmed() const { return m_dimmer && m_dimmer->parentItem() == parentItem(); }

    // Takes in what dims the rest, to go right under the popup's item.
    void dimWith(QQuickItem *dimmer) {
        m_dimmer = dimmer;
        dimmer->setParentItem(parentItem());
        if (m_item->parentItem() == parentItem()) {
            dimmer->stackBefore(m_item);
        }
    }

    // To be called once the popup's item is in the layer.
    void leaveWithPopup() {
        // Qt gives the item the focus of the scope it is in, which in the overlay is the window's.
        // Taking the keyboard may tell of the focus again.
        connect(m_item, &QQuickItem::focusChanged, this, [this, taking = false]() mutable {
            if (!taking && m_item && m_item->isVisible() && m_item->hasFocus() && !m_item->hasActiveFocus()) {
                taking = true;
                m_item->forceActiveFocus(Qt::PopupFocusReason);
                taking = false;
            }
        });
        connect(m_item, &QQuickItem::parentChanged, this, [this] {
            setVisible(false);
            unturn();
            // Later, once Qt has given the keyboard to the next popup of its overlay, which
            // has none, and so to nobody.
            QMetaObject::invokeMethod(this, [this] {
                passKeyboard();
                deleteLater();
            }, Qt::QueuedConnection);
        });
    }

    // Whether it is placed in the window, as the canvas is it, rather than at an item.
    bool isInWindow() const { return m_base && parentOf(m_popup) == m_base; }
    bool isCentred(const QQuickItem *overlay) const { return centreOf(m_popup) == overlay; }
    // Where one of the review's own is to be, at its parent.
    QVariant wanted() const { return m_own ? m_popup->property("wanted") : QVariant(); }
    // Whether Qt, placing it at an item, would keep it within the edges of an overlay that are
    // elsewhere for it.
    bool isAtItem(const QQuickItem *overlay) const { return !isInWindow() && !isCentred(overlay) && !wanted().isValid(); }

    // Whether Qt has placed it, or it has changed its size, since rest().
    bool isAstray() const { return !m_item || m_rest != restOf(m_item); }
    void rest() { m_rest = restOf(m_item); }

    // Shows the popup where and as large as `canvas` has what it is for. Its item's own position
    // is where that is in the window. `edges`: the canvas is a window whose edges Qt does not
    // know of. Returns whether that changed anything.
    bool show(const QQuickItem *canvas, const QQuickItem *overlay, bool edges) {
        if (!m_popup || !m_item) {
            return false;
        }
        // Only for a modal one: whether it takes an event or not, no item beside it gets any
        // hover, and a tooltip would lose the button it is for.
        if (const bool modal = m_popup->property("modal").toBool(); modal != acceptHoverEvents()) {
            setAcceptHoverEvents(modal);
        }
        const QPointF origin = canvas->mapToScene(QPointF());
        const double scale = canvas->mapToScene(QPointF(1, 0)).x() - origin.x();
        const QPointF position = m_item->position();
        // On the canvas, at its size.
        QRectF rect(QPointF(), m_item->size() * m_item->scale());
        const QQuickItem *around = parentOf(m_popup);
        if (isCentred(overlay)) {
            rect.moveCenter(QPointF(qRound(canvas->width() / 2), qRound(canvas->height() / 2)));
        } else if (const QVariant at = wanted(); at.isValid() && around) {
            rect.moveTo(canvas->mapFromItem(around, at.toPointF()));
            rect = keptInside(m_popup, around, canvas, rect);
        } else if (isInWindow()) {
            rect.moveTo(position);
            if (m_popup->inherits("QQuickDrawer")) {
                const double out = m_popup->property("position").toDouble();
                const int edge = m_popup->property("edge").toInt();
                if (edge == Qt::RightEdge) {
                    rect.moveLeft(canvas->width() - out * rect.width());
                } else if (edge == Qt::BottomEdge) {
                    rect.moveTop(canvas->height() - out * rect.height());
                }
            } else {
                rect = keptInside(m_popup, nullptr, canvas, rect);
            }
        } else if (const QQuickItem *centre = centreOf(m_popup)) {
            // Not from where Qt has it, which is never past the window's left or top.
            rect.moveCenter(canvas->mapFromItem(centre, QPointF(qRound(centre->width() / 2), qRound(centre->height() / 2))));
        } else {
            rect.moveTo((position - origin) / scale);
        }
        if (edges && isAtItem(overlay)) {
            rect = keptInside(m_popup, around, canvas, rect);
        }
        const QPointF shift = origin + rect.topLeft() * scale - position;
        // Qt gives the dimmer the overlay's size: it is for all that is seen.
        if (m_dimmer) {
            const QRectF all = QRectF(QPointF(), window() ? QSizeF(window()->size()) : QSizeF()).united(QRectF(origin, canvas->size() * scale));
            m_dimmer->setPosition(all.topLeft());
            m_dimmer->setSize(all.size());
        }
        QMatrix4x4 matrix;
        matrix.translate(float(shift.x()), float(shift.y()));
        matrix.scale(float(scale), float(scale));
        return turn(matrix);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        const QPointF at = event->scenePosition();
        event->setAccepted(blocks(at));
        if (!m_popup || holds(m_item, at) || !live()) {
            return;
        }
        // A drawer may be one the user cannot close.
        if (const QVariant interactive = m_popup->property("interactive"); interactive.isValid() && !interactive.toBool()) {
            return;
        }
        const int policy = m_popup->property("closePolicy").toInt();
        if ((policy & kCloseOutside) || ((policy & kCloseOutsideParent) && !isInWindow() && !holds(parentOf(m_popup), at))) {
            close(m_popup);
        }
    }
    void wheelEvent(QWheelEvent *event) override { event->setAccepted(blocks(event->scenePosition())); }

private:
    static std::tuple<QPointF, QSizeF, qreal> restOf(const QQuickItem *item) {
        return item ? std::tuple(item->position(), item->size(), item->scale()) : std::tuple(QPointF(), QSizeF(), qreal(0));
    }
    bool turn(const QMatrix4x4 &matrix) {
        if (matrix == m_matrix) {
            return false;
        }
        if (!m_transform) {
            m_transform = newTransform(m_item);
            if (!m_transform || !QQmlListReference(m_item, "transform").append(m_transform.get())) {
                return false;
            }
        }
        m_matrix = matrix;
        m_transform->setProperty("matrix", matrix);
        return true;
    }
    // The item is only moved out of the overlay while it is open: opened again, it starts there.
    void unturn() {
        m_transform.reset();
        m_matrix = QMatrix4x4();
    }
    // From a popup that closed to the one under it (a submenu's menu), if Qt has left it with
    // the prototype or with nobody.
    void passKeyboard() {
        const QQuickItem *layer = parentItem();
        const QQuickItem *holder = window() ? window()->activeFocusItem() : nullptr;
        if (!layer || (holder && !holder->isAncestorOf(this) && !has(layer->parentItem(), holder))) {
            return;
        }
        const QList<QQuickItem *> siblings = layer->childItems();
        for (auto it = siblings.crbegin(); it != siblings.crend(); ++it) {
            const QObject *popup = (*it)->QObject::parent();
            if (isPopup(popup) && popup->property("focus").toBool()) {
                (*it)->forceActiveFocus(Qt::PopupFocusReason);
                return;
            }
        }
    }
    // What a popup's own items leave of a press on it goes no further, and nothing passes a
    // modal one.
    bool blocks(const QPointF &scene) const { return holds(m_item, scene) || (m_popup && m_popup->property("modal").toBool()); }
    bool live() const { return parentItem() && parentItem()->property("live").toBool(); }

    static constexpr qreal kFar = 10000;
    QPointer<QObject> m_popup;
    QPointer<QQuickItem> m_item;
    QPointer<QQuickItem> m_dimmer;
    const QPointer<const QQuickItem> m_base;
    const bool m_own;
    std::tuple<QPointF, QSizeF, qreal> m_rest;
    std::unique_ptr<QObject> m_transform;
    QMatrix4x4 m_matrix;
    bool m_headerShown = false;
};

QList<Popups::Behind *> Popups::openIn(const QQuickItem *layer) {
    QList<Behind *> open;
    for (QQuickItem *child : layer->childItems()) {
        if (auto *behind = dynamic_cast<Behind *>(child); behind && behind->isVisible() && behind->popup() && behind->item()) {
            open << behind;
        }
    }
    return open;
}

namespace {

// Gives the items, which are on one canvas, the window's coordinates. Returns whether they did
// not have them.
bool toWindow(std::initializer_list<QQuickItem *> items) {
    bool moved = false;
    for (QQuickItem *item : items) {
        if (const QQuickItem *canvas = item ? item->parentItem() : nullptr) {
            const QPointF position = canvas->mapFromScene(QPointF());
            const double scale = canvas->mapFromScene(QPointF(1, 0)).x() - position.x();
            if (item->position() != position || item->scale() != scale) {
                item->setPosition(position);
                item->setScale(scale);
                moved = true;
            }
        }
    }
    return moved;
}

// Have Qt place anew the open popups for what is in the item: it does whenever an item they are
// in changes its geometry. Nothing goes by the place of the first or the size of the second (a
// binding would, signals blocked or not).
void nudge(QQuickItem *item) {
    const qreal x = item->x();
    item->setX(x + 1);
    item->setX(x);
}
void nudgeSize(QQuickItem *item) {
    const qreal width = item->width();
    item->setWidth(width + 1);
    item->setWidth(width);
}

}  // namespace

// Has Qt place popups within `size` instead of the overlay's own while it lives. Qt finds the
// overlay by a property of the window, and so for a moment a spare one, of a window never shown:
// given another size itself, everything bound to it would look again.
class Popups::Room {
public:
    Room(const QQuickItem *overlay, QQuickItem *spare, const QSizeF &size) : m_window(overlay->window()) {
        const QVariant other = spare && spare->window() ? spare->window()->property(kOverlay) : QVariant();
        m_overlay = m_window ? m_window->property(kOverlay) : QVariant();
        if (m_overlay.isValid() && other.isValid()) {
            spare->setSize(size);
            m_window->setProperty(kOverlay, other);
        }
    }
    ~Room() {
        if (m_window && m_overlay.isValid()) {
            m_window->setProperty(kOverlay, m_overlay);
        }
    }
    Q_DISABLE_COPY_MOVE(Room)

private:
    static constexpr auto kOverlay = "_q_QQuickOverlay";
    const QPointer<QQuickWindow> m_window;
    QVariant m_overlay;
};

Popups::Popups(QObject *parent) : QObject(parent) {}
Popups::~Popups() { giveBack(); }

void Popups::watch(QQuickItem *overlay) {
    if (m_overlay) {
        return;
    }
    m_overlay = overlay;
    m_ofWindow = overlay->parentItem();
    connect(overlay, &QQuickItem::childrenChanged, this, &Popups::meet);
    // Qt sizes it like the window whenever that changes.
    for (const auto changed : {&QQuickItem::widthChanged, &QQuickItem::heightChanged, &QQuickItem::xChanged, &QQuickItem::yChanged}) {
        connect(overlay, changed, this, &Popups::fit);
    }
    // Before every frame, since nothing tells of a change of where an item is in the window
    // (between a resize and the next frame, an open popup's `x` and `y` are off).
    connect(overlay->window(), &QQuickWindow::afterAnimating, this, &Popups::place);
    connect(overlay->window(), &QQuickWindow::activeFocusItemChanged, this, &Popups::look);
    overlay->window()->installEventFilter(this);
    // Where Qt expects it when the window goes.
    connect(qApp, &QCoreApplication::aboutToQuit, this, &Popups::giveBack);
}

void Popups::host(QQuickItem *prototype, QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay) {
    if (!prototype || !holder || !layer || !overlay || !overlay->window()) {
        return;
    }
    watch(overlay);
    layer->setTransformOrigin(QQuickItem::TopLeft);
    m_hosts.removeIf([&](const Host &host) { return !host.layer || !host.holder || host.layer == layer; });
    // In the layer's parent, not in the layer: what is placed in the window is placed for itself.
    QQuickItem *canvas = layer->parentItem();
    auto *base = new QQuickItem(canvas);
    base->setTransformOrigin(QQuickItem::TopLeft);
    const auto resize = [canvas, base] { base->setSize(canvas->size()); };
    connect(canvas, &QQuickItem::widthChanged, base, resize);
    connect(canvas, &QQuickItem::heightChanged, base, resize);
    resize();
    connect(prototype, &QObject::destroyed, base, &QObject::deleteLater);
    m_hosts.append(Host{holder, layer, base, false, false});
    if (!m_seat) {
        seat(layer);
    }
    for (QObject *object : prototype->findChildren<QObject *>()) {
        if (isPopup(object)) {
            // One with a window of its own, as some platforms' menus have, is in no picture.
            object->setProperty("popupType", kItemPopup);
            putInWindow(object, m_hosts.constLast());
        }
    }
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

void Popups::hostOwn(QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay, QQuickItem *spare) {
    if (!holder || !layer || !overlay || !overlay->window()) {
        return;
    }
    watch(overlay);
    m_spare = spare;
    m_hosts.append(Host{holder, layer, nullptr, true, false});
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

void Popups::seat(QQuickItem *layer) {
    if (!m_overlay || !layer || layer == m_seat || !layer->parentItem() || !layer->parentItem()->parentItem()) {
        return;
    }
    if (m_seat && m_seat->parentItem()) {
        m_seat->parentItem()->disconnect(this);
    }
    m_seat = layer;
    connect(layer->parentItem(), &QQuickItem::widthChanged, this, &Popups::fit);
    connect(layer->parentItem(), &QQuickItem::heightChanged, this, &Popups::fit);
    fit();
}

void Popups::fit() {
    if (!m_overlay || !m_seat || !m_seat->parentItem()) {
        return;
    }
    const QQuickItem *canvas = m_seat->parentItem();
    m_overlay->setParentItem(canvas->parentItem());
    m_overlay->setPosition(canvas->position());
    m_overlay->setSize(canvas->size());
}

void Popups::giveBack() {
    m_room.reset();
    if (m_overlay) {
        m_overlay->disconnect(this);
        if (m_ofWindow) {
            m_overlay->setParentItem(m_ofWindow);
        }
        m_overlay = nullptr;
    }
}

bool Popups::eventFilter(QObject *window, QEvent *event) {
    // Before a frame Qt places anew each popup that moved: to the same place as place() did, or
    // the two would go on correcting each other.
    if (event->type() == QEvent::UpdateRequest && m_overlay) {
        if (const QSizeF size = room(); size.isValid() && !m_room) {
            m_room = std::make_unique<Room>(m_overlay, m_spare, size);
            QMetaObject::invokeMethod(this, [this] { m_room.reset(); }, Qt::QueuedConnection);
        }
    }
    // Two stages side by side share the one overlay: it goes with the pointer.
    if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove || event->type() == QEvent::TouchBegin) {
        const QPointF at = static_cast<QPointerEvent *>(event)->point(0).position();
        for (const Host &host : std::as_const(m_hosts)) {
            if (host.own || !host.layer || host.layer == m_seat || !host.layer->isVisible()) {
                continue;
            }
            const QQuickItem *stage = host.layer->parentItem();
            while (stage && !stage->clip()) {
                stage = stage->parentItem();
            }
            if (holds(stage, at)) {
                seat(host.layer);
                break;
            }
        }
    }
    return QObject::eventFilter(window, event);
}

const Popups::Host *Popups::hostOf(const QQuickItem *item) const {
    for (const Host &host : m_hosts) {
        if (!host.own && host.holder && host.layer && (has(host.holder, item) || has(host.layer, item) || (item && item == host.base))) {
            return &host;
        }
    }
    return nullptr;
}

const Popups::Host *Popups::hostFor(const QObject *popup) const {
    if (const Host *host = hostOf(parentOf(popup))) {
        return host;
    }
    // One shown on the overlay itself (`parent: Overlay.overlay`) is where it is declared.
    for (const QObject *object = popup->QObject::parent(); object; object = object->parent()) {
        if (const Host *host = hostOf(qobject_cast<const QQuickItem *>(object))) {
            return host;
        }
    }
    for (const Host &host : m_hosts) {
        if (host.own && host.holder && host.layer) {
            return &host;
        }
    }
    return nullptr;
}

// Gives a popup whose parent is the window one that is as large as the canvas, and has the
// layer's coordinates. As soon as its prototype is loaded: what is bound to the parent looks again.
void Popups::putInWindow(QObject *popup, const Host &host) {
    if (const QQuickItem *around = parentOf(popup); host.base && around && (around == m_overlay || around->isAncestorOf(host.layer))) {
        popup->setProperty("parent", QVariant::fromValue(host.base.data()));
    }
}

void Popups::meet() {
    for (const QQuickItem *item : m_overlay->childItems()) {
        // Once its item and what dims the rest are in, and just before Qt places it. The popup
        // tells this while it opens, right after its item came into the overlay.
        if (const QObject *popup = item->QObject::parent(); isPopup(popup)) {
            connect(popup, SIGNAL(aboutToShow()), this, SLOT(adopt()), Qt::UniqueConnection);
        }
    }
    // For what comes in otherwise.
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

void Popups::adopt() {
    if (!m_overlay) {
        return;
    }
    bool adopted = false;
    QQuickItem *below = nullptr;
    QList<QQuickItem *> loose;
    // In stacking order, so a menu goes before the submenu opened from it.
    for (QQuickItem *item : m_overlay->childItems()) {
        QObject *popup = item->QObject::parent();
        if (!isPopup(popup)) {
            below = item;
            loose << item;
            continue;
        }
        // What dims the rest is the item right under the popup's.
        QQuickItem *dimmer = popup->property("dim").toBool() ? below : nullptr;
        below = nullptr;
        loose.removeOne(dimmer);
        const Host *host = hostFor(popup);
        if (!host) {
            continue;
        }
        QQuickItem *layer = host->layer;
        toWindow({layer, host->base});
        // An item that changes its place gives up the keyboard.
        const bool focused = item->hasActiveFocus();
        auto *behind = new Behind(popup, item, layer, host->base);
        behind->setZ(item->z());
        if (dimmer) {
            behind->dimWith(dimmer);
        }
        {
            // The styles' dialogs show their title, and have their corners, only while this
            // item is in the overlay (`visible: parent?.parent === Overlay.overlay &&
            // control.title`): their bindings are not told that it left.
            const QSignalBlocker blocker(item);
            item->setParentItem(layer);
        }
        behind->leaveWithPopup();
        if (popup->inherits("QQuickDialog")) {
            connect(popup, SIGNAL(titleChanged()), this, SLOT(keepHeader()), Qt::UniqueConnection);
        }
        connect(behind, &QObject::destroyed, this, &Popups::look);
        if (focused) {
            item->forceActiveFocus(Qt::PopupFocusReason);
        }
        putInWindow(popup, *host);
        adopted = true;
    }
    // One that is made modal while it is open gets what dims the rest only then.
    if (auto *dimmer = m_overlay->property("_q_dimmerItem").value<QQuickItem *>(); dimmer && loose.contains(dimmer)) {
        for (const Host &host : std::as_const(m_hosts)) {
            for (Behind *behind : host.layer ? openIn(host.layer) : QList<Behind *>()) {
                if (dimmer && !behind->isDimmed() && behind->popup()->property("dim").toBool()) {
                    behind->dimWith(std::exchange(dimmer, nullptr));
                    adopted = true;
                }
            }
        }
    }
    if (adopted) {
        // Once Qt has placed it too.
        QMetaObject::invokeMethod(this, &Popups::place, Qt::QueuedConnection);
        look();
    }
}

// A new title has the header look again for where it is (see adopt()), and hide.
void Popups::keepHeader() {
    const QObject *popup = sender();
    auto *header = popup ? popup->property("header").value<QQuickItem *>() : nullptr;
    if (!header) {
        return;
    }
    const bool titled = !popup->property("title").toString().isEmpty();
    // One the app made itself may be hidden for its own reasons.
    const QQmlContext *context = qmlContext(header);
    const bool ofStyle = context && context->baseUrl().path().contains(QLatin1String("/QtQuick/Controls/"));
    for (const Host &host : std::as_const(m_hosts)) {
        for (const Behind *behind : host.layer ? openIn(host.layer) : QList<Behind *>()) {
            if (behind->popup() == popup && (ofStyle || (titled && behind->headerShown()))) {
                header->setVisible(titled);
            }
        }
    }
}

// The size Qt is to place within what is open now; invalid when that is the overlay's.
// Qt keeps a popup at an item within the overlay's edges, which are the canvas's: those are
// elsewhere in the window, and the popup may hang over them.
QSizeF Popups::room() const {
    const QSizeF window = m_overlay->window()->size();
    QSizeF size;
    for (const Host &host : m_hosts) {
        if (!host.layer || !host.layer->isVisible() || isExact(host)) {
            continue;
        }
        for (const Behind *behind : openIn(host.layer)) {
            if (behind->isAtItem(m_overlay)) {
                // From anywhere in the window, and as large as a canvas.
                size = size.expandedTo(host.own ? window : window * 2 + m_overlay->size());
            }
        }
    }
    return size;
}

// Whether the canvas is the window and has its place and scale, as in a check: Qt then knows
// all it needs, and nothing here has to do it over.
bool Popups::isExact(const Host &host) {
    return host.layer->property("windowed").toBool() && host.layer->position().isNull() && host.layer->scale() == 1;
}

void Popups::place() {
    m_room.reset();
    if (!m_overlay) {
        return;
    }
    if (!m_seat || !m_seat->isVisible()) {
        for (const Host &host : std::as_const(m_hosts)) {
            if (!host.own && host.layer && host.layer->isVisible()) {
                seat(host.layer);
                break;
            }
        }
    }
    const QSizeF size = room();
    const bool resized = std::exchange(m_roomy, size.isValid()) && !m_roomy;
    bool switched = false;
    for (Host &host : m_hosts) {
        // Qt does not follow with a popup while it is hidden.
        const bool wasShown = std::exchange(host.shown, host.layer && host.layer->isVisible());
        switched = switched || wasShown != host.shown;
        if (!host.shown || !host.holder || !host.layer->parentItem()) {
            continue;
        }
        const QList<Behind *> open = openIn(host.layer);
        if (open.isEmpty()) {
            continue;
        }
        const bool all = toWindow({host.layer, host.base}) || !wasShown || resized;
        const bool edges = host.layer->property("windowed").toBool() && !isExact(host);
        const auto show = [&] {
            bool changed = false;
            for (Behind *behind : open) {
                changed = behind->show(host.layer->parentItem(), m_overlay, edges) || changed;
            }
            return changed;
        };
        bool again = all;
        for (const Behind *behind : open) {
            again = again || behind->isAstray();
        }
        // What else it may show anew, as one made modal does.
        if (!again && !show()) {
            continue;
        }
        settle(host, open, all, size);
        // One opened from another follows it.
        for (int pass = 0; show() && pass < 4; ++pass) {
            settle(host, open, false, size);
        }
        for (Behind *behind : open) {
            behind->rest();
        }
    }
    if (switched) {
        look();
    }
}

// Has Qt place those of the open popups that it has moved since they were last at rest, or `all`,
// and those opened from another.
void Popups::settle(const Host &host, const QList<Behind *> &open, bool all, const QSizeF &size) {
    bool inWindow = false, inHolder = false, inOther = false;
    for (const Behind *behind : open) {
        const bool other = has(host.layer, parentOf(behind->popup()));
        inOther = inOther || other;
        inWindow = inWindow || (behind->isInWindow() && (all || behind->isAstray()));
        inHolder = inHolder || (!behind->isInWindow() && !other && (all || behind->isAstray()));
    }
    const auto room = size.isValid() ? std::make_unique<Room>(m_overlay, m_spare, size) : nullptr;
    if (inWindow) {
        nudge(host.base);
    }
    if (inHolder) {
        nudge(host.holder);
    }
    if (inOther) {
        nudgeSize(host.layer);
    }
}

bool Popups::escape() {
    QQuickWindow *window = m_overlay ? m_overlay->window() : nullptr;
    const Host *host = window ? hostOf(window->activeFocusItem()) : nullptr;
    if (!host || !host->layer->isVisible() || openIn(host->layer).isEmpty() || !host->layer->property("live").toBool()) {
        return false;
    }
    // From the item with the keyboard outwards, as the window does; not through the window, which
    // would look for a shortcut first, and find the review's.
    const QPointer<QQuickItem> end = host->layer->parentItem();
    for (QPointer<QQuickItem> item = window->activeFocusItem(); item && item != end; item = item->parentItem()) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(item, &press);
        // It may have closed what it was in for good.
        if (press.isAccepted() || !item) {
            return true;
        }
    }
    return false;
}

void Popups::look() {
    const QQuickWindow *window = m_overlay ? m_overlay->window() : nullptr;
    const QQuickItem *focused = window ? window->activeFocusItem() : nullptr;
    const Host *host = hostOf(focused);
    bool choosing = false;
    for (const Behind *behind : host && host->layer->isVisible() ? openIn(host->layer) : QList<Behind *>()) {
        const QQuickItem *around = parentOf(behind->popup());
        choosing = choosing || (behind->popup()->inherits("QQuickMenu") && has(behind->item(), focused))
            || (around && around->inherits("QQuickComboBox") && (has(around, focused) || has(behind->item(), focused)));
    }
    if (choosing != m_choosing) {
        m_choosing = choosing;
        emit choosingChanged();
    }
}

}  // namespace protoboard
