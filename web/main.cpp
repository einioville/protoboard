// protoboard-web: the review window for a web project, which has no Qt app to be the host.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QTextStream>
#include <QtQml/QQmlExtensionPlugin>

#include <web.hh>

Q_IMPORT_QML_PLUGIN(ProtoboardPlugin)

int main(int argc, char *argv[]) {
    protoboard::web::initialize();
    QGuiApplication app(argc, argv);
    const QString round = protoboard::roundDir(app.arguments());
    if (round.isEmpty()) {
        QTextStream(stderr) << "usage: protoboard-web --protoboard <round folder> [--protoboard-check]" << Qt::endl;
        return 1;
    }
    QQmlApplicationEngine engine;
    return protoboard::web::open(engine, round) ? QGuiApplication::exec() : 1;
}
