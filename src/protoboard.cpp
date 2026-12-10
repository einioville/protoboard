#include "protoboard.hh"

#include "session.hh"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>

namespace protoboard {

QString roundDir(const QStringList &arguments) {
    const QString flag = QStringLiteral("--protoboard");
    for (qsizetype i = 0; i < arguments.size(); ++i) {
        const QString &arg = arguments.at(i);
        if (arg == flag && i + 1 < arguments.size()) {
            return arguments.at(i + 1);
        }
        if (arg.startsWith(flag + QLatin1Char('='))) {
            return arg.mid(flag.size() + 1);
        }
    }
    return qEnvironmentVariable("PROTOBOARD_ROUND");
}

bool open(QQmlApplicationEngine &engine, const QString &dir) {
    // Only a submit or a closed window ends the review, each after writing feedback.json.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    const bool checking = QCoreApplication::arguments().contains(QStringLiteral("--protoboard-check"));
    auto *session = new Session(dir, checking, &engine);
    engine.setInitialProperties({{QStringLiteral("session"), QVariant::fromValue(session)}});

    const QString qmlDir = qEnvironmentVariable("PROTOBOARD_QML_DIR");
    if (qmlDir.isEmpty()) {
        engine.loadFromModule("Protoboard", "ReviewWindow");
    } else {
        engine.load(QUrl::fromLocalFile(QDir(qmlDir).absoluteFilePath(QStringLiteral("ReviewWindow.qml"))));
    }
    if (engine.rootObjects().isEmpty()) {
        qWarning("protoboard: the review window did not load for %s", qPrintable(dir));
        return false;
    }
    return true;
}

}  // namespace protoboard
