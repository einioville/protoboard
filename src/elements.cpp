#include "elements.hh"

#include "objecttree.hh"

#include <QColor>
#include <QJSValue>
#include <QPointer>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlError>
#include <QQmlInfo>
#include <QQuickItem>
#include <QTransform>
#include <QUrl>

#include <algorithm>

namespace protoboard {

namespace {

// Whether a QML file is Qt's own: a control's in its style.
bool isQts(const QUrl &file) { return file.path().startsWith(QLatin1String("/qt-project.org/imports/Qt")); }

// The contexts `object` is written in, from the inside out: more than one for the root of a
// component, which is written there and where the component is used. Where the prototype itself
// is used is the stage, which has nothing to say of it.
QList<QQmlContext *> contextsOf(const QObject *object, bool isPrototype) {
    QList<QQmlContext *> contexts;
    for (QQmlContext *context = qmlContext(object); context; context = context->parentContext()) {
        const bool isRoot = context->contextObject() == object;
        if (isRoot || !isPrototype) {
            contexts << context;
        }
        if (!isRoot) {
            break;
        }
    }
    return contexts;
}

bool isWritten(const QObject *object) {
    const QList<QQmlContext *> contexts = contextsOf(object, false);
    return std::any_of(contexts.begin(), contexts.end(), [](const QQmlContext *context) { return !isQts(context->baseUrl()); });
}

QString idOf(const QObject *object, bool isPrototype) {
    const QList<QQmlContext *> contexts = contextsOf(object, isPrototype);
    for (auto it = contexts.crbegin(); it != contexts.crend(); ++it) {
        // One in Qt's own files is of no use.
        if (const QString id = isQts((*it)->baseUrl()) ? QString() : (*it)->nameForObject(object); !id.isEmpty()) {
            return id;
        }
    }
    return {};
}

// What there is of an item to point at.
enum class Ink { None, Outline, Solid };

Ink inkOf(const QQuickItem *item) {
    // A control that takes a press is solid all over: a row of a list has no background until it
    // is highlighted.
    if (item->inherits("QQuickControl") && item->acceptedMouseButtons() != Qt::NoButton) {
        return Ink::Solid;
    }
    if (!item->flags().testFlag(QQuickItem::ItemHasContents)) {
        return Ink::None;
    }
    const auto seen = [](const QObject *object) { return object->property("color").value<QColor>().alpha() > 0; };
    if (item->inherits("QQuickRectangle")) {
        const auto gradient = item->property("gradient").value<QJSValue>();
        if (seen(item) || !(gradient.isUndefined() || gradient.isNull())) {
            return Ink::Solid;
        }
        // It has a pen once something was said of its border.
        const auto children = item->children();
        const bool bordered = std::any_of(children.begin(), children.end(), [&](const QObject *child) {
            return child->inherits("QQuickPen") && child->property("width").toReal() > 0 && seen(child);
        });
        return bordered ? Ink::Outline : Ink::None;
    }
    return item->inherits("QQuickText") && item->property("text").toString().isEmpty() ? Ink::None : Ink::Solid;
}

}  // namespace

struct Elements::Walk {
    Elements *into;
    const Tree tree;
    const QQuickItem *canvas;

