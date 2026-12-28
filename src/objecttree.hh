#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>

namespace protoboard {

// The objects of a prototype and what each is called: its path from the root ("" the root,
// "car/camera"), the same from run to run, since a draft's captures restore in another process.

// Whether an object only says how others change: a Behavior, a Transition.
bool eases(const QObject *object);

// The names of the objects in one tree, both ways.
struct Tree {
    QList<QPair<QString, QObject *>> objects;  // a parent before what is in it
    QHash<const QObject *, QString> paths;
    QHash<QString, QObject *> byPath;
};

Tree treeOf(QObject *root);

// What an object's type is called in QML: "Text", "StatusTile".
QString typeOf(const QObject *object);

}  // namespace protoboard
