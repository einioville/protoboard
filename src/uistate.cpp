#include "uistate.hh"

#include "convert.hh"
#include "popups.hh"

#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaProperty>
#include <QPointF>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuaternion>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRectF>
#include <QRegularExpression>
#include <QSet>
#include <QSizeF>
#include <QUrl>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <cmath>
#include <optional>

namespace protoboard {

namespace {

constexpr auto kFormat = "protoboard-state/1";
constexpr auto kObjectKey = "$object";  // a reference to an object of the tree, by its path
constexpr auto kTypeKey = "$type";      // in a `var`: a value type JSON has no form for
constexpr auto kPlaceKey = "$place";    // of a popup placed in the window: see placed()

// How often, and at most how many times, what follows from a state is looked at again.
constexpr int kPassMs = 30;
constexpr int kMaxPasses = 15;

bool eases(const QObject *object) { return object->inherits("QQuickBehavior") || object->inherits("QQuickTransition"); }

// The names of the objects in one tree, both ways.
struct Tree {
    QList<QPair<QString, QObject *>> objects;  // a parent before what is in it
    QHash<const QObject *, QString> paths;
    QHash<QString, QObject *> byPath;
};

// What an object is called among its siblings: its id, else its type, and for a delegate
// its index too.
QString nameOf(const QObject *object, const QQmlContext *around) {
    QQmlContext *context = qmlContext(object);
    const bool ownContext = context && context != around;
    // The root of a component is named where the component is used.
    const QQmlContext *named = context && context->contextObject() == object ? context->parentContext() : context;
    QString name = named ? named->nameForObject(object) : QString();
    if (name.isEmpty()) {
        // QML types carry numbers that differ from run to run: "Tile_QMLTYPE_12_QML_34".
        static const QRegularExpression suffix(QStringLiteral("(_QML(TYPE)?_\\d+)+$"));
        name = QString::fromLatin1(object->metaObject()->className()).remove(suffix);
        name.remove(0, name.lastIndexOf(QLatin1Char(':')) + 1);
    }
    if (ownContext) {
        bool isIndex = false;
        const int index = context->contextProperty(QStringLiteral("index")).toInt(&isIndex);
        if (isIndex) {
            name += QStringLiteral("[%1]").arg(index);
        }
    }
    return name;
}

// What belongs to an object: what QML made in it, and the items shown in it (a Repeater's or
// a Loader's among them). Qt's own helper objects, which QML did not make, are left out, and
// so is what only says how to change: a State's changes, a Behavior's animation.
QList<QObject *> partsOf(const QObject *object) {
    QList<QObject *> parts;
    if (eases(object) || object->inherits("QQuickState")) {
        return parts;
    }
    for (QObject *child : object->children()) {
        if (qmlContext(child) || qobject_cast<QQuickItem *>(child) || child->inherits("QQuickPen")) {
            parts << child;
        }
    }
    if (const auto *item = qobject_cast<const QQuickItem *>(object)) {
        for (QQuickItem *child : item->childItems()) {
            if (child->QObject::parent() != object) {
                parts << child;
            }
        }
    }
    return parts;
}

void collect(QObject *object, const QString &path, Tree *tree) {
    if (tree->paths.contains(object)) {
        return;
    }
    tree->objects.append({path, object});
    tree->paths.insert(object, path);
    tree->byPath.insert(path, object);
    const QQmlContext *context = qmlContext(object);
    QHash<QString, int> seen;
    for (QObject *part : partsOf(object)) {
        QString name = nameOf(part, context);
        if (const int nth = ++seen[name]; nth > 1) {
            name += QStringLiteral("#%1").arg(nth);
        }
        collect(part, path.isEmpty() ? name : path + QLatin1Char('/') + name, tree);
    }
}

Tree treeOf(QObject *root) {
    Tree tree;
    if (root) {
        collect(root, QString(), &tree);
    }
    return tree;
}

template <typename... Numbers>
QJsonValue numbers(Numbers... n) {
    return (std::isfinite(double(n)) && ...) ? QJsonValue(QJsonArray{double(n)...}) : QJsonValue(QJsonValue::Undefined);
}

// `value` as JSON, or undefined when it is of a kind a state does not keep.
QJsonValue encode(const QVariant &value, const Tree &tree, bool inVar = false) {
    const QMetaType type = value.metaType();
    if (type.flags().testFlag(QMetaType::PointerToQObject)) {
        const QObject *object = value.value<QObject *>();
        if (!object) {
            return QJsonValue::Null;
        }
        const auto path = tree.paths.constFind(object);
        return path == tree.paths.cend() ? QJsonValue(QJsonValue::Undefined)
                                         : QJsonValue(QJsonObject{{QLatin1String(kObjectKey), *path}});
    }
    if (type.flags().testFlag(QMetaType::IsEnumeration)) {
        return value.toInt();
    }
    const auto typed = [&](const QJsonValue &json) -> QJsonValue {
        return inVar && !json.isUndefined()
            ? QJsonValue(QJsonObject{{QLatin1String(kTypeKey), QString::fromLatin1(type.name())}, {QStringLiteral("value"), json}})
            : json;
    };
    switch (type.id()) {
    case QMetaType::Bool:
        return value.toBool();
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Float:
    case QMetaType::Double:
        return std::isfinite(value.toDouble()) ? QJsonValue(value.toDouble()) : QJsonValue(QJsonValue::Undefined);
    case QMetaType::QString:
        return value.toString();
    case QMetaType::QUrl:
        return typed(value.toUrl().toString());
    case QMetaType::QColor:
        return typed(value.value<QColor>().name(QColor::HexArgb));
    case QMetaType::QDateTime:
        return typed(value.toDateTime().toString(Qt::ISODateWithMs));
    case QMetaType::QPointF: {
        const QPointF p = value.toPointF();
        return typed(numbers(p.x(), p.y()));
    }
    case QMetaType::QSizeF: {
        const QSizeF s = value.toSizeF();
        return typed(numbers(s.width(), s.height()));
    }
    case QMetaType::QRectF: {
        const QRectF r = value.toRectF();
        return typed(numbers(r.x(), r.y(), r.width(), r.height()));
    }
    case QMetaType::QVector2D: {
        const auto v = value.value<QVector2D>();
        return typed(numbers(v.x(), v.y()));
    }
    case QMetaType::QVector3D: {
        const auto v = value.value<QVector3D>();
        return typed(numbers(v.x(), v.y(), v.z()));
    }
    case QMetaType::QVector4D: {
        const auto v = value.value<QVector4D>();
        return typed(numbers(v.x(), v.y(), v.z(), v.w()));
    }
    case QMetaType::QQuaternion: {
        const auto q = value.value<QQuaternion>();
        return typed(numbers(q.scalar(), q.x(), q.y(), q.z()));
    }
    case QMetaType::QVariantList:
    case QMetaType::QStringList: {
        // All of it, or none.
        QJsonArray list;
        for (const QVariant &entry : value.toList()) {
            const QJsonValue json = encode(entry, tree, true);
            if (json.isUndefined()) {
                return json;
            }
            list << json;
        }
        return list;
    }
    case QMetaType::QVariantMap: {
        QJsonObject object;
        const QVariantMap map = value.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            const QJsonValue json = encode(it.value(), tree, true);
            if (json.isUndefined()) {
                return json;
            }
            object.insert(it.key(), json);
        }
        return object;
    }
    default:
        break;
    }
    if (type == QMetaType::fromType<QJSValue>()) {
        const auto js = value.value<QJSValue>();
        return js.isCallable() || js.isUndefined() ? QJsonValue(QJsonValue::Undefined) : encode(js.toVariant(), tree, true);
    }
    // list<int> and its like.
    if (value.canConvert<QVariantList>()) {
        return encode(value.value<QVariantList>(), tree);
    }
    return QJsonValue::Undefined;
}

// The value of type `type` that encode() wrote as `json`; none when there is none.
std::optional<QVariant> decode(const QJsonValue &json, QMetaType type, const Tree &tree) {
    const QJsonArray list = json.toArray();
    const auto n = [&](int i) { return list.at(i).toDouble(); };
    if (json.isObject() && json.toObject().contains(QLatin1String(kObjectKey))) {
        QObject *object = tree.byPath.value(json.toObject().value(QLatin1String(kObjectKey)).toString());
        if (!object) {
            return {};
        }
        QVariant value = QVariant::fromValue(object);
        return type.flags().testFlag(QMetaType::PointerToQObject) && !value.convert(type) ? std::nullopt
                                                                                          : std::optional(value);
    }
    if (type.flags().testFlag(QMetaType::PointerToQObject)) {
        return json.isNull() ? std::optional(QVariant(type, nullptr)) : std::nullopt;
    }
    switch (type.id()) {
    case QMetaType::QColor:
        return QVariant(QColor(json.toString()));
    case QMetaType::QUrl:
        return QVariant(QUrl(json.toString()));
    case QMetaType::QDateTime:
        return QVariant(QDateTime::fromString(json.toString(), Qt::ISODateWithMs));
    case QMetaType::QPointF:
        return QVariant(QPointF(n(0), n(1)));
    case QMetaType::QSizeF:
        return QVariant(QSizeF(n(0), n(1)));
    case QMetaType::QRectF:
        return QVariant(QRectF(n(0), n(1), n(2), n(3)));
    case QMetaType::QVector2D:
        return QVariant::fromValue(QVector2D(float(n(0)), float(n(1))));
    case QMetaType::QVector3D:
        return QVariant::fromValue(QVector3D(float(n(0)), float(n(1)), float(n(2))));
    case QMetaType::QVector4D:
        return QVariant::fromValue(QVector4D(float(n(0)), float(n(1)), float(n(2)), float(n(3))));
    case QMetaType::QQuaternion:
        return QVariant::fromValue(QQuaternion(float(n(0)), float(n(1)), float(n(2)), float(n(3))));
    default:
        break;
    }
    if (type == QMetaType::fromType<QVariant>() || type == QMetaType::fromType<QJSValue>()) {
        // A `var`: what is in it says its own type.
        if (json.isArray()) {
            QVariantList values;
            for (const QJsonValue &entry : list) {
                const auto value = decode(entry, type, tree);
                if (!value) {
                    return {};
                }
                values << *value;
            }
            return values;
        }
        if (json.isObject()) {
            const QJsonObject object = json.toObject();
            if (object.contains(QLatin1String(kTypeKey))) {
                const QMetaType inner = QMetaType::fromName(object.value(QLatin1String(kTypeKey)).toString().toLatin1());
                return inner.isValid() ? decode(object.value(QStringLiteral("value")), inner, tree) : std::nullopt;
            }
            QVariantMap values;
            for (auto it = object.begin(); it != object.end(); ++it) {
                const auto value = decode(it.value(), type, tree);
                if (!value) {
                    return {};
                }
                values.insert(it.key(), *value);
            }
            return values;
        }
        return json.isNull() ? QVariant::fromValue(nullptr) : json.toVariant();
    }
    if (json.isArray()) {
        // list<int> and its like, an entry at a time.
        const QMetaType entryType = entryTypeOf(type);
        if (!entryType.isValid()) {
            return {};
        }
        QVariantList values;
        for (const QJsonValue &entry : list) {
            const auto value = decode(entry, entryType, tree);
            if (!value) {
                return {};
            }
            values << *value;
        }
        return listOf(type, values);
    }
    QVariant value = json.toVariant();
    return value.convert(type) ? std::optional(value) : std::nullopt;
}

// Whether two encoded values are the same, but for the last digits of a computed number.
bool same(const QJsonValue &a, const QJsonValue &b) {
    if (a.isDouble() && b.isDouble()) {
        const double x = a.toDouble(), y = b.toDouble();
        return std::abs(x - y) <= 1e-5 * std::max({1.0, std::abs(x), std::abs(y)});
    }
    if (a.isArray() && b.isArray()) {
        const QJsonArray x = a.toArray(), y = b.toArray();
        return x.size() == y.size() && std::equal(x.begin(), x.end(), y.begin(), same);
    }
    return a == b;
}

// The properties a state keeps of each type, looked up once per walk.
class Properties {
public:
    const QList<QMetaProperty> &of(const QObject *object) {
        const QMetaObject *meta = object->metaObject();
        if (const auto known = m_byType.constFind(meta); known != m_byType.cend()) {
            return *known;
        }
        // `focus` belongs to the window: put back, it would take the keyboard from the note
        // being typed. `parent` places the object in the tree the paths are of. What eases has
        // no state of its own.
        static const QSet<QByteArray> left{"focus", "parent", "objectName"};
        QList<QMetaProperty> kept;
        QSet<QByteArray> names;
        for (int i = eases(object) ? -1 : meta->propertyCount() - 1; i >= 0; --i) {
            const QMetaProperty property = meta->property(i);
            const QByteArray name = property.name();
            // The most derived of a name is the one QML sees.
            if (names.contains(name)) {
                continue;
            }
            names.insert(name);
            if (property.isReadable() && property.isWritable() && !left.contains(name)
                && !property.metaType().flags().testFlag(QMetaType::IsQmlList)) {
                kept << property;
            }
        }
        return *m_byType.insert(meta, kept);
    }

private:
    QHash<const QMetaObject *, QList<QMetaProperty>> m_byType;
};

// The item a popup is shown with, null for what is no popup.
const QQuickItem *popupItemOf(const QObject *object) {
    if (object->inherits("QQuickPopup")) {
        for (const QObject *child : object->children()) {
            if (child->inherits("QQuickPopupItem")) {
                return qobject_cast<const QQuickItem *>(child);
            }
        }
    }
    return nullptr;
}

// The place of an open popup that is in the window rather than at an item, as [at an item after
// all, side along x, along y (PopupPlace), the window's width, height]: undefined for any other.
QJsonValue placeOf(const QObject *object, const QQuickWindow *window) {
    const QQuickItem *item = popupItemOf(object);
    const auto place = item && item->parentItem() && window ? PopupPlace::of(object) : std::nullopt;
    return place ? QJsonValue(QJsonArray{place->atItem, place->sideX, place->sideY, window->width(), window->height()}) : QJsonValue::Undefined;
}

// The saved properties of an object, for a popup with a place as they are in a window of this
// size: one centred in the window it was made in is centred in this one.
QJsonObject placed(QObject *object, QJsonObject saved, const QQuickWindow *window) {
    const QJsonArray place = saved.value(QLatin1String(kPlaceKey)).toArray();
    if (place.size() != 5 || !window || !popupItemOf(object)) {
        return saved;
    }
    const PopupPlace kept{place.at(0).toBool(), place.at(1).toInt(), place.at(2).toInt()};
    kept.keepWith(object);
    const auto move = [&](const char *name, int side, double by) {
        if (const QJsonValue at = saved.value(QLatin1String(name)); at.isDouble() && !kept.atItem) {
            saved.insert(QLatin1String(name), at.toDouble() + (side == 0 ? by / 2 : side < 0 ? 0 : by));
        }
    };
    move("x", kept.sideX, window->width() - place.at(3).toDouble());
    move("y", kept.sideY, window->height() - place.at(4).toDouble());
    return saved;
}

// An item's `visible` and `enabled` read false whenever its parent's do: then they say
// nothing of the item itself, and written back would hide it for good. A closed popup's
// position is where it was last open, or zero, whatever it was given; its own item's is one
// in the review window.
bool saysNothing(const QObject *object, const char *name) {
    if (qstrcmp(name, "x") == 0 || qstrcmp(name, "y") == 0) {
        const QQuickItem *popupItem = popupItemOf(object);
        return object->inherits("QQuickPopupItem") || (popupItem && !popupItem->parentItem());
    }
    const auto *item = qobject_cast<const QQuickItem *>(object);
    const QQuickItem *parent = item ? item->parentItem() : nullptr;
    return parent
        && ((qstrcmp(name, "visible") == 0 && !parent->isVisible()) || (qstrcmp(name, "enabled") == 0 && !parent->isEnabled()));
}

// What mostly follows from the rest (a text's width, a page's visibility): written only when
// it still differs once the rest is in place, since writing it is not the same as its
// following (an item given a width no longer takes its text's).
bool follows(const QMetaProperty &property) {
    static const QSet<QByteArray> names{"x", "y", "width", "height", "implicitWidth", "implicitHeight",
                                        "baselineOffset", "contentWidth", "contentHeight", "visible", "enabled"};
    return names.contains(property.name());
}

bool isAnimation(const QObject *object) { return object->inherits("QQuickAbstractAnimation"); }

// Whether `running` of the object is a clock's: an animation's, a timer's.
bool isClock(const QObject *object) {
    return isAnimation(object) || object->inherits("QQmlTimer") || object->inherits("QQuickFrameAnimation");
}

// Stops what would carry the prototype on from the state: whatever did not run in it, and
// what ends by itself (a swing under way, a pending timeout), which then moves it. Nothing is
// started: a run begun anew starts from its beginning, not from where it was.
bool halt(QObject *object, const QJsonObject &saved) {
    const QObject *owner = object->parent();
    if (!isClock(object) || !object->property("running").toBool()
        || (isAnimation(object) && owner
            && (isAnimation(owner) || eases(owner)))) {
        return false;
    }
    const bool endless = isAnimation(object) ? object->property("loops").toInt() < 0
                                             : !object->inherits("QQmlTimer") || object->property("repeat").toBool();
    if (endless && saved.value(QStringLiteral("running")).toBool()) {
        return false;
    }
    object->setProperty("running", false);
    return true;
}

// Writes what differs from `state`, and what follows from the rest too when `all`. Returns
// how much it wrote.
int apply(QObject *root, const QJsonObject &state, bool all) {
    const QJsonObject objects = state.value(QStringLiteral("objects")).toObject();
    const Tree tree = treeOf(root);
    Properties properties;
    int written = 0;

    // A popup that opens again takes the keyboard, which may be in the note being typed.
    const auto *rootItem = qobject_cast<QQuickItem *>(root);
    const QQuickWindow *window = rootItem ? rootItem->window() : nullptr;
    const QPointer<QQuickItem> typing = window ? window->activeFocusItem() : nullptr;

    // An eased property would only set out for its value.
    QList<QPair<QPointer<QObject>, bool>> easing;
    for (const auto &[path, object] : tree.objects) {
        if (eases(object)) {
            easing.append({object, object->property("enabled").toBool()});
            object->setProperty("enabled", false);
        }
    }

    // Writing one property may destroy objects (a Loader's), so each is looked at again.
    QList<QPair<QString, QPointer<QObject>>> alive;
    for (const auto &[path, object] : tree.objects) {
        if (objects.contains(path)) {
            alive.append({path, object});
        }
    }
    const auto write = [&](QObject *object, const QMetaProperty &property, const QJsonValue &saved) {
        if (saved.isUndefined() || saysNothing(object, property.name())
            || same(encode(property.read(object), tree), saved)) {
            return;
        }
        // Its binding brings it back once what it reads is back. Of the properties that lose
        // their binding when written from C++, all can say they have one.
        if (property.isBindable() && property.bindable(object).hasBinding()) {
            return;
        }
        if (const auto value = decode(saved, property.metaType(), tree); value && property.write(object, *value)) {
            ++written;
        }
    };

    for (const auto &[path, object] : std::as_const(alive)) {
        if (object) {
            written += halt(object, objects.value(path).toObject());
        }
    }
    // An item's `state` before the properties it changes: it remembers what they were.
    for (const auto &[path, object] : std::as_const(alive)) {
        if (qobject_cast<QQuickItem *>(object)) {
            const QMetaObject *meta = object->metaObject();
            write(object, meta->property(meta->indexOfProperty("state")), objects.value(path).toObject().value(QStringLiteral("state")));
        }
    }
    for (const auto &[path, object] : std::as_const(alive)) {
        if (!object) {
            continue;
        }
        const QJsonObject saved = placed(object, objects.value(path).toObject(), window);
        const bool clock = isClock(object);
        for (const QMetaProperty &property : properties.of(object)) {
            if (!object) {
                break;
            }
            if ((all || !follows(property)) && !(clock && qstrcmp(property.name(), "running") == 0)) {
                write(object, property, saved.value(QLatin1String(property.name())));
            }
        }
    }

    for (const auto &[object, enabled] : std::as_const(easing)) {
        if (object) {
            object->setProperty("enabled", enabled);
        }
    }
    if (typing && typing != window->contentItem() && !rootItem->isAncestorOf(typing) && !typing->hasActiveFocus()) {
        typing->forceActiveFocus();
    }
    return written;
}

}  // namespace

