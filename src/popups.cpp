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

#include <cmath>
#include <memory>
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

// Under one open popup and over all else of the prototype: what the overlay does with input
// that did not go into the popup. Gone when the popup's own item leaves the layer.
class Behind : public QQuickItem {
public:
    Behind(QObject *popup, QQuickItem *popupItem, QQuickItem *dimmer, QQuickItem *layer)
        : QQuickItem(layer), m_popup(popup), m_item(popupItem), m_dimmer(dimmer) {
        setAcceptedMouseButtons(Qt::AllButtons);
        // Only then: whether it takes an event or not, no item beside it gets any hover, and a
        // tooltip would lose the button it is for.
        setAcceptHoverEvents(popup->property("modal").toBool());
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

    // To be called once the popup's item is in the layer.
    void leaveWithPopup() {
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

    // Shows the popup where and as large as `canvas`, the item of the canvas's size, has what it
    // is for. Its item's own position is where Qt put it in the window. Returns whether
    // that changed anything.
    bool show(const QQuickItem *canvas, const QQuickItem *overlay) {
        if (!m_popup || !m_item) {
            return false;
        }
        const QPointF origin = canvas->mapToScene(QPointF());
        const double scale = canvas->mapToScene(QPointF(1, 0)).x() - origin.x();
        QPointF shift;
        const QQuickItem *around = parentOf(m_popup);
        const auto *centre = QQmlProperty(m_popup, QStringLiteral("anchors.centerIn")).read().value<QQuickItem *>();
        const bool drawer = m_popup->inherits("QQuickDrawer");
        if (drawer || centre == overlay || !around || around == overlay || around->isAncestorOf(canvas)) {
            // For the window, not for an item in it: shown as in one with the prototype in its
            // middle, or a drawer with the prototype at its edge.
            const QSizeF room(canvas->width() - overlay->width(), canvas->height() - overlay->height());
            QPointF offset(std::round(room.width() / 2), std::round(room.height() / 2));
            if (drawer) {
                const int edge = m_popup->property("edge").toInt();
                offset = QPointF(edge == Qt::RightEdge ? room.width() : 0, edge == Qt::BottomEdge ? room.height() : 0);
            }
            shift = origin + (m_item->position() + offset) * scale - m_item->position();
        } else if (centre) {
            shift = QPointF(m_item->width(), m_item->height()) * (1 - scale) / 2;
        }
        // Qt gives the dimmer the window's size; the canvas may go past it.
        if (m_dimmer) {
            const QRectF all = QRectF(QPointF(), overlay->size()).united(QRectF(origin, canvas->size() * scale));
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
        if ((policy & kCloseOutside) || ((policy & kCloseOutsideParent) && !holds(parentOf(m_popup), at))) {
            close(m_popup);
        }
    }
    void wheelEvent(QWheelEvent *event) override { event->setAccepted(blocks(event->scenePosition())); }

private:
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
    std::unique_ptr<QObject> m_transform;
    QMatrix4x4 m_matrix;
    bool m_headerShown = false;
};

QList<Behind *> openIn(const QQuickItem *layer) {
    QList<Behind *> open;
    for (QQuickItem *child : layer->childItems()) {
        if (auto *behind = dynamic_cast<Behind *>(child); behind && behind->isVisible() && behind->popup() && behind->item()) {
            open << behind;
        }
    }
    return open;
}

// Gives the layer the window's coordinates. Returns whether it did not have them.
bool toWindow(QQuickItem *layer) {
    const QQuickItem *canvas = layer->parentItem();
    const QPointF position = canvas->mapFromScene(QPointF());
    const double scale = canvas->mapFromScene(QPointF(1, 0)).x() - position.x();
    if (layer->position() == position && layer->scale() == scale) {
        return false;
    }
    layer->setPosition(position);
    layer->setScale(scale);
    return true;
}

// Has Qt place anew the open popups for what is in the item: it does whenever an item they are
// in changes its geometry.
void nudge(QQuickItem *item) {
    const qreal width = item->width();
    item->setWidth(width + 1);
    item->setWidth(width);
}

}  // namespace

void Popups::host(QQuickItem *prototype, QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay) {
    if (!prototype || !holder || !layer || !overlay || !overlay->window()) {
        return;
    }
    if (m_overlay != overlay) {
        m_overlay = overlay;
        // Queued: Qt is still opening the popup when its item comes in.
        connect(overlay, &QQuickItem::childrenChanged, this, &Popups::adopt, Qt::QueuedConnection);
        // Before every frame, since nothing tells of a change of where an item is in the window
        // (between a resize and the next frame, an open popup's `x` and `y` are off).
        connect(overlay->window(), &QQuickWindow::afterAnimating, this, &Popups::place);
        connect(overlay->window(), &QQuickWindow::activeFocusItemChanged, this, &Popups::look);
    }
    m_hosts.removeIf([&](const Host &host) { return !host.layer || !host.prototype || host.layer == layer; });
    m_hosts.append(Host{prototype, holder, layer, false});
    layer->setTransformOrigin(QQuickItem::TopLeft);
    // A popup with a window of its own, as some platforms' menus have, is in no picture.
    for (QObject *object : prototype->findChildren<QObject *>()) {
        if (isPopup(object)) {
            object->setProperty("popupType", kItemPopup);
        }
    }
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

const Popups::Host *Popups::hostOf(const QQuickItem *item) const {
    for (const Host &host : m_hosts) {
        if (host.prototype && host.layer && (has(host.prototype, item) || has(host.layer, item))) {
            return &host;
        }
    }
    return nullptr;
}

QQuickItem *Popups::layerOf(const QObject *popup) const {
    if (const Host *host = hostOf(parentOf(popup))) {
        return host->layer;
    }
    // One shown on the overlay itself (`parent: Overlay.overlay`) is where it is declared.
    for (const QObject *object = popup->QObject::parent(); object; object = object->parent()) {
        if (const Host *host = hostOf(qobject_cast<const QQuickItem *>(object))) {
            return host->layer;
        }
    }
    return nullptr;
}

void Popups::adopt() {
    if (!m_overlay) {
        return;
    }
    bool adopted = false;
    QQuickItem *below = nullptr;
    // In stacking order, so a menu goes before the submenu opened from it.
    for (QQuickItem *item : m_overlay->childItems()) {
        QObject *popup = item->QObject::parent();
        if (!isPopup(popup)) {
            below = item;
            continue;
        }
        // What dims the rest is the item right under the popup's.
        QQuickItem *dimmer = popup->property("dim").toBool() ? below : nullptr;
        below = nullptr;
        QQuickItem *layer = layerOf(popup);
        if (!layer) {
            continue;
        }
        toWindow(layer);
        // An item that changes its place gives up the keyboard.
        const bool focused = item->hasActiveFocus();
        auto *behind = new Behind(popup, item, dimmer, layer);
        behind->setZ(item->z());
        if (dimmer) {
            dimmer->setParentItem(layer);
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
        behind->show(layer->parentItem(), m_overlay);
        adopted = true;
    }
    if (adopted) {
        place();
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

void Popups::place() {
    if (!m_overlay) {
        return;
    }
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
        const auto show = [&] {
            bool changed = false;
            for (Behind *behind : open) {
                changed = behind->show(host.layer->parentItem(), m_overlay) || changed;
            }
            return changed;
        };
        const bool moved = toWindow(host.layer);
        if (show() || moved || !wasShown) {
            nudge(host.holder);
            nudge(host.layer);  // for one opened from another
            show();
        }
    }
    if (switched) {
        look();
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
        if (press.isAccepted()) {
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
