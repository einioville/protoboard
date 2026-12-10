#include "session.hh"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>

namespace protoboard {

namespace {

constexpr auto kRoundFile = "round.json";
constexpr auto kDraftFile = "review-draft.json";
constexpr auto kFeedbackFile = "feedback.json";
constexpr auto kSnapshotDir = "feedback";
constexpr auto kCheckFile = "check.json";
constexpr auto kCheckDir = "check";

QVariantMap readJson(const QString &path, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("Cannot read %1: %2").arg(path, file.errorString());
        }
        return {};
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (!doc.isObject()) {
        if (error) {
            *error = QStringLiteral("%1 is not a JSON object: %2").arg(path, parse.errorString());
        }
        return {};
    }
    return doc.object().toVariantMap();
}

}  // namespace

Session::Session(const QString &dir, bool checking, QObject *parent)
    : QObject(parent), m_dir(dir), m_checking(checking) {
    m_round = readJson(m_dir.filePath(kRoundFile), &m_error);
    if (m_checking) {
        QFile::remove(m_dir.filePath(kCheckFile));
        QDir(m_dir.filePath(kCheckDir)).removeRecursively();
        return;
    }
    if (QFile::exists(m_dir.filePath(kDraftFile))) {
        m_draft = readJson(m_dir.filePath(kDraftFile), nullptr);
    }
    // A feedback.json from an earlier review of this round would read as this one's
    // answer to whoever waits for the app to exit; the snapshots are made again.
    QFile::remove(m_dir.filePath(kFeedbackFile));
    QDir(m_dir.filePath(kSnapshotDir)).removeRecursively();
}

QUrl Session::url(const QString &relative) const {
    return QUrl::fromLocalFile(m_dir.absoluteFilePath(relative));
}

QString Session::snapshotPath(const QString &name) const {
    m_dir.mkpath(kSnapshotDir);
    return m_dir.absoluteFilePath(QStringLiteral("%1/%2.png").arg(kSnapshotDir, name));
}

void Session::saveDraft(const QVariantMap &draft) {
    writeJson(kDraftFile, draft);
}

void Session::finish(const QVariantMap &feedback, int exitCode) {
    const bool written = writeJson(kFeedbackFile, feedback);
    QTextStream(stdout) << "protoboard: " << feedback.value(QStringLiteral("decision")).toString()
                        << (written ? " - feedback in " : " - could not write ")
                        << m_dir.absoluteFilePath(kFeedbackFile) << Qt::endl;
    // Queued: the window may be in the middle of closing.
    QTimer::singleShot(0, qApp, [exitCode] { QCoreApplication::exit(exitCode); });
}

QString Session::checkPath(const QString &name) const {
    m_dir.mkpath(kCheckDir);
    return m_dir.absoluteFilePath(QStringLiteral("%1/%2.png").arg(kCheckDir, name));
}

void Session::finishCheck(const QVariantList &views) {
    QTextStream out(stdout);
    int failed = 0;
    for (const QVariant &entry : views) {
        const QVariantMap view = entry.toMap();
        const QString error = view.value(QStringLiteral("error")).toString();
        failed += error.isEmpty() ? 0 : 1;
        out << "protoboard check: " << (error.isEmpty() ? "ok     " : "FAILED ")
            << view.value(QStringLiteral("prototype")).toString() << " / "
            << view.value(QStringLiteral("scenario")).toString() << "  "
            << (error.isEmpty() ? view.value(QStringLiteral("image")).toString() : error.simplified())
            << Qt::endl;
    }
    writeJson(kCheckFile, {{QStringLiteral("format"), QStringLiteral("protoboard-check/1")},
                           {QStringLiteral("views"), views}});
    const int exitCode = failed > 0 ? 1 : 0;
    QTimer::singleShot(0, qApp, [exitCode] { QCoreApplication::exit(exitCode); });
}

bool Session::writeJson(const QString &name, const QVariantMap &content) const {
    QSaveFile file(m_dir.filePath(name));
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning("protoboard: cannot write %s: %s", qPrintable(file.fileName()),
                 qPrintable(file.errorString()));
        return false;
    }
    file.write(QJsonDocument(QJsonObject::fromVariantMap(content)).toJson(QJsonDocument::Indented));
    return file.commit();
}

}  // namespace protoboard