UiState::UiState(QObject *parent) : QObject(parent) {
    m_timer.setInterval(kPassMs);
    connect(&m_timer, &QTimer::timeout, this, &UiState::follow);
}

QJsonObject UiState::capture(QObject *root) {
    const Tree tree = treeOf(root);
    const auto *item = qobject_cast<const QQuickItem *>(root);
    const QQuickWindow *window = item ? item->window() : nullptr;
    Properties properties;
    QJsonObject objects;
    for (const auto &[path, object] : tree.objects) {
        QJsonObject values;
        for (const QMetaProperty &property : properties.of(object)) {
            if (saysNothing(object, property.name())) {
                continue;
            }
            if (const QJsonValue value = encode(property.read(object), tree); !value.isUndefined()) {
                values.insert(QLatin1String(property.name()), value);
            }
        }
        if (const QJsonValue place = placeOf(object, window); !place.isUndefined()) {
            values.insert(QLatin1String(kPlaceKey), place);
        }
        objects.insert(path, values);
    }
    return {{QStringLiteral("format"), QLatin1String(kFormat)}, {QStringLiteral("objects"), objects}};
}

QByteArray UiState::toText(const QJsonObject &state) {
    const auto line = [](const QJsonValue &value) {
        // As the one entry of an array, since a document takes no bare value; without its brackets.
        return QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact).chopped(1).mid(1);
    };
    const QJsonObject objects = state.value(QStringLiteral("objects")).toObject();
    QByteArray text = "{\"format\":" + line(state.value(QStringLiteral("format"))) + ",\"objects\":{";
    const char *separator = "\n";
    for (auto it = objects.begin(); it != objects.end(); ++it) {
        text += separator + line(it.key()) + ':' + line(it.value());
        separator = ",\n";
    }
    return text + "\n}}\n";
}

void UiState::restore(QObject *root, const QJsonObject &state) {
    m_root = root;
    m_state = state;
    m_passes = 0;
    m_quiet = 0;
    apply(root, state, false);
    m_timer.start();
}

void UiState::follow() {
    // Done once two looks in a row, a frame or more apart, found nothing out of place.
    m_quiet = m_root && apply(m_root, m_state, true) > 0 ? 0 : m_quiet + 1;
    if (!m_root || m_quiet == 2 || ++m_passes == kMaxPasses) {
        m_timer.stop();
    }
}

void UiState::again() {
    if (m_root) {
        apply(m_root, m_state, true);
    }
}

void UiState::forget() {
    m_timer.stop();
    m_root = nullptr;
    m_state = {};
}

}  // namespace protoboard
