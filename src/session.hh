#pragma once

#include "elements.hh"
#include "popups.hh"
#include "scenariodata.hh"
#include "uistate.hh"

#include <QDir>
#include <QHash>
#include <QImage>
#include <QList>
#include <QLockFile>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QUrl>
#include <QVariantMap>

#include <memory>
#include <optional>

class QQmlEngine;

namespace protoboard {

class SourceAdapter;

// One review of one round folder, handed to the review window as its `session`:
// the round as the agent wrote it, the reviewer's saved draft, and the files the
// review writes back: feedback.json, an image per note under feedback/, and under captures/
// what each note was made on.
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
    // What became of the notes of the round before, as round.json's `answers` say, one entry per
    // answer in that order and then one per note without any (looked up in the feedback.json of
    // ../round-<n-1>/, when it is there):
    // {note, label, said, image, answered, text, in}; `said` and `image` are the note's own.
    // Empty when the round gives no `answers`.
    Q_PROPERTY(QVariantList answers READ answers CONSTANT)
    // What the capture last restored had on show that could not be brought back, or has not and
    // is still there, by path; empty while all is as it was.
    Q_PROPERTY(QStringList notRestored READ notRestored NOTIFY notRestoredChanged)
    // What shows web pages (WebProject), null when the host shows none.
    Q_PROPERTY(QObject *web READ web CONSTANT)
    // Bumped whenever what sources() or sourceErrors() return changes.
    Q_PROPERTY(int sourcesRev READ sourcesRev NOTIFY sourcesChanged)
    // Whether the keyboard is in a prototype's open menu or list (Popups::choosing()).
    Q_PROPERTY(bool choosing READ choosing NOTIFY choosingChanged)

public:
    // `sources`: the host's adapters, already checked by open(). `web`: see there; its `error`,
    // when it has one, is why the round cannot be opened.
    Session(const QString &dir, bool checking, const QList<SourceAdapter *> &sources, QObject *web, QObject *parent = nullptr);

    QString roundDir() const { return m_dir.absolutePath(); }
    QVariantMap round() const { return m_round; }
    // Why round.json could not be read, empty when it was.
    QString error() const { return m_error; }
    QVariantMap draft() const { return m_draft; }
    QString draftNotice() const { return m_draftNotice; }
    bool checking() const { return m_checking; }
    QVariantList answers() const { return m_answers; }
    QStringList notRestored() const { return m_notRestored; }
    int sourcesRev() const { return m_sourcesRev; }
    QObject *web() const { return m_web; }
    bool choosing() const { return m_popups.choosing(); }

    // A file of the round, given relative to its folder, as a URL QML can load.
    Q_INVOKABLE QUrl url(const QString &relative) const;

