#pragma once

#include "sourceadapter.hh"

#include <QList>
#include <QString>
#include <QStringList>

class QObject;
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
// false, having logged why, when the window could not be loaded, and false without any window,
// having said why on stdout, when the round cannot be opened (a mistake in round.json). The app exits once the
// reviewer submits (exit code 0) or closes the window (exit code 2), after feedback.json
// has been written into `dir`.
//
// With `--protoboard-check` among the app's arguments it reviews nothing: it renders
// every prototype in every scenario into `dir`/check/, writes check.json, and exits 0
// when round.json was good and every view loaded with good data, 1 otherwise.
//
// $PROTOBOARD_QML_DIR, pointing at a checkout's qml/ folder, loads the review window from
// there instead of from the compiled module, so editing the reviewer itself needs no
// rebuild.
bool open(QQmlApplicationEngine &engine, const QString &dir);

// The same, with the host's data sources, so that a scenario's `sources` in round.json
// can feed them (see SourceAdapter). The host owns the adapters and keeps them alive
// until the app exits. Returns false, having logged why, when an adapter is null, is
// named outside [a-z][a-z0-9-]*, shares its name with another, or lives on another
// thread than the engine, and when a PropertySource has no object or one on another
// thread.
//
// `web`: what lets a round have web pages for prototypes, which web::open() (web.hh) passes;
// without it, a round that has some does not open.
bool open(QQmlApplicationEngine &engine, const QString &dir, const QList<SourceAdapter *> &sources, QObject *web = nullptr);

}  // namespace protoboard
