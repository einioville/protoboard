#include "web.hh"

#include "webproject.hh"

#include <QHostAddress>
#include <QQmlApplicationEngine>
#include <QTcpServer>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

namespace protoboard::web {

namespace {
constexpr auto kPortVariable = "QTWEBENGINE_REMOTE_DEBUGGING";
constexpr auto kFlagsVariable = "QTWEBENGINE_CHROMIUM_FLAGS";
}  // namespace

void initialize() {
    // What a page has of a phone, and the answers to its requests, go through its DevTools,
    // which WebEngine offers only on a port: one that is free now, on this machine only.
    if (qEnvironmentVariableIsEmpty(kPortVariable)) {
        QTcpServer probe;
        probe.listen(QHostAddress::LocalHost);
        qputenv(kPortVariable, "127.0.0.1:" + QByteArray::number(probe.serverPort()));
    }
    // WebEngine would let every origin in; a page in a browser is to have no way to them.
    if (const QByteArray flags = qgetenv(kFlagsVariable); !flags.contains("--remote-allow-origins")) {
        qputenv(kFlagsVariable, (flags + " --remote-allow-origins=http://" + qgetenv(kPortVariable)).trimmed());
    }
    QtWebEngineQuick::initialize();
}

bool open(QQmlApplicationEngine &engine, const QString &dir, const QList<SourceAdapter *> &sources) {
    const int port = qgetenv(kPortVariable).split(':').constLast().toInt();
    auto *project = new WebProject(dir, port, &engine);
    return protoboard::open(engine, dir, project->sources() + sources, project);
}

}  // namespace protoboard::web
