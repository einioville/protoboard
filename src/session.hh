#pragma once

#include "scenariodata.hh"

#include <QDir>
#include <QHash>
#include <QList>
#include <QLockFile>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QUrl>
#include <QVariantMap>

#include <memory>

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
    // What the reviewer should know of the saved draft, as a sentence: it could not be used
    // and was moved aside, or notes on views the round no longer has were copied aside.
    // "" when there was none or it was restored whole.
    Q_PROPERTY(QString draftNotice READ draftNotice CONSTANT)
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
    QString draftNotice() const { return m_draftNotice; }
    bool checking() const { return m_checking; }
    int sourcesRev() const { return m_sourcesRev; }

    // A file of the round, given relative to its folder, as a URL QML can load.
    Q_INVOKABLE QUrl url(const QString &relative) const;
    // Where the snapshot called `name` (no extension) goes: feedback/<name>.png.
    Q_INVOKABLE QString snapshotPath(const QString &name) const;
    // Whether that snapshot is on disk, kept from before a crash or a closed window.
    Q_INVOKABLE bool hasSnapshot(const QString &name) const;
    // Keeps the reviewer's work so far, so a crash or a closed window loses nothing:
    // `draft` is the draft as JSON text (JSON.stringify() in QML is several times faster
    // than handing over the object, which matters with long strokes). Returns "" when it
    // was written, else why not.
    Q_INVOKABLE QString saveDraft(const QString &draft);
    // Writes feedback.json and exits the app with `exitCode`. When it cannot be written,
    // a submit (`exitCode` 0) returns why and the app goes on, so the reviewer can try
    // again; a closed window (2) exits with 1. With a round that could not be opened, it
    // writes nothing and exits with 1.
    Q_INVOKABLE QString finish(const QVariantMap &feedback, int exitCode);

    // Where a check's render of one view goes: check/<name>.png.
    Q_INVOKABLE QString checkPath(const QString &name) const;
    // Writes check.json from `views` (each {prototype, scenario, image, error}), prints a
    // line per view, and exits the app: 0 when round.json was good and every view is
    // without error, 1 otherwise.
    Q_INVOKABLE void finishCheck(const QVariantList &views);

    // Whether `value` can go into property `name` of `object` (a prototype's root):
    // {error, value}, `error` saying why not (no such property, read-only, or the value
    // does not convert to its type) or "" with `value` converted as the property takes it.
    Q_INVOKABLE QVariantMap checkProperty(QObject *object, const QString &name, const QVariant &value) const;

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
    // "" when written, else why not.
    QString writeJson(const QString &name, const QVariantMap &content) const;
    QString writeFile(const QString &name, const QByteArray &content) const;
    // Moves (or copies) the draft, feedback.json and feedback/ of an earlier review into a
    // new review-recovered-<n>/ (its name in `folder`). "" when all of it went, else why
    // not; a move that fails partway is undone.
    QString setAside(QString *folder, bool move);
    // Takes the round's lock `file` (review.lock for a review, check.lock for a check),
    // held until the app exits. "" when taken, else a sentence saying why not: another
    // live process holds it (it is `busy`), or it cannot be created.
    QString lock(const char *file, const QString &busy);
    void resolveSources(const QJsonObject &round);
    void apply(SourceAdapter *adapter, ResolvedSource *source);
    void requested(SourceAdapter *adapter);
    ResolvedSource *fed(const QString &scenarioId, const QString &name);

    QDir m_dir;
    QVariantMap m_round;
    QString m_error;
    QVariantMap m_draft;
    QString m_draftNotice;
    std::unique_ptr<QLockFile> m_lock;
    bool m_refused = false;  // another process has the round: write nothing
    bool m_checking = false;

    QList<QPointer<SourceAdapter>> m_adapters;  // in name order
    QHash<QString, QPointer<SourceAdapter>> m_byName;
    QHash<QString, QList<ResolvedSource>> m_fed;  // by scenario id
    QString m_active;
    bool m_activated = false;
    SourceAdapter *m_applying = nullptr;
    QSet<SourceAdapter *> m_replying;
    int m_sourcesRev = 0;
};

}  // namespace protoboard
