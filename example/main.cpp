#include "powerhistory.hh"
#include "powersource.hh"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QSurfaceFormat>
#include <QtQml/QQmlExtensionPlugin>

#include <protoboard.hh>

Q_IMPORT_QML_PLUGIN(ProtoboardPlugin)

int main(int argc, char *argv[]) {
    // For scene-round: Qt Quick 3D needs a core context, and offscreen, where a check runs,
    // Mesa gives an older one unless asked.
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setVersion(4, 1);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);

    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    if (const QString round = protoboard::roundDir(app.arguments()); !round.isEmpty()) {
        // The data a round can feed: the phase history the graph pulls, written as the
        // backend's packets, and the meter's settings, written straight into properties.
        auto *history = engine.singletonInstance<PowerHistory *>("Demo", "PowerHistory");
        auto *phases = new PowerHistorySource(history, &engine);
        auto *meter = new protoboard::PropertySource(QStringLiteral("meter"), history, &engine);
        return protoboard::open(engine, round, {phases, meter}) ? QGuiApplication::exec() : 1;
    }
    engine.loadFromModule("Demo", "Main");
    return engine.rootObjects().isEmpty() ? 1 : QGuiApplication::exec();
}
