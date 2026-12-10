#pragma once

#include "scenariodata.hh"

#include <QDir>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QUrl>
#include <QVariantMap>

namespace protoboard {

class SourceAdapter;

// One review of one round folder, handed to the review window as its `session`:
// the round as the agent wrote it, the reviewer's saved draft, and the files the
// review writes back (feedback.json and the annotated snapshots under feedback/).
// A check (`checking`) writes check/ and check.json instead and touches neither the
// draft nor the feedback.
//
// It also drives the host's data sources: every scenario's `sources` are resolved once,
// up front, and each switch of scenario resets every source and applies the new
// scenario's data, before anything of that scenario is created on the stage. A pulled
// source's requests are answered from the scenario on show.
class Session : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString roundDir READ roundDir CONSTANT)
    Q_PROPERTY(QVariantMap round READ round CONSTANT)
    Q_PROPERTY(QString error READ error CONSTANT)
    Q_PROPERTY(QVariantMap draft READ draft CONSTANT)
    Q_PROPERTY(bool checking READ checking CONSTANT)
    // Bumped whenever what sources() or sourceErrors() return changes.
    Q_PROPERTY(int sourcesRev READ sourcesRev NOTIFY sourcesChanged)

public:
    // `sources`: the host's adapters, already checked by open().
    Session(const QString &dir, bool checking, const QList<SourceAdapter *> &sources, QObject *parent = nullptr);

    QString roundDir() const { return m_dir.absolutePath(); }
    QVariantMap round() const { return m_round; }
    // Why round.json could not be read, empty when it was.
    QString error() const { return m_error; }
    QVariantMap draft() const { return m_draft; }
    bool checking() const { return m_checking; }
    int sourcesRev() const { return m_sourcesRev; }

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
    // line per view, and exits the app: 0 when every view is without error, 1 otherwise.
    Q_INVOKABLE void finishCheck(const QVariantList &views);

    // Feeds the host's sources the data of scenario `id`; nothing when it is already fed.
    Q_INVOKABLE void showScenario(const QString &id);
    // What scenario `id` feeds, one entry per source in name order:
    // {name, kind, pulled, origin, summary, error}.
    Q_INVOKABLE QVariantList sources(const QString &id) const;
    // The data errors of scenario `id`, one per line; "" when there are none.
    Q_INVOKABLE QString sourceErrors(const QString &id) const;

signals:
    void sourcesChanged();

private:
    bool writeJson(const QString &name, const QVariantMap &content) const;
    void resolveSources(const QJsonObject &round);
    void apply(SourceAdapter *adapter, ResolvedSource *source);
    void requested(SourceAdapter *adapter);
    ResolvedSource *fed(const QString &scenarioId, const QString &name);

    QDir m_dir;
    QVariantMap m_round;
    QString m_error;
    QVariantMap m_draft;
    bool m_checking = false;

    QList<QPointer<SourceAdapter>> m_adapters;  // in name order
    QHash<QString, QList<ResolvedSource>> m_fed;  // by scenario id
    QString m_active;
    bool m_activated = false;
    SourceAdapter *m_applying = nullptr;
    QSet<SourceAdapter *> m_replying;
    int m_sourcesRev = 0;
};

}  // namespace protoboard
