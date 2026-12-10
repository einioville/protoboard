#pragma once

#include <QDir>
#include <QObject>
#include <QUrl>
#include <QVariantMap>

namespace protoboard {

// One review of one round folder, handed to the review window as its `session`:
// the round as the agent wrote it, the reviewer's saved draft, and the files the
// review writes back (feedback.json and the annotated snapshots under feedback/).
// A check (`checking`) writes check/ and check.json instead and touches neither the
// draft nor the feedback.
class Session : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString roundDir READ roundDir CONSTANT)
    Q_PROPERTY(QVariantMap round READ round CONSTANT)
    Q_PROPERTY(QString error READ error CONSTANT)
    Q_PROPERTY(QVariantMap draft READ draft CONSTANT)
    Q_PROPERTY(bool checking READ checking CONSTANT)

public:
    Session(const QString &dir, bool checking, QObject *parent = nullptr);

    QString roundDir() const { return m_dir.absolutePath(); }
    QVariantMap round() const { return m_round; }
    // Why round.json could not be read, empty when it was.
    QString error() const { return m_error; }
    QVariantMap draft() const { return m_draft; }
    bool checking() const { return m_checking; }

    // A file of the round, given relative to its folder, as a URL QML can load.
    Q_INVOKABLE QUrl url(const QString &relative) const;
    // Where the snapshot called `name` (no extension) goes: feedback/<name>.png.
    Q_INVOKABLE QString snapshotPath(const QString &name) const;
    // Keeps the reviewer's work so far, so a crash or a closed window loses nothing.
    Q_INVOKABLE void saveDraft(const QVariantMap &draft);
    // Writes feedback.json and exits the app with `exitCode`.
    Q_INVOKABLE void finish(const QVariantMap &feedback, int exitCode);

    // Where a check's render of one view goes: check/<name>.png.
    Q_INVOKABLE QString checkPath(const QString &name) const;
    // Writes check.json from `views` (each {prototype, scenario, image, error}), prints a
    // line per view, and exits the app: 0 when every prototype loaded, 1 otherwise.
    Q_INVOKABLE void finishCheck(const QVariantList &views);

private:
    bool writeJson(const QString &name, const QVariantMap &content) const;

    QDir m_dir;
    QVariantMap m_round;
    QString m_error;
    QVariantMap m_draft;
    bool m_checking = false;
};

}  // namespace protoboard
