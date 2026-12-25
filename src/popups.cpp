#include "popups.hh"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QInputMethod>
#include <QKeyEvent>
#include <QMatrix4x4>
#include <QMouseEvent>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQmlProperty>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QWheelEvent>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

namespace protoboard {

namespace {

// QQuickPopup::ClosePolicyFlag and Popup.Item, whose header is not public. A popup that closes
// on a release outside closes on the press here: only an item that keeps the press is told of
// the release, and this one passes it on.
constexpr int kCloseOutside = 0x01 | 0x04;
constexpr int kCloseOutsideParent = 0x02 | 0x08;
constexpr int kItemPopup = 0;
constexpr auto kLayerTransform = "toWindow";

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

QRectF windowOf(const QQuickItem *layer) { return layer->property("appWindow").toRectF(); }

QMatrix4x4 matrixOf(const QPointF &shift, double scale) {
    QMatrix4x4 matrix;
    matrix.translate(float(shift.x()), float(shift.y()));
    matrix.scale(float(scale), float(scale));
    return matrix;
}

// Have Qt place anew the open popups for what is in the item: it does whenever an item they are
// in changes its geometry. Nothing goes by the place of the first or the size of the second (a
// binding would look again, signals blocked or not).
void nudge(QQuickItem *item) {
    const QSignalBlocker blocker(item);
    const qreal x = item->x();
    item->setX(x + 1);
    item->setX(x);
}
void nudgeSize(QQuickItem *item) {
    const qreal width = item->width();
    item->setWidth(width + 1);
    item->setWidth(width);
}

// `size` at `at`, one of the review's own popups at `around`, kept inside `room`: above what it is
// for if it does not fit below, and the other way round.
QPointF keptInside(const QRectF &around, QPointF at, const QSizeF &size, const QSizeF &room) {
    constexpr double kMargin = 6;
    if (const double flipped = around.top() + around.bottom() - at.y() - size.height();
        (at.y() < kMargin && flipped + size.height() <= room.height() - kMargin) || (at.y() + size.height() > room.height() - kMargin && flipped >= kMargin)) {
        at.setY(flipped);
    }
    return QPointF(std::max(kMargin, std::min(at.x(), room.width() - kMargin - size.width())),
                   std::max(kMargin, std::min(at.y(), room.height() - kMargin - size.height())));
}

}  // namespace

// Under one open popup and over all else of the prototype: what the overlay does with input
// that did not go into the popup. Gone when the popup's own item leaves the layer.
class Popups::Behind : public QQuickItem {
public:
    Behind(Popups *popups, QObject *popup, QQuickItem *popupItem, QQuickItem *layer, bool own)
        : QQuickItem(layer), m_popups(popups), m_popup(popup), m_item(popupItem), m_own(own) {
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
    void follow() {
        for (const auto changed : {&QQuickItem::xChanged, &QQuickItem::yChanged}) {
            connect(m_item, changed, this, [this] {
                m_popups->m_due = true;
                setPlaced(m_popups->m_there > 0);
            });
        }
        for (const auto changed : {&QQuickItem::widthChanged, &QQuickItem::heightChanged}) {
            connect(m_item, changed, this, [this] {
                m_popups->m_due = true;
                show();
            });
        }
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

    // Whether Qt placed it with the prototype there (Popups::go()), so that its item is where the
    // app has it in its window; else it is where the prototype is on the stage.
    bool isPlaced() const { return m_placed || m_own; }
    void placeAgain() { m_placed = false; }
    void setPlaced(bool placed) {
        m_placed = placed;
        show();
    }

    // Shows the popup where and as large as the canvas has what it is for.
    void show() {
        const QQuickItem *layer = parentItem();
        const QQuickItem *canvas = layer ? layer->parentItem() : nullptr;
        if (!m_popup || !m_item || !canvas) {
            return;
        }
        if (m_popups->m_there > 0) {
            go();
            return;
        }
        // Only for a modal one: whether it takes an event or not, no item beside it gets any
        // hover, and a tooltip would lose the button it is for.
        if (const bool modal = m_popup->property("modal").toBool(); modal != acceptHoverEvents()) {
            setAcceptHoverEvents(modal);
        }
        const QPointF origin = canvas->mapToScene(QPointF());
        const double scale = canvas->mapToScene(QPointF(1, 0)).x() - origin.x();
        const QPointF position = m_item->position();
        QPointF at = m_placed ? position + windowOf(layer).topLeft() : (position - origin) / scale;
        if (m_own) {
            at = ownPlace(canvas);
        } else if (m_popup->inherits("QQuickDrawer")) {
            at = drawerPlace(canvas, at);
        } else if (!m_popups->isAway(layer) || (parentOf(m_popup) != m_popups->m_overlay && centredIn() != m_popups->m_overlay)) {
            m_at = at;
        } else {
            at = m_at.value_or(at);
        }
        // Qt gives the dimmer the overlay's size: it is for all that is seen.
        if (m_dimmer) {
            const QRectF all = QRectF(QPointF(), window() ? QSizeF(window()->size()) : QSizeF()).united(QRectF(origin, canvas->size() * scale));
            m_dimmer->setPosition(all.topLeft());
            m_dimmer->setSize(all.size());
        }
        turn(matrixOf(origin + at * scale - position, scale));
    }
    // While the prototype is there (Popups::go()): all is in its place as it is, but for a drawer.
    void go() {
        const QQuickItem *layer = parentItem();
        if (!m_own && layer && m_popup && m_item && m_popup->inherits("QQuickDrawer")) {
            const QPointF corner = windowOf(layer).topLeft();
            const QPointF position = m_item->position();
            turn(matrixOf(drawerPlace(layer->parentItem(), position + corner) - corner - position, 1));
        } else {
            set(QMatrix4x4());
        }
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
    QQuickItem *centredIn() const {
        return QQmlProperty(m_popup, QStringLiteral("anchors.centerIn")).read().value<QQuickItem *>();
    }
    // `at`, but at the canvas's edge, also for a canvas in the middle of the app's window: a drawer
    // out there would not be seen.
    QPointF drawerPlace(const QQuickItem *canvas, QPointF at) const {
        const double shown = m_popup->property("position").toDouble();
        switch (m_popup->property("edge").toInt()) {
        case Qt::LeftEdge: at.setX((shown - 1) * m_item->width()); break;
        case Qt::RightEdge: at.setX(canvas->width() - shown * m_item->width()); break;
        case Qt::TopEdge: at.setY((shown - 1) * m_item->height()); break;
        case Qt::BottomEdge: at.setY(canvas->height() - shown * m_item->height()); break;
        default: break;
        }
        return at;
    }
    // Where one of the review's own is to be, by the window: Qt's place for it goes by the overlay.
    QPointF ownPlace(const QQuickItem *canvas) const {
        const QSizeF size = m_item->size();
        if (centredIn()) {
            return QPointF(qRound((canvas->width() - size.width()) / 2), qRound((canvas->height() - size.height()) / 2));
        }
        const QQuickItem *around = parentOf(m_popup);
        const QVariant wanted = m_popup->property("wanted");
        return around && wanted.isValid() ? keptInside(canvas->mapRectFromItem(around, QRectF(QPointF(), around->size())),
                                                       canvas->mapFromItem(around, wanted.toPointF()), size, canvas->size())
                                          : m_item->position();
    }
    void turn(const QMatrix4x4 &matrix) {
        if (!m_transform && !matrix.isIdentity()) {
            m_transform = newTransform(m_item);
            if (m_transform) {
                QQmlListReference(m_item, "transform").append(m_transform.get());
            }
        }
        set(matrix);
    }
    void set(const QMatrix4x4 &matrix) {
        if (m_transform && matrix != m_matrix) {
            m_matrix = matrix;
            m_transform->setProperty("matrix", matrix);
        }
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
    Popups *const m_popups;
    QPointer<QObject> m_popup;
    QPointer<QQuickItem> m_item;
    QPointer<QQuickItem> m_dimmer;
    const bool m_own;
    bool m_placed = false;
    std::optional<QPointF> m_at;  // on the canvas, as last placed there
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

// Polished first of all in a frame, and so before Qt places the popups that have moved: the last
// item to ask for it is the first to get it.
class Popups::Cue : public QQuickItem {
public:
    Cue(Popups *popups, QQuickItem *parent) : QQuickItem(parent), m_popups(popups) {}

protected:
    void updatePolish() override {
        m_popups->m_due = false;
        m_popups->go();
        // At the latest: a frame may not come to place().
        QMetaObject::invokeMethod(m_popups, &Popups::comeBackForGood, Qt::QueuedConnection);
    }

private:
    Popups *const m_popups;
};

Popups::Popups(QObject *parent) : QObject(parent) {}
Popups::~Popups() { giveBack(); }

void Popups::watch(QQuickItem *overlay) {
    if (m_overlay) {
        return;
    }
    m_overlay = overlay;
    m_ofWindow = overlay->parentItem();
    m_cue = new Cue(this, m_ofWindow);
    connect(overlay, &QQuickItem::childrenChanged, this, &Popups::meet);
    // Qt sizes it like the window whenever that changes.
    for (const auto changed : {&QQuickItem::widthChanged, &QQuickItem::heightChanged, &QQuickItem::xChanged, &QQuickItem::yChanged}) {
        connect(overlay, changed, this, &Popups::fit);
    }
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
    m_hosts.removeIf([&](const Host &host) { return !host.layer || (!host.own && !host.holder) || host.layer == layer; });
    m_hosts.append(Host{holder, layer, false, false});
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

void Popups::hostOwn(QQuickItem *layer, QQuickItem *overlay) {
    if (!layer || !overlay || !overlay->window()) {
        return;
    }
    watch(overlay);
    m_hosts.append(Host{nullptr, layer, true, false});
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

void Popups::seat(QQuickItem *layer) {
    if (!m_overlay || !layer || layer == m_seat || !layer->parentItem() || !layer->parentItem()->parentItem()) {
        return;
    }
    const bool away = isAway(layer);
    if (m_seat) {
        m_seat->disconnect(this);
    }
    m_seat = layer;
    // It goes by the canvas's size.
    connect(layer, SIGNAL(appWindowChanged()), this, SLOT(fit()));
    fit();
    // Those there may have been placed for the other window meanwhile.
    if (away) {
        for (Behind *behind : openIn(layer)) {
            behind->placeAgain();
        }
        m_overlay->window()->update();
    }
}

// Whether the overlay is on another canvas, whose app has a window of another size: what is
// placed in it is then not placed for this one, and stays where it was.
bool Popups::isAway(const QQuickItem *layer) const {
    return m_seat && m_seat != layer && windowOf(m_seat).size() != windowOf(layer).size();
}

void Popups::fit() {
    // Told of its own changes too.
    if (m_fitting || !m_overlay || !m_seat || !m_seat->parentItem()) {
        return;
    }
    const QScopedValueRollback fitting(m_fitting, true);
    const QRectF window = windowOf(m_seat);
    m_overlay->setParentItem(m_seat->parentItem()->parentItem());
    m_overlay->setPosition(window.topLeft());
    m_overlay->setSize(window.size());
}

void Popups::giveBack() {
    comeBackForGood();
    if (m_overlay) {
        m_overlay->disconnect(this);
        if (m_ofWindow) {
            m_overlay->setParentItem(m_ofWindow);
        }
        m_overlay = nullptr;
    }
}

// The prototypes, with the overlay and all, go to where they are in the window of the app, at
// their size, for Qt to place popups: all it goes by is then as in the app, from the edges of the
// window to what `x` and `y` come to. By transforms, which Qt does not take for a move that
// asks for placing. Not for a moment in which anything is drawn or gets the pointer.
void Popups::go() {
    if (++m_there > 1) {
        return;
    }
    for (const Host &host : std::as_const(m_hosts)) {
        if (host.own || !host.layer) {
            continue;
        }
        // What the canvases of a stage are in.
        QQuickItem *canvas = host.layer->parentItem();
        QQuickItem *content = canvas ? canvas->parentItem() : nullptr;
        if (!content) {
            continue;
        }
        const QPointF corner = windowOf(host.layer).topLeft();
        QPointer<QObject> &move = m_moves[content];
        if (!move || host.layer->isVisible()) {
            if (!move) {
                move = newTransform(content).release();
                if (!move) {
                    continue;
                }
                move->setParent(content);
                QQmlListReference(content, "transform").append(move);
            }
            move->setProperty("matrix", QMatrix4x4());
            const QPointF origin = content->mapToScene(QPointF());
            const double scale = content->mapToScene(QPointF(1, 0)).x() - origin.x();
            move->setProperty("matrix", matrixOf((-corner - origin) / scale, 1 / scale));
        }
        setLayer(host.layer, matrixOf(corner, 1));
        for (Behind *behind : openIn(host.layer)) {
            behind->go();
        }
    }
}

void Popups::comeBack() {
    if (m_there == 0 || --m_there > 0) {
        return;
    }
    for (const QPointer<QObject> &move : std::as_const(m_moves)) {
        if (move) {
            move->setProperty("matrix", QMatrix4x4());
        }
    }
    toWindow();
    for (const Host &host : std::as_const(m_hosts)) {
        for (Behind *behind : host.layer ? openIn(host.layer) : QList<Behind *>()) {
            behind->show();
        }
    }
}

void Popups::comeBackForGood() {
    m_opening.clear();
    if (m_there > 0) {
        m_there = 1;
        comeBack();
    }
}

void Popups::setLayer(QQuickItem *layer, const QMatrix4x4 &matrix) {
    auto *transform = layer->findChild<QObject *>(QLatin1String(kLayerTransform), Qt::FindDirectChildrenOnly);
    if (!transform) {
        transform = newTransform(layer).release();
        if (!transform) {
            return;
        }
        transform->setParent(layer);
        transform->setObjectName(QLatin1String(kLayerTransform));
        QQmlListReference(layer, "transform").append(transform);
    }
    transform->setProperty("matrix", matrix);
}

// Gives the layers the window's coordinates, wherever the stage has their canvas.
void Popups::toWindow() {
    for (const Host &host : std::as_const(m_hosts)) {
        if (const QQuickItem *canvas = host.layer && !host.own ? host.layer->parentItem() : nullptr) {
            const QPointF corner = canvas->mapFromScene(QPointF());
            setLayer(host.layer, matrixOf(corner, canvas->mapFromScene(QPointF(1, 0)).x() - corner.x()));
        }
    }
}

bool Popups::eventFilter(QObject *window, QEvent *event) {
    // Before a frame Qt places anew each popup that moved. Asked for here, for it to be the last.
    if (event->type() == QEvent::UpdateRequest && m_due && m_cue) {
        m_cue->polish();
    }
    // Two stages side by side share the one overlay: it goes with the pointer, and the keyboard.
    if (event->type() == QEvent::KeyPress && m_overlay) {
        if (const Host *host = hostOf(m_overlay->window()->activeFocusItem()); host && host->layer->isVisible()) {
            seat(host->layer);
        }
    }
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
        if (!host.own && host.holder && host.layer && (has(host.holder, item) || has(host.layer, item))) {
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
    // The review's own come from its files. Any other is of a prototype that is still loading, and
    // is looked at again once that is here.
    const auto from = [](const QObject *object) {
        const QQmlContext *context = qmlContext(object);
        return context ? context->baseUrl().adjusted(QUrl::RemoveFilename) : QUrl();
    };
    for (const Host &host : m_hosts) {
        if (host.own && host.layer && from(popup) == from(host.layer)) {
            return &host;
        }
    }
    return nullptr;
}

// Gives a popup in something else of the review's window the overlay for it, which has the size of
// the app's; a drawer what has the canvas's, whose edges it goes to. As soon as its prototype is
// loaded: what is bound to the parent looks again.
void Popups::putInWindow(QObject *popup, const Host &host) {
    const QQuickItem *around = parentOf(popup);
    if (!around || (around != m_overlay && !around->isAncestorOf(host.layer))) {
        return;
    }
    QQuickItem *in = popup->inherits("QQuickDrawer") ? host.holder.data() : m_overlay.data();
    if (around != in) {
        popup->setProperty("parent", QVariant::fromValue(in));
    }
}

void Popups::meet() {
    for (const QQuickItem *item : m_overlay->childItems()) {
        // Once its item and what dims the rest are in, and just before Qt places it. The popup
        // tells this while it opens, right after its item came into the overlay; and that it is
        // visible right after it was placed.
        if (const QObject *popup = item->QObject::parent(); isPopup(popup)) {
            connect(popup, SIGNAL(aboutToShow()), this, SLOT(opening()), Qt::UniqueConnection);
            connect(popup, SIGNAL(visibleChanged()), this, SLOT(opened()), Qt::UniqueConnection);
        }
    }
    // For what comes in otherwise.
    QMetaObject::invokeMethod(this, &Popups::adopt, Qt::QueuedConnection);
}

void Popups::opening() {
    adopt();
    // Wherever the pointer is: a prototype may open one by itself.
    if (const Host *host = hostFor(sender()); host && !host->own && host->layer->isVisible()) {
        seat(host->layer);
    }
    // More than one if placing it has the prototype open another.
    m_opening << sender();
    go();
    // At the latest: it may not get as far as opened().
    QMetaObject::invokeMethod(this, &Popups::comeBackForGood, Qt::QueuedConnection);
}

void Popups::opened() {
    if (!m_opening.removeOne(sender())) {
        return;
    }
    for (const Host &host : std::as_const(m_hosts)) {
        for (Behind *behind : host.layer ? openIn(host.layer) : QList<Behind *>()) {
            if (behind->popup() == sender()) {
                behind->setPlaced(true);
            }
        }
    }
    comeBack();
}

void Popups::adopt() {
    if (!m_overlay) {
        return;
    }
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
        const bool own = host->own;
        // An item that changes its place gives up the keyboard.
        const bool focused = item->hasActiveFocus();
        auto *behind = new Behind(this, popup, item, layer, own);
        behind->setZ(item->z());
        if (dimmer) {
            behind->dimWith(dimmer);
        }
        if (!own) {
            putInWindow(popup, *host);
        }
        {
            // The styles' dialogs show their title, and have their corners, only while this
            // item is in the overlay (`visible: parent?.parent === Overlay.overlay &&
            // control.title`): their bindings are not told that it left.
            const QSignalBlocker blocker(item);
            item->setParentItem(layer);
        }
        behind->follow();
        if (popup->inherits("QQuickDialog")) {
            connect(popup, SIGNAL(titleChanged()), this, SLOT(keepHeader()), Qt::UniqueConnection);
        }
        connect(behind, &QObject::destroyed, this, &Popups::look);
        if (focused) {
            item->forceActiveFocus(Qt::PopupFocusReason);
        }
        look();
    }
    // One that is made modal while it is open gets what dims the rest only then.
    if (auto *dimmer = m_overlay->property("_q_dimmerItem").value<QQuickItem *>(); dimmer && loose.contains(dimmer)) {
        for (const Host &host : std::as_const(m_hosts)) {
            for (Behind *behind : host.layer ? openIn(host.layer) : QList<Behind *>()) {
                if (dimmer && !behind->isDimmed() && behind->popup()->property("dim").toBool()) {
                    behind->dimWith(std::exchange(dimmer, nullptr));
                }
            }
        }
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

// Before every frame is drawn, since nothing tells of a change of where an item is in the window.
void Popups::place() {
    const bool there = m_there > 0;
    comeBackForGood();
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
    toWindow();
    bool switched = false;
    for (Host &host : m_hosts) {
        // Qt does not follow with a popup while it is hidden.
        const bool wasShown = std::exchange(host.shown, host.layer && host.layer->isVisible());
        switched = switched || wasShown != host.shown;
        const QList<Behind *> open = host.shown ? openIn(host.layer) : QList<Behind *>();
        // Those Qt has moved meanwhile, as when the stage changes.
        const bool astray = std::any_of(open.begin(), open.end(), [&](const Behind *behind) { return !behind->isPlaced(); });
        if (!host.own && !open.isEmpty() && (astray || !wasShown)) {
            go();
            nudge(host.holder);
            nudge(m_overlay);
            nudgeSize(host.layer);  // those opened from another
            for (Behind *behind : open) {
                behind->setPlaced(true);
            }
            comeBack();
        }
        for (Behind *behind : open) {
            behind->show();
        }
    }
    if (switched) {
        look();
    }
    // The input method was told of a field there.
    if (QQuickItem *focused = there ? m_overlay->window()->activeFocusItem() : nullptr; focused && QGuiApplication::focusObject() == focused && hostOf(focused)) {
        QGuiApplication::inputMethod()->setInputItemTransform(focused->itemTransform(nullptr, nullptr));
        QGuiApplication::inputMethod()->update(Qt::ImCursorRectangle);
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
