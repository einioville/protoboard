#include "protoboard.hh"

#include "session.hh"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QRegularExpression>
#include <QSet>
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
    return open(engine, dir, {});
}

bool open(QQmlApplicationEngine &engine, const QString &dir, const QList<SourceAdapter *> &sources, QObject *web) {
    static const QRegularExpression namePattern(QStringLiteral("\\A[a-z][a-z0-9-]*\\z"));
    QSet<QString> names;
    for (SourceAdapter *source : sources) {
        if (!source) {
            qWarning("protoboard: a data source passed to open() is null");
            return false;
        }
        if (!namePattern.match(source->name()).hasMatch()) {
            qWarning("protoboard: data source \"%s\" is not named in lower-case letters, digits and dashes",
                     qPrintable(source->name()));
            return false;
        }
        if (names.contains(source->name())) {
            qWarning("protoboard: two data sources are named \"%s\"", qPrintable(source->name()));
            return false;
        }
        if (source->thread() != engine.thread()) {
            qWarning("protoboard: data source \"%s\" lives on another thread than the engine",
                     qPrintable(source->name()));
            return false;
        }
        if (const auto *property = qobject_cast<PropertySource *>(source)) {
            if (!property->target()) {
                qWarning("protoboard: data source \"%s\" has no object to write (did "
                         "singletonInstance() find the singleton?)",
                         qPrintable(source->name()));
                return false;
            }
            if (property->target()->thread() != engine.thread()) {
                qWarning("protoboard: data source \"%s\" writes a %s that lives on another thread than the engine",
                         qPrintable(source->name()), property->target()->metaObject()->className());
                return false;
            }
        }
        names.insert(source->name());
    }

    // Only a submit or a closed window ends the review, each after writing feedback.json.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    const bool checking = QCoreApplication::arguments().contains(QStringLiteral("--protoboard-check"));
    // Feeds the sources the first scenario's data before the window, and so any
    // prototype, is created.
    auto *session = new Session(dir, checking, sources, web, &engine);
    // The agent is the one who can mend its round, so it hears of it at once: a window would
    // only tell the reviewer, and keep the agent waiting until it is closed.
    if (!session->error().isEmpty()) {
        session->refuse();
        return false;
    }
    if (checking) {
        session->watch(&engine);
    }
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