    // `clip`: what is left of the canvas there. `around`: the element `item` is in, -1 for none.
    void visit(QQuickItem *item, const QRectF &clip, int around) {
        if (!item->isVisible() || item->opacity() < 0.01) {
            return;
        }
        const QTransform place = item->itemTransform(const_cast<QQuickItem *>(canvas), nullptr);
        const auto path = tree.paths.constFind(item);
        const bool ours = path != tree.paths.cend();
        const QRectF own = item->boundingRect();
        const QRectF box = place.mapRect(own) & clip;
        int element = around;
        // Whatever the prototype's root is, the prototype is an element.
        if (ours && !box.isEmpty() && (path->isEmpty() || item->inherits("QQuickControl") || isWritten(item))) {
            // A popup is written as such, not as the item it is shown with.
            const QObject *object = item->inherits("QQuickPopupItem") && item->QObject::parent() ? item->QObject::parent() : item;
            const QString text = item->property("text").toString().simplified();
            element = int(into->m_elements.size());
            into->m_elements << Element{tree.paths.value(object, *path), object, typeOf(object),
                                        (text.isEmpty() ? object->property("title").toString().simplified() : text).left(120), box, around};
        }

        QList<QQuickItem *> children = item->childItems();
        std::stable_sort(children.begin(), children.end(), [](const QQuickItem *a, const QQuickItem *b) { return a->z() < b->z(); });
        const QRectF within = item->clip() ? place.mapRect(item->clipRect()) & clip : clip;
        const auto front = std::find_if(children.begin(), children.end(), [](const QQuickItem *child) { return child->z() >= 0; });
        std::for_each(children.begin(), front, [&](QQuickItem *child) { visit(child, within, element); });
        const Ink ink = !ours || element < 0 ? Ink::None : path->isEmpty() ? Ink::Solid : inkOf(item);
        if (ink != Ink::None) {
            into->m_drawn << Drawn{place.map(QPolygonF(own)), clip, element, ink == Ink::Outline, around};
        }
        std::for_each(front, children.end(), [&](QQuickItem *child) { visit(child, within, element); });
    }
};

Elements::Elements(QObject *prototype, const QQuickItem *canvas) {
    if (prototype && canvas) {
        Walk walk{this, treeOf(prototype), canvas};
        walk.visit(const_cast<QQuickItem *>(canvas), QRectF(QPointF(), canvas->size()), -1);
    }
}

QVariantList Elements::at(const QPointF &point) const {
    QVariantList chain;
    const auto isIn = [&](int element, int other) {
        while (element >= 0 && (element = m_elements.at(element).around) != other) {
        }
        return element == other;
    };
    int top = -1;
    int around = -1;  // of an outline found on top
    for (auto drawn = m_drawn.crbegin(); drawn != m_drawn.crend(); ++drawn) {
        if (!drawn->clip.contains(point) || !drawn->shape.containsPoint(point, Qt::OddEvenFill)) {
            continue;
        }
        // An outline is what is pointed at where it is round nothing but itself; one laid over other
        // things (the frame of a list, over its rows) shows them.
        const bool shows = top < 0 || isIn(drawn->element, around);
        if (shows) {
            top = drawn->element;
            around = drawn->around;
        }
        if (!drawn->outline) {
            break;
        }
    }
    for (int i = top; i >= 0; i = m_elements.at(i).around) {
        const Element &element = m_elements.at(i);
        chain << QVariantMap{{QStringLiteral("path"), element.path},
                             {QStringLiteral("id"), element.object ? idOf(element.object, element.path.isEmpty()) : QString()},
                             {QStringLiteral("type"), element.type},
                             {QStringLiteral("text"), element.text},
                             {QStringLiteral("box"), QVariantList{element.box.x(), element.box.y(), element.box.width(), element.box.height()}}};
    }
    return chain;
}

QString sourceOf(QObject *prototype, const QString &path) {
    const Tree tree = treeOf(prototype);
    for (QString at = path;; at.truncate(std::max<qsizetype>(0, at.lastIndexOf(QLatin1Char('/'))))) {
        const QObject *object = tree.byPath.value(at);
        if (QQmlEngine *engine = object ? qmlEngine(object) : nullptr) {
            // Only a warning says where an object is written: one is made, and heard here.
            QQmlError place;
            const bool toLog = engine->outputWarningsToStandardError();
            engine->setOutputWarningsToStandardError(false);
            const auto heard = QObject::connect(engine, &QQmlEngine::warnings, engine,
                                                [&](const QList<QQmlError> &warnings) { place = warnings.value(0); });
            qmlWarning(object) << "a note was made on it in protoboard";
            QObject::disconnect(heard);
            engine->setOutputWarningsToStandardError(toLog);
            if (place.url().isValid() && !isQts(place.url())) {
                const QString file = place.url().isLocalFile() ? place.url().toLocalFile() : place.url().toString();
                return place.line() > 0 ? file + QLatin1Char(':') + QString::number(place.line()) : file;
            }
        }
        if (at.isEmpty()) {
            return {};
        }
    }
}

}  // namespace protoboard
