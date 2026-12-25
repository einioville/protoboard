#pragma once

#include "protoboard.hh"

// Reviews of web pages: rounds whose prototypes are HTML files or addresses, shown by Qt
// WebEngine. The program `protoboard-web` is all a web project needs; an app that is a Qt
// host too links Protoboard::Web and calls these instead of protoboard::open().
namespace protoboard::web {

// Sets up Qt WebEngine. Call it before the QGuiApplication is made.
void initialize();

// As protoboard::open(), for a round that may have pages in it: with the data sources of the
// project's .protoboard/web.json, and `sources` beside them.
bool open(QQmlApplicationEngine &engine, const QString &dir, const QList<SourceAdapter *> &sources = {});

}  // namespace protoboard::web
