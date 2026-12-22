#include "popups.hh"

#include <QMouseEvent>
#include <QQuickWindow>
#include <QWheelEvent>

namespace protoboard {

namespace {

// QQuickPopup::ClosePolicyFlag and Popup.Item, whose header is not public. A popup that closes
// on a release outside closes on the press here: only an item that keeps the press is told of
// the release, and this one passes it on.
constexpr int kCloseOutside = 0x01 | 0x04;
constexpr int kCloseOutsideParent = 0x02 | 0x08;
constexpr int kCloseOnEscape = 0x10;
constexpr int kItemPopup = 0;

bool isPopup(const QObject *object) { return object && object->inherits("QQuickPopup"); }

void close(QObject *popup) { QMetaObject::invokeMethod(popup, popup->inherits("QQuickDialog") ? "reject" : "close"); }

bool holds(const QQuickItem *item, const QPointF &scene) { return item && item->contains(item->mapFromScene(scene)); }

// Under one open popup and over all else of the prototype: what the overlay does with input
// that did not go into the popup. Gone when the popup's own item leaves the layer.
class Behind : public QQuickItem {
public:
    Behind(QObject *popup, QQuickItem *popupItem, QQuickItem *layer) : QQuickItem(layer), m_popup(popup), m_item(popupItem) {
        setAcceptedMouseButtons(Qt::AllButtons);
        // Only then: whether it takes an event or not, no item beside it gets any hover, and a
        // tooltip would lose the button it is for.
        setAcceptHoverEvents(popup->property("modal").toBool());
        // As far as the stage is seen, which clips it.
        setPosition(QPointF(-kFar, -kFar));
        setSize(QSizeF(2 * kFar, 2 * kFar));
        connect(popup, &QObject::destroyed, this, &QObject::deleteLater);
    }
    QObject *popup() const { return m_popup; }
    // To be called once the popup's item is in the layer.
    void leaveWithPopup() {
        connect(m_item, &QQuickItem::parentChanged, this, [this] {
            setVisible(false);
            // Later, once Qt has given the keyboard to the next popup of its overlay, which
            // has none, and so to nobody.
            QMetaObject::invokeMethod(this, [this] {
                passKeyboard();
                deleteLater();
            }, Qt::QueuedConnection);
        });
    }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        const QPointF at = event->scenePosition();
        event->setAccepted(blocks(at));
        if (!m_popup || holds(m_item, at) || !live()) {
            return;
        }
        const int policy = m_popup->property("closePolicy").toInt();
        if ((policy & kCloseOutside) || ((policy & kCloseOutsideParent) && !holds(m_popup->property("parent").value<QQuickItem *>(), at))) {
            close(m_popup);
        }
    }
    void wheelEvent(QWheelEvent *event) override { event->setAccepted(blocks(event->scenePosition())); }

private:
    // From a popup that closed to the one under it (a submenu's menu), if Qt has left it with
    // the prototype or with nobody.
    void passKeyboard() {
        const QQuickItem *holder = window() ? window()->activeFocusItem() : nullptr;
        const QList<QQuickItem *> siblings = parentItem() ? parentItem()->childItems() : QList<QQuickItem *>();
        if (holder && !holder->isAncestorOf(this) && !parentItem()->parentItem()->isAncestorOf(holder)) {
            return;
        }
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
    bool live() const {
        for (const QQuickItem *item = parentItem(); item; item = item->parentItem()) {
            if (const QVariant live = item->property("live"); live.isValid()) {
                return live.toBool();
            }
        }
        return true;
    }

    static constexpr qreal kFar = 10000;
    QPointer<QObject> m_popup;
    QPointer<QQuickItem> m_item;
};

// Where in `layer` a drawer of `edge` goes: an item of the window's size with that edge on the
// prototype's, since a drawer is placed at an edge of the window.
QQuickItem *edgeLayer(QQuickItem *layer, int edge) {
    const QString name = QStringLiteral("edge-%1").arg(edge);
    QQuickItem *item = nullptr;
    for (QQuickItem *child : layer->childItems()) {
        item = child->objectName() == name ? child : item;
    }
    if (!item) {
        item = new QQuickItem(layer);
        item->setObjectName(name);
    }
    const QQuickItem *stage = layer->parentItem();
    item->setSize(layer->size());
    item->setPosition(QPointF(edge == Qt::RightEdge ? stage->width() - layer->width() : 0,
                              edge == Qt::BottomEdge ? stage->height() - layer->height() : 0) - layer->position());
    return item;
}

// Has Qt place the item's open popups anew: it does whenever an item they are shown for
// moves. Nothing in the prototype sees its own position change.
void nudge(QQuickItem *item) {
    const QPointF at = item->position();
    item->setPosition(at + QPointF(1, 0));
    item->setPosition(at);
}

}  // namespace

void Popups::host(QQuickItem *prototype, QQuickItem *layer, QQuickItem *overlay) {
    if (!prototype || !layer || !overlay) {
        return;
    }
    if (m_overlay != overlay) {
        m_overlay = overlay;
        // Queued: Qt is still opening the popup when its item comes in.
        connect(overlay, &QQuickItem::childrenChanged, this, &Popups::adopt, Qt::QueuedConnection);
    }
    m_hosts.removeIf([&](const Host &host) { return !host.layer || !host.prototype || host.layer == layer; });
    m_hosts.append(Host{prototype, layer});
    // A popup with a window of its own, as some platforms' menus have, is in no picture.
    for (QObject *object : prototype->findChildren<QObject *>()) {
        if (isPopup(object)) {
            object->setProperty("popupType", kItemPopup);
        }
    }
    // One in a hidden prototype is not placed until it shows; one in a layer that moved with
    // the window's size is placed for where the layer was.
    for (const auto changed : {&QQuickItem::visibleChanged, &QQuickItem::xChanged, &QQuickItem::yChanged}) {
        connect(layer, changed, this, &Popups::place, Qt::ConnectionType(Qt::QueuedConnection | Qt::UniqueConnection));
    }
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

QQuickItem *Popups::layerOf(const QObject *popup) const {
    const auto in = [this](const QQuickItem *item) -> QQuickItem * {
        for (const Host &host : m_hosts) {
            if (host.prototype && host.layer && item
                && (item == host.prototype || item == host.layer || host.prototype->isAncestorOf(item)
                    || host.layer->isAncestorOf(item))) {
                return host.layer;
            }
        }
        return nullptr;
    };
    if (QQuickItem *layer = in(popup->property("parent").value<QQuickItem *>())) {
        return layer;
    }
    // One shown on the overlay itself (`parent: Overlay.overlay`) is where it is declared.
    for (const QObject *object = popup->QObject::parent(); object; object = object->parent()) {
        if (QQuickItem *layer = in(qobject_cast<const QQuickItem *>(object))) {
            return layer;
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
        QQuickItem *into = popup->inherits("QQuickDrawer") ? edgeLayer(layer, popup->property("edge").toInt()) : layer;
        // One shown for the window rather than for an item in it, as every drawer is.
        if (const auto *around = popup->property("parent").value<QQuickItem *>();
            around == m_overlay || (around && around->isAncestorOf(layer->parentItem()))) {
            popup->setProperty("parent", QVariant::fromValue(into));
        }
        // An item that changes its place gives up the keyboard.
        const bool focused = item->hasActiveFocus();
        auto *behind = new Behind(popup, item, into);
        behind->setZ(item->z());
        if (dimmer) {
            dimmer->setParentItem(into);
        }
        item->setParentItem(into);
        behind->leaveWithPopup();
        if (focused) {
            item->forceActiveFocus(Qt::PopupFocusReason);
        }
        adopted = true;
    }
    if (adopted) {
        place();
    }
}

void Popups::place() {
    for (const Host &host : std::as_const(m_hosts)) {
        if (host.layer && host.layer->parentItem() && !host.layer->childItems().isEmpty()) {
            nudge(host.layer->parentItem());
        }
    }
}

bool Popups::escape(const QQuickItem *layer) const {
    if (!layer) {
        return false;
    }
    // The one on top first.
    QList<Behind *> open;
    const auto find = [&](const QQuickItem *item, const auto &self) -> void {
        for (QQuickItem *child : item->childItems()) {
            if (auto *behind = dynamic_cast<Behind *>(child)) {
                open.prepend(behind);
            } else if (!isPopup(child->QObject::parent())) {
                self(child, self);
            }
        }
    };
    find(layer, find);
    for (const Behind *behind : std::as_const(open)) {
        QObject *popup = behind->popup();
        if (popup && popup->property("activeFocus").toBool() && (popup->property("closePolicy").toInt() & kCloseOnEscape)) {
            close(popup);
            return true;
        }
    }
    return false;
}

}  // namespace protoboard
