#pragma once

#include <QDir>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace protoboard {

// One source as one scenario feeds it, resolved from round.json, the files it names and
// the data library into the plain value an adapter's apply() takes.
struct ResolvedSource {
    QString name;
    QString kind;     // as the host declares it; "" for a source the host does not declare
    QString origin;   // "inline", "file <path>" or "library <name>"
    QString summary;  // one line on what the data is, for the review window
    QString where;    // the source in round.json, as a JSON pointer
    QVariant value;   // what apply() gets; invalid when `error` is set
    QString error;    // the whole diagnostic line, "" when the data resolved
    // A record's fields as the round gives them, a time still as {"$time": "-5m"}: what the
    // reviewer can change in a scenario of their own. Empty for the other kinds.
    QJsonObject record;
    // The fields the reviewer gave another value, with that value; `value` has them in it.
    QJsonObject adjusted;
    // Why the host's adapter refused the value the last time it was applied, as a whole
    // diagnostic line; "" when it took it (or it was not applied yet).
    QString applyError;

    // The resolution error, else the latest apply error.
    QString problem() const { return error.isEmpty() ? applyError : error; }
};

// Resolves the `sources` of a round's scenarios. Formats: skills/protoboard/formats.md.
class ScenarioData {
public:
    // `declared`: the host's sources by name, each with its kind ("series", "record" or
    // "list"). `libraries`: the folders `$use` looks in, in order. `anchorMs`: "now", in
    // milliseconds since the epoch, which relative times count from.
    ScenarioData(const QDir &roundDir, const QStringList &libraries,
                 const QMap<QString, QString> &declared, qint64 anchorMs);

    // The sources of the scenario at `index` in round.json, in name order. A `sources`
    // that is not an object gives one entry named "<sources>" carrying the error.
    QList<ResolvedSource> resolve(int index, const QJsonObject &scenario) const;

    // Gives fields of the record `source` other values, written as round.json would have them;
    // a field not in `changes` has the round's own again. What the record has no field for, or
    // cannot be read, is left out. Returns whether that changed `source`.
    bool adjust(ResolvedSource *source, const QJsonObject &changes) const;

    // Where `$use` looks for a round in `roundDir`: its own data/ folder, then
    // $PROTOBOARD_DATA when set, else the nearest .protoboard/data/ in a folder above it.
    static QStringList libraryDirs(const QDir &roundDir);

    // "Now" for a session: $PROTOBOARD_NOW (ms since the epoch, or an ISO 8601 date and
    // time) when set, else the current time; whole seconds either way.
    static qint64 anchorNow();

    // A JSON file as read once for every reference to it: its content, or why it could
    // not be read.
    struct ParsedFile {
        QJsonValue value;
        QString error;
    };
    // A data entry `$use`d without changes, resolved.
    struct Entry {
        QVariant value;
        QString summary;
        QJsonObject record;
    };

private:
    QDir m_roundDir;
    QStringList m_libraries;
    QMap<QString, QString> m_declared;
    qint64 m_anchorMs;
    // By absolute path: a library entry several scenarios use is read and parsed once.
    mutable QHash<QString, ParsedFile> m_files;
    // By kind and absolute path: an entry `$use`d without changes, resolved once, so the
    // scenarios that use it share one value.
    mutable QHash<QString, Entry> m_entries;
};

}  // namespace protoboard
