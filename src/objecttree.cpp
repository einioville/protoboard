#include "objecttree.hh"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRegularExpression>

namespace protoboard {

namespace {

// QML types carry numbers that differ from run to run: "Tile_QMLTYPE_12_QML_34".
QString classOf(const QObject *object) {
    static const QRegularExpression suffix(QStringLiteral("(_QML(TYPE)?_\\d+)+$"));
    QString name = QString::fromLatin1(object->metaObject()->className()).remove(suffix);
    return name.remove(0, name.lastIndexOf(QLatin1Char(':')) + 1);
}

// What an object is called among its siblings: its id, else its type, and for a delegate
// its index too.
QString nameOf(const QObject *object, const QQmlContext *around) {
    QQmlContext *context = qmlContext(object);
    const bool ownContext = context && context != around;
    // The root of a component is named where the component is used.
    const QQmlContext *named = context && context->contextObject() == object ? context->parentContext() : context;
    QString name = named ? named->nameForObject(object) : QString();
    if (name.isEmpty()) {
        name = classOf(object);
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

}  // namespace

bool eases(const QObject *object) { return object->inherits("QQuickBehavior") || object->inherits("QQuickTransition"); }

Tree treeOf(QObject *root) {
    Tree tree;
    if (root) {
        collect(root, QString(), &tree);
    }
    return tree;
}

QString typeOf(const QObject *object) {
    const QString name = classOf(object);
    // Those whose class is not called as they are.
    static const QHash<QString, QString> others{{QStringLiteral("QQuickCanvasItem"), QStringLiteral("Canvas")},
                                                {QStringLiteral("QQuick3DViewport"), QStringLiteral("View3D")}};
    return others.value(name, name.startsWith(QLatin1String("QQuick")) ? name.mid(6) : name);
}

}  // namespace protoboard