    // A capture is what a note was made on: the prototype's state at that moment, in
    // captures/<name>.json, and a picture of it without any note, in captures/<name>.png.
    // Reads the state of `prototype` at once, for a note on the view `view` (an image name).
    // Returns the capture's name, or "" when there is nowhere to keep it; one that did not
    // load (null) has an empty state. Its picture comes a frame later, with setPicture().
    // Both are only held until keepCapture(), since writing them would hold up the stroke
    // that began the note, and are written once they are there and it was called.
    Q_INVOKABLE QString capture(QObject *prototype, const QString &view);
    Q_INVOKABLE void setPicture(const QString &capture, const QImage &picture);
    // What is at (x, y) of the canvas of `prototype`, from the innermost out (Elements::at()): of what
    // the capture `pictured` shows, while that was the last one taken, else as it is now.
    Q_INVOKABLE QVariantList elementsAt(QObject *prototype, const QString &pictured, qreal x, qreal y) const;
    // What `box` of it touches there (Elements::within()).
    Q_INVOKABLE QVariantList elementsWithin(QObject *prototype, const QString &pictured, const QRectF &box) const;
    // Where the element at `path` of `prototype` is written: "A.qml:24" for a file of the round,
    // else by its path or URL; "" when nothing says.
    Q_INVOKABLE QString sourceOf(QObject *prototype, const QString &path) const;
    Q_INVOKABLE void keepCapture();
    // The state of a web page, as JSON text: it comes a moment after capture(), which had none
    // for it, and maybe after keepCapture().
    Q_INVOKABLE void setCaptured(const QString &capture, const QString &state);
    // That state again, for the page to restore; "" when it is not there.
    Q_INVOKABLE QString capturedState(const QString &capture) const;
    Q_INVOKABLE QString picturePath(const QString &capture) const;
    Q_INVOKABLE QUrl pictureUrl(const QString &capture) const;
    // Whether the capture is on disk, whole.
    Q_INVOKABLE bool hasCapture(const QString &capture) const;
    // Puts `prototype` into the state of the capture (UiState::restore()); "" is none, and
    // ends the restoring of an earlier one.
    Q_INVOKABLE void restoreCapture(QObject *prototype, const QString &capture);
    // The state last restored once more, for the reviewer to go on from: what moved since on
    // its own is back. Then it is left alone. Nothing when none was restored.
    Q_INVOKABLE void resumeCapture();
    // What of a restored web page is not as it was (notRestored).
    Q_INVOKABLE void setNotRestored(const QStringList &paths);
    // Writes feedback/<name>.png: the capture's picture with one note on it (`note` as JSON
    // text, for its strokes), at the canvas size. Returns "" when written, else why not.
    Q_INVOKABLE QString writeNote(const QString &name, const QString &capture, const QString &note, const QSize &canvas) const;
    // Keeps the reviewer's work so far, so a crash or a closed window loses nothing:
    // `draft` is the draft as JSON text (JSON.stringify() in QML is several times faster
    // than handing over the object, which matters with long strokes). Returns "" when it
    // was written, else why not.
    Q_INVOKABLE QString saveDraft(const QString &draft);
    // Writes feedback.json and exits the app with `exitCode`. When it cannot be written,
    // a submit (`exitCode` 0) returns why and the app goes on, so the reviewer can try
    // again; a closed window (2) exits with 1. Once written, the images and captures of notes
    // no longer there are removed.
    Q_INVOKABLE QString finish(const QVariantMap &feedback, int exitCode);

    // Where a check's render of one view goes: check/<name>.png.
    Q_INVOKABLE QString checkPath(const QString &name) const;
    // Writes check.json from `views` (each {prototype, scenario, image, error}), with what was
    // warned of in each, prints a line per view, and exits the app: 0 when round.json was good,
    // down to its keys, and every view is without error, 1 otherwise. A warning alone does not
    // fail a check: the host's own components may have some.
    Q_INVOKABLE void finishCheck(const QVariantList &views);

    // Shows the popups of `prototype` in `layer` from now on, instead of in the window's
    // `overlay` (Popups::host()).
    Q_INVOKABLE void hostPopups(QQuickItem *prototype, QQuickItem *holder, QQuickItem *layer, QQuickItem *overlay) {
        m_popups.host(prototype, holder, layer, overlay);
    }
    // The same for the review's own, and the overlay to the canvas of `layer`.
    Q_INVOKABLE void hostOwnPopups(QQuickItem *layer, QQuickItem *overlay) { m_popups.hostOwn(layer, overlay); }
    Q_INVOKABLE void seatOverlay(QQuickItem *layer) { m_popups.seat(layer); }
    // Esc for the prototype with the keyboard, if it has a popup open; whether it took it.
    Q_INVOKABLE bool escapePopup() { return m_popups.escape(); }

    // Collects what the engine warns of from here on, for a check to say which view it came from.
    void watch(QQmlEngine *engine);
    // The same for what a web page's console says, of the scenario on show.
    Q_INVOKABLE void warn(const QString &prototype, const QString &line);
    // The view a check shows from here on: what a warning is of when its object does not say.
    Q_INVOKABLE void showing(const QString &prototype, const QString &scenario);

    // Whether `focused`, an item with the keyboard, is in a prototype and would take a letter
    // or a digit: what handles keys in QML, itself or around it, does, and a button that was
    // merely clicked does not.
    Q_INVOKABLE bool takesKeys(QObject *focused) const;

    // Ends a run whose round could not be opened, without a window: says why on stdout, and
    // for a check in check.json too.
    void refuse();

    // The size to open the review window at: the reviewer's last, else `preferred`, never
    // larger than the screen has room for. A check always gets `preferred`.
    Q_INVOKABLE QSize windowSize(const QSize &preferred) const;
    Q_INVOKABLE void keepWindowSize(const QSize &size) const;

