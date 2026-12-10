#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>

#include <protoboard.hh>

Q_IMPORT_QML_PLUGIN(ProtoboardPlugin)

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    if (const QString round = protoboard::roundDir(app.arguments()); !round.isEmpty()) {
        return protoboard::open(engine, round) ? QGuiApplication::exec() : 1;
    }
    engine.loadFromModule("Demo", "Main");
    return engine.rootObjects().isEmpty() ? 1 : QGuiApplication::exec();
}
