#pragma once

#include <QString>
#include <QStringList>

class QQmlApplicationEngine;

// A protoboard review inside a host Qt Quick app. The host links `protoboardplugin`, adds
// `Q_IMPORT_QML_PLUGIN(ProtoboardPlugin)` to its main.cpp and, when roundDir() names a
// round, calls open() instead of loading its own main QML. The review then runs in the
// host's own engine, so a prototype file imports the host's QML modules and singletons
// exactly as the host's own QML does.
namespace protoboard {

// The round folder named by `--protoboard <dir>` or `--protoboard=<dir>` in `arguments`,
// else by $PROTOBOARD_ROUND, else empty: the host runs as usual.
QString roundDir(const QStringList &arguments);

// Loads the review window for the round in `dir` (its round.json) on `engine`. Returns
// false, having logged why, when the window could not be loaded. The app exits once the
// reviewer submits (exit code 0) or closes the window (exit code 2), after feedback.json
// has been written into `dir`.
//
// With `--protoboard-check` among the app's arguments it reviews nothing: it renders
// every prototype in every scenario into `dir`/check/, writes check.json, and exits 0
// when all of them loaded, 1 otherwise.
//
// $PROTOBOARD_QML_DIR, pointing at a checkout's qml/ folder, loads the review window from
// there instead of from the compiled module, so editing the reviewer itself needs no
// rebuild.
bool open(QQmlApplicationEngine &engine, const QString &dir);

}  // namespace protoboard