    // Whether `value` can go into property `name` of `object` (a prototype's root):
    // {error, value}, `error` saying why not (no such property, read-only, or the value
    // does not convert to its type) or "" with `value` converted as the property takes it.
    Q_INVOKABLE QVariantMap checkProperty(QObject *object, const QString &name, const QVariant &value) const;

    // Feeds the host's sources the data of scenario `id`; nothing when it is already fed.
    Q_INVOKABLE void showScenario(const QString &id);
    // What scenario `id` feeds, one entry per source in name order:
    // {name, kind, pulled, origin, summary, error, fields}, `fields` the fields of a record as
    // the round gives them, each {name, value}.
    Q_INVOKABLE QVariantList sources(const QString &id) const;
    // The reviewer's own scenario, "custom", beside the round's, which stay as they are: the
    // data of scenario `from`, but for `changes` to the fields of its records, {<source>:
    // {<field>: value}}. Applied at once when it is on show.
    Q_INVOKABLE void customise(const QString &from, const QVariantMap &changes);
    // The data errors of scenario `id`, one per line; "" when there are none.
    Q_INVOKABLE QString sourceErrors(const QString &id) const;

signals:
    void sourcesChanged();
    void notRestoredChanged();
    void choosingChanged();

private:
    // "" when written, else why not.
    QString writeJson(const QString &name, const QVariantMap &content) const;
    QString writeFile(const QString &name, const QByteArray &content) const;
    QString statePath(const QString &capture) const;
    // Removes the files of feedback/ and captures/ that `feedback` does not name.
    void tidy(const QVariantMap &feedback) const;
    // Moves (or copies) the draft, feedback.json, feedback/ and captures/ of an earlier
    // review into a new review-recovered-<n>/ (its name in `folder`). "" when all of it
    // went, else why not; a move that fails partway is undone.
    QString setAside(QString *folder, bool move);
    // Takes the round's lock `file` (review.lock for a review, check.lock for a check),
    // held until the app exits. "" when taken, else a sentence saying why not: another
    // live process holds it (it is `busy`), or it cannot be created.
    QString lock(const char *file, const QString &busy);
    void resolveSources(const QJsonObject &round);
    void resolveAnswers(const QJsonObject &round);
    // Empties every source and feeds those of the scenario on show.
    void feed();
    void apply(SourceAdapter *adapter, ResolvedSource *source);
    void requested(SourceAdapter *adapter);
    ResolvedSource *fed(const QString &scenarioId, const QString &name);
    // Those the capture `pictured` shows, while that was the last one taken, else as they are now.
    Elements elementsOf(QObject *prototype, const QString &pictured) const;

    QDir m_dir;
    QVariantMap m_round;
    QString m_error;
    // What a check finds wrong in a round.json that opens all the same: a misspelled key.
    QStringList m_mistakes;
    QVariantMap m_draft;
    QString m_draftNotice;
    std::unique_ptr<QLockFile> m_lock;
    bool m_refused = false;  // another process has the round: write nothing
    bool m_checking = false;
    QObject *m_web;
    UiState m_state;
    // What of a capture is not written yet, by its name.
    struct Capture {
        QJsonObject state;
        QImage picture;
        bool kept = false;
    };
    void writeCaptures();
    void writeState(const QString &capture, const QJsonObject &state) const;
    QHash<QString, Capture> m_captured;
    // The capture last taken, and what was where in it: the prototype under its picture moves on.
    QString m_taken;
    Elements m_takenElements;
    Popups m_popups;

    QStringList m_notRestored;
    QVariantList m_answers;
    QStringList m_unknownAnswers;  // notes answered that the round before does not have

    std::optional<ScenarioData> m_data;
    QList<QPointer<SourceAdapter>> m_adapters;  // in name order
    QHash<QString, QPointer<SourceAdapter>> m_byName;
    QHash<QString, QList<ResolvedSource>> m_fed;  // by scenario id, the reviewer's own too
    QString m_customFrom;  // the scenario that one started from
    QString m_active;
    bool m_activated = false;
    SourceAdapter *m_applying = nullptr;
    QSet<SourceAdapter *> m_replying;
    int m_sourcesRev = 0;

    QPair<QString, QString> m_showing;  // the view a check shows, as {prototype, scenario}
    // What was warned of in each view, each once: "A.qml:12: TypeError: …".
    QHash<QPair<QString, QString>, QStringList> m_warnings;
};

}  // namespace protoboard
