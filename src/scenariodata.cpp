#include "scenariodata.hh"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <optional>

namespace protoboard {

namespace {

// Timestamps reach QML as numbers, so they stay within what a double holds exactly.
constexpr qint64 kMaxSafeInteger = 9007199254740991LL;
constexpr qsizetype kMaxPoints = 100000;

const QRegularExpression &entryNamePattern() {
    static const QRegularExpression re(QStringLiteral("\\A[a-z0-9][a-z0-9-]*\\z"));
    return re;
}

QString escapePointer(QString key) {
    key.replace(QLatin1Char('~'), QStringLiteral("~0"));
    key.replace(QLatin1Char('/'), QStringLiteral("~1"));
    return key;
}

// A place in round.json or in a file it names: the file as shown (relative to the round
// folder, empty for round.json itself) and a JSON pointer into it.
struct Loc {
    QString file;
    QString pointer;
    QDir dir;  // what relative paths in this file resolve against

    Loc operator/(const QString &key) const { return {file, pointer + QLatin1Char('/') + escapePointer(key), dir}; }
    Loc operator/(qsizetype index) const { return {file, pointer + QLatin1Char('/') + QString::number(index), dir}; }
    QString text() const {
        if (file.isEmpty()) {
            return pointer;
        }
        return pointer.isEmpty() ? file : file + QLatin1Char('#') + pointer;
    }
};

QString jsonType(const QJsonValue &value) {
    switch (value.type()) {
    case QJsonValue::Null:
        return QStringLiteral("null");
    case QJsonValue::Bool:
        return QStringLiteral("a boolean");
    case QJsonValue::Double:
        return QStringLiteral("a number");
    case QJsonValue::String:
        return QStringLiteral("a string");
    case QJsonValue::Array:
        return QStringLiteral("an array");
    case QJsonValue::Object:
        return QStringLiteral("an object");
    default:
        return QStringLiteral("nothing");
    }
}

QString compactNumber(double v) {
    if (std::abs(v) >= 1000 || v == std::floor(v)) {
        return QString::number(std::llround(v));
    }
    return QString::number(v, 'g', 3);
}

QString compactJson(const QVariant &value) {
    const QJsonValue json = QJsonValue::fromVariant(value);
    if (json.isString()) {
        return QLatin1Char('"') + json.toString() + QLatin1Char('"');
    }
    if (json.isDouble()) {
        return compactNumber(json.toDouble());
    }
    if (json.isBool()) {
        return json.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    if (json.isNull() || json.isUndefined()) {
        return QStringLiteral("null");
    }
    const QJsonDocument doc = json.isArray() ? QJsonDocument(json.toArray()) : QJsonDocument(json.toObject());
    return QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
}

QString elided(const QString &text, qsizetype max = 160) {
    return text.size() <= max ? text : text.left(max - 1) + QChar(0x2026);
}

// One generator, its parameters read and checked, evaluated sample by sample.
struct Gen {
    enum Type { Constant, Noise, Steps, Ramp, Spike, Cycle };
    Type type = Constant;
    double value = 0, base = 0, spread = 0, start = 0, end = 0;
    double at = 0, length = 0, by = 0, on = 0, off = 0, low = 0, high = 0;
    QList<std::pair<double, double>> changes;
    quint32 state = 1;
    // Steps: the change the next sample has not reached yet, and the value until then.
    // Samples come in order of time, so each change is passed once.
    qsizetype nextChange = 0;
    double stepValue = 0;
    double lastT = -INFINITY;

    // In whole milliseconds, as the app gets the times: samples every 0.1 s add up to a hair
    // less than the second they are to change at.
    static qint64 ms(double seconds) { return std::llround(seconds * 1000.0); }

    // The value at `t` seconds from now; `first` and `last` are the first and last sample's.
    double next(double t, double first, double last) {
        switch (type) {
        case Constant:
            return value;
        case Noise:
            state = 1664525u * state + 1013904223u;
            return base + spread * (2.0 * (state / 4294967296.0) - 1.0);
        case Steps:
            if (t < lastT) {
                nextChange = 0;
            }
            if (nextChange == 0) {
                stepValue = base;
            }
            lastT = t;
            while (nextChange < changes.size() && ms(changes.at(nextChange).first) <= ms(t)) {
                stepValue = changes.at(nextChange++).second;
            }
            return stepValue;
        case Ramp:
            return last > first ? start + (end - start) * (t - first) / (last - first) : start;
        case Spike:
            return (ms(t) >= ms(at) && ms(t) < ms(at + length)) ? by : 0.0;
        case Cycle:
            return ms(t - first) % std::max<qint64>(1, ms(on + off)) < ms(on) ? high : low;
        }
        return 0;
    }
};

// FNV-1a: a default noise seed that differs per channel, so L1, L2 and L3 do not move
// in step, yet is the same on every run.
quint32 seedFor(const QString &label, qsizetype term) {
    quint32 h = 2166136261u;
    for (const char c : label.toUtf8()) {
        h = (h ^ quint8(c)) * 16777619u;
    }
    return h ^ quint32(term + 1) * 2654435769u;
}

struct Channel {
    QString label;
    QList<double> t;  // seconds from now
    QList<double> v;
};

// Resolves one source of one scenario, stopping at the first error.
class Resolver {
public:
    Resolver(const QDir &roundDir, const QStringList &libraries, qint64 anchorMs, const QString &kind,
             QHash<QString, ScenarioData::ParsedFile> *files, QHash<QString, ScenarioData::Entry> *entries)
        : m_roundDir(roundDir), m_libraries(libraries), m_anchorMs(anchorMs), m_kind(kind), m_files(files),
          m_entries(entries) {}

    QString error;
    QString errorWhere;
    QString origin = QStringLiteral("inline");
    QJsonObject record;  // ResolvedSource::record
    // The entry's key in the shared cache when the source is a `$use` without changes.
    QString entryKey;

    // `spec` is the source's member of `sources`, at `loc` in round.json.
    std::optional<QVariant> source(const QJsonValue &spec, const Loc &loc) {
        const QJsonObject obj = spec.toObject();
        if (spec.isObject() && obj.contains(QStringLiteral("$use"))) {
            return use(obj, loc);
        }
        if (spec.isObject() && obj.contains(QStringLiteral("$file"))) {
            if (!onlyKeys(obj, {QStringLiteral("$file")}, loc)) {
                return {};
            }
            Loc fileLoc;
            const std::optional<QJsonValue> doc = readFile(obj.value(QStringLiteral("$file")), loc / QStringLiteral("$file"), &fileLoc);
            if (!doc) {
                return {};
            }
            origin = QStringLiteral("file ") + fileLoc.file;
            return finish(*doc, fileLoc, {});
        }
        return finish(spec, loc, {});
    }

    // The value of a record already resolved, given by its fields.
    std::optional<QVariant> fromRecord(const QJsonObject &fields, const Loc &loc) { return recordValue(fields, loc); }

private:
    bool fail(const Loc &loc, const QString &reason) {
        if (error.isEmpty()) {
            errorWhere = loc.text();
            error = reason;
        }
        return false;
    }

    bool onlyKeys(const QJsonObject &obj, const QStringList &allowed, const Loc &loc) {
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (!allowed.contains(it.key())) {
                return fail(loc / it.key(), QStringLiteral("unknown key \"%1\"").arg(it.key()));
            }
        }
        return true;
    }

    std::optional<double> number(const QJsonValue &v, const Loc &loc) {
        if (!v.isDouble() || !std::isfinite(v.toDouble())) {
            fail(loc, QStringLiteral("expected a number, got %1").arg(jsonType(v)));
            return {};
        }
        return v.toDouble();
    }

    // A time or a length of time: a number of seconds, or a string such as "-15m", "90s",
    // "2h", "1d" or "500ms".
    std::optional<double> duration(const QJsonValue &v, const Loc &loc) {
        if (v.isDouble() && std::isfinite(v.toDouble())) {
            return v.toDouble();
        }
        static const QRegularExpression re(QStringLiteral("\\A\\s*([+-]?\\d+(?:\\.\\d+)?)\\s*(ms|s|m|h|d)\\s*\\z"));
        const QRegularExpressionMatch m = re.match(v.toString());
        if (!v.isString() || !m.hasMatch()) {
            fail(loc, QStringLiteral("expected seconds or a time like \"-15m\", got %1")
                          .arg(v.isString() ? QLatin1Char('"') + v.toString() + QLatin1Char('"') : jsonType(v)));
            return {};
        }
        const QString unit = m.captured(2);
        const double scale = unit == QLatin1String("ms") ? 0.001
            : unit == QLatin1String("s")                 ? 1
            : unit == QLatin1String("m")                 ? 60
            : unit == QLatin1String("h")                 ? 3600
                                                         : 86400;
        return m.captured(1).toDouble() * scale;
    }

    std::optional<double> positiveDuration(const QJsonValue &v, const Loc &loc) {
        const std::optional<double> d = duration(v, loc);
        if (d && *d <= 0) {
            fail(loc, QStringLiteral("expected a length of time above zero"));
            return {};
        }
        return d;
    }

    // Seconds from now as milliseconds since the epoch.
    std::optional<qint64> epochMs(double seconds, const Loc &loc) {
        const double ms = double(m_anchorMs) + std::round(seconds * 1000.0);
        if (std::abs(ms) > double(kMaxSafeInteger)) {
            fail(loc, QStringLiteral("time out of range"));
            return {};
        }
        return qint64(ms);
    }

    // A JSON file named by a "$file" value, resolved against the folder of the file that
    // names it. `fileLoc` becomes the root of the file read.
    std::optional<QJsonValue> readFile(const QJsonValue &ref, const Loc &loc, Loc *fileLoc) {
        const QString path = ref.toString();
        if (!ref.isString() || path.isEmpty()) {
            fail(loc, QStringLiteral("expected a relative file path"));
            return {};
        }
        if (QDir::isAbsolutePath(path) || path.contains(QStringLiteral("://"))) {
            fail(loc, QStringLiteral("\"%1\" is not a relative path").arg(path));
            return {};
        }
        const QString absolute = QDir::cleanPath(loc.dir.absoluteFilePath(path));
        return readJson(absolute, loc, fileLoc);
    }

    // A path as diagnostics show it: relative inside the round folder, else absolute.
    QString shownPath(const QString &absolute) const {
        const QString relative = m_roundDir.relativeFilePath(absolute);
        return relative.startsWith(QLatin1String("..")) ? QDir::cleanPath(absolute) : relative;
    }

    std::optional<QJsonValue> readJson(const QString &absolute, const Loc &loc, Loc *fileLoc) {
        const QString shown = shownPath(absolute);
        auto cached = m_files->constFind(absolute);
        if (cached == m_files->constEnd()) {
            ScenarioData::ParsedFile parsed;
            QFile file(absolute);
            if (!file.open(QIODevice::ReadOnly)) {
                parsed.error = QStringLiteral("cannot read \"%1\"").arg(shown);
            } else {
                QJsonParseError parse;
                const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse);
                if (parse.error != QJsonParseError::NoError) {
                    parsed.error = QStringLiteral("invalid JSON in \"%1\" at byte %2: %3").arg(shown).arg(parse.offset).arg(parse.errorString());
                } else {
                    parsed.value = doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object());
                }
            }
            cached = m_files->insert(absolute, parsed);
        }
        if (!cached->error.isEmpty()) {
            fail(loc, cached->error);
            return {};
        }
        *fileLoc = Loc{shown, QString(), QFileInfo(absolute).absoluteDir()};
        return cached->value;
    }

    // {"$use": "<entry>", "set": {…}} or {"$use": "<entry>", "add": {"<label>": [terms]}}.
    std::optional<QVariant> use(const QJsonObject &obj, const Loc &loc) {
        QStringList allowed{QStringLiteral("$use")};
        if (m_kind == QLatin1String("record")) {
            allowed << QStringLiteral("set");
        } else if (m_kind == QLatin1String("series")) {
            allowed << QStringLiteral("add");
        }
        if (!onlyKeys(obj, allowed, loc)) {
            return {};
        }
        const QJsonValue nameValue = obj.value(QStringLiteral("$use"));
        const QString name = nameValue.toString();
        if (!nameValue.isString() || !entryNamePattern().match(name).hasMatch()) {
            fail(loc / QStringLiteral("$use"), QStringLiteral("expected a data entry name: lower-case letters, digits and dashes"));
            return {};
        }
        QString path;
        for (const QString &dir : m_libraries) {
            const QString candidate = QDir(dir).absoluteFilePath(name + QStringLiteral(".json"));
            if (QFileInfo::exists(candidate)) {
                path = candidate;
                break;
            }
        }
        if (path.isEmpty()) {
            QStringList looked;
            for (const QString &dir : m_libraries) {
                looked << shownPath(dir);
            }
            fail(loc / QStringLiteral("$use"), QStringLiteral("data entry \"%1\" not found (looked in %2)")
                                                   .arg(name, looked.join(QStringLiteral(", "))));
            return {};
        }
        const bool changed = obj.contains(QStringLiteral("set")) || obj.contains(QStringLiteral("add"));
        const QString cacheKey = m_kind + QLatin1Char(':') + path;
        if (!changed) {
            if (const auto cached = m_entries->constFind(cacheKey); cached != m_entries->constEnd()) {
                origin = QStringLiteral("library ") + name;
                entryKey = cacheKey;
                record = cached->record;
                return cached->value;
            }
        }
        Loc entryLoc;
        const std::optional<QJsonValue> doc = readJson(path, loc / QStringLiteral("$use"), &entryLoc);
        if (!doc) {
            return {};
        }
        if (!doc->isObject()) {
            fail(entryLoc, QStringLiteral("expected an object with \"kind\" and \"value\""));
            return {};
        }
        const QJsonObject entry = doc->toObject();
        if (!onlyKeys(entry, {QStringLiteral("kind"), QStringLiteral("value"), QStringLiteral("description")}, entryLoc)) {
            return {};
        }
        const QString kind = entry.value(QStringLiteral("kind")).toString();
        if (kind != m_kind) {
            fail(entryLoc / QStringLiteral("kind"), QStringLiteral("expected kind \"%1\", got \"%2\"").arg(m_kind, kind));
            return {};
        }
        if (!entry.contains(QStringLiteral("value"))) {
            fail(entryLoc, QStringLiteral("missing \"value\""));
            return {};
        }
        origin = QStringLiteral("library ") + name;
        Overrides overrides;
        overrides.set = obj.value(QStringLiteral("set"));
        overrides.add = obj.value(QStringLiteral("add"));
        overrides.loc = loc;
        if (changed) {
            origin += QStringLiteral(", changed");
        }
        std::optional<QVariant> value = finish(entry.value(QStringLiteral("value")), entryLoc / QStringLiteral("value"), overrides);
        if (value && !changed) {
            m_entries->insert(cacheKey, {*value, QString(), record});
            entryKey = cacheKey;
        }
        return value;
    }

    struct Overrides {
        QJsonValue set = QJsonValue(QJsonValue::Undefined);
        QJsonValue add = QJsonValue(QJsonValue::Undefined);
        Loc loc;
    };

    // The payload for the declared kind, with a `$use`'s changes on top.
    std::optional<QVariant> finish(const QJsonValue &payload, const Loc &loc, const Overrides &overrides) {
        if (m_kind == QLatin1String("record")) {
            std::optional<QVariant> value = recordValue(payload, loc);
            if (!value) {
                return {};
            }
            record = payload.toObject();
            if (overrides.set.isUndefined()) {
                return value;
            }
            const Loc setLoc = overrides.loc / QStringLiteral("set");
            if (!overrides.set.isObject()) {
                fail(setLoc, QStringLiteral("expected an object, got %1").arg(jsonType(overrides.set)));
                return {};
            }
            QVariantMap merged = value->toMap();
            const std::optional<QVariant> set = recordValue(overrides.set, setLoc);
            if (!set) {
                return {};
            }
            const QVariantMap fields = set->toMap();
            for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
                merged.insert(it.key(), it.value());
                record.insert(it.key(), overrides.set.toObject().value(it.key()));
            }
            return QVariant(merged);
        }
        if (m_kind == QLatin1String("list")) {
            if (!payload.isArray()) {
                fail(loc, QStringLiteral("expected an array of rows, got %1").arg(jsonType(payload)));
                return {};
            }
            QVariantList rows;
            const QJsonArray array = payload.toArray();
            for (qsizetype i = 0; i < array.size(); ++i) {
                if (!array.at(i).isObject()) {
                    fail(loc / i, QStringLiteral("expected a row object, got %1").arg(jsonType(array.at(i))));
                    return {};
                }
                const std::optional<QVariant> row = fields(array.at(i).toObject(), loc / i);
                if (!row) {
                    return {};
                }
                rows << *row;
            }
            return QVariant(rows);
        }
        return series(payload, loc, overrides);
    }

    std::optional<QVariant> recordValue(const QJsonValue &payload, const Loc &loc) {
        if (!payload.isObject()) {
            fail(loc, QStringLiteral("expected an object of fields, got %1").arg(jsonType(payload)));
            return {};
        }
        return fields(payload.toObject(), loc);
    }

    // A record or a list row: its fields by name, each as plain() reads it, so a
    // {"$time": …} is a field's value, never the record or row itself.
    std::optional<QVariant> fields(const QJsonObject &obj, const Loc &loc) {
        QVariantMap map;
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (it.key().startsWith(QLatin1Char('$'))) {
                fail(loc / it.key(), QStringLiteral("unknown key \"%1\" (\"$time\" goes in a field's value)").arg(it.key()));
                return {};
            }
            const std::optional<QVariant> field = plain(it.value(), loc / it.key());
            if (!field) {
                return {};
            }
            map.insert(it.key(), *field);
        }
        return QVariant(map);
    }

    // A field value as is, except that {"$time": "-5m"} becomes milliseconds since the epoch.
    std::optional<QVariant> plain(const QJsonValue &v, const Loc &loc) {
        if (v.isObject()) {
            const QJsonObject obj = v.toObject();
            if (obj.contains(QStringLiteral("$time"))) {
                if (!onlyKeys(obj, {QStringLiteral("$time")}, loc)) {
                    return {};
                }
                const std::optional<double> t = duration(obj.value(QStringLiteral("$time")), loc / QStringLiteral("$time"));
                if (!t) {
                    return {};
                }
                const std::optional<qint64> ms = epochMs(*t, loc);
                if (!ms) {
                    return {};
                }
                return QVariant(*ms);
            }
            QVariantMap map;
            for (auto it = obj.begin(); it != obj.end(); ++it) {
                const std::optional<QVariant> field = plain(it.value(), loc / it.key());
                if (!field) {
                    return {};
                }
                map.insert(it.key(), *field);
            }
            return QVariant(map);
        }
        if (v.isArray()) {
            QVariantList list;
            const QJsonArray array = v.toArray();
            for (qsizetype i = 0; i < array.size(); ++i) {
                const std::optional<QVariant> item = plain(array.at(i), loc / i);
                if (!item) {
                    return {};
                }
                list << *item;
            }
            return QVariant(list);
        }
        return v.toVariant();
    }

    std::optional<QVariant> series(const QJsonValue &payload, const Loc &loc, const Overrides &overrides) {
        if (!payload.isArray()) {
            fail(loc, QStringLiteral("expected an array of channels, got %1").arg(jsonType(payload)));
            return {};
        }
        const QJsonArray array = payload.toArray();
        QList<Channel> channels;
        qsizetype total = 0;
        for (qsizetype i = 0; i < array.size(); ++i) {
            std::optional<Channel> channel = this->channel(array.at(i), loc / i, &total);
            if (!channel) {
                return {};
            }
            for (const Channel &other : channels) {
                if (other.label == channel->label) {
                    fail(loc / i / QStringLiteral("label"), QStringLiteral("channel \"%1\" appears twice").arg(channel->label));
                    return {};
                }
            }
            channels << *channel;
        }
        if (!overrides.add.isUndefined()) {
            const Loc addLoc = overrides.loc / QStringLiteral("add");
            if (!overrides.add.isObject()) {
                fail(addLoc, QStringLiteral("expected an object of channel labels, got %1").arg(jsonType(overrides.add)));
                return {};
            }
            const QJsonObject add = overrides.add.toObject();
            for (auto it = add.begin(); it != add.end(); ++it) {
                auto target = std::find_if(channels.begin(), channels.end(), [&](const Channel &c) { return c.label == it.key(); });
                if (target == channels.end()) {
                    fail(addLoc / it.key(), QStringLiteral("no channel \"%1\" to add to").arg(it.key()));
                    return {};
                }
                if (!addTerms(it.value(), addLoc / it.key(), 100, &*target)) {
                    return {};
                }
            }
        }
        QVariantList result;
        for (const Channel &channel : std::as_const(channels)) {
            QVariantList points;
            points.reserve(channel.t.size());
            for (qsizetype i = 0; i < channel.t.size(); ++i) {
                const std::optional<qint64> ms = epochMs(channel.t.at(i), loc);
                if (!ms) {
                    return {};
                }
                points << QVariant(QVariantList{QVariant(*ms), QVariant(channel.v.at(i))});
            }
            result << QVariant(QVariantMap{{QStringLiteral("label"), channel.label}, {QStringLiteral("points"), points}});
        }
        return QVariant(result);
    }

    std::optional<Channel> channel(const QJsonValue &value, const Loc &loc, qsizetype *total) {
        if (!value.isObject()) {
            fail(loc, QStringLiteral("expected a channel object, got %1").arg(jsonType(value)));
            return {};
        }
        const QJsonObject obj = value.toObject();
        Channel channel;
        const QJsonValue label = obj.value(QStringLiteral("label"));
        if (!label.isString() || label.toString().isEmpty()) {
            fail(loc / QStringLiteral("label"), QStringLiteral("expected a label"));
            return {};
        }
        channel.label = label.toString();
        const bool hasPoints = obj.contains(QStringLiteral("points"));
        const bool hasGen = obj.contains(QStringLiteral("gen"));
        if (hasPoints == hasGen) {
            fail(loc, hasPoints ? QStringLiteral("expected \"points\" or \"gen\", not both")
                                : QStringLiteral("expected \"points\" or \"gen\""));
            return {};
        }
        if (hasPoints) {
            if (!onlyKeys(obj, {QStringLiteral("label"), QStringLiteral("points"), QStringLiteral("add")}, loc)) {
                return {};
            }
            if (!points(obj.value(QStringLiteral("points")), loc / QStringLiteral("points"), kMaxPoints - *total, &channel)) {
                return {};
            }
            *total += channel.t.size();
        } else {
            for (const QString &key : {QStringLiteral("from"), QStringLiteral("step")}) {
                if (!obj.contains(key)) {
                    fail(loc, QStringLiteral("missing parameter \"%1\"").arg(key));
                    return {};
                }
            }
            const std::optional<double> from = duration(obj.value(QStringLiteral("from")), loc / QStringLiteral("from"));
            if (!from) {
                return {};
            }
            std::optional<double> to = 0.0;
            if (obj.contains(QStringLiteral("to"))) {
                to = duration(obj.value(QStringLiteral("to")), loc / QStringLiteral("to"));
            }
            const std::optional<double> step = to ? positiveDuration(obj.value(QStringLiteral("step")), loc / QStringLiteral("step")) : std::nullopt;
            if (!to || !step) {
                return {};
            }
            if (*to < *from) {
                if (obj.contains(QStringLiteral("to"))) {
                    fail(loc / QStringLiteral("to"), QStringLiteral("\"to\" comes before \"from\""));
                } else {
                    fail(loc / QStringLiteral("from"), QStringLiteral("\"from\" is after now, where the samples end without a \"to\""));
                }
                return {};
            }
            const double count = std::floor((*to - *from) / *step + 1e-9) + 1;
            if (*total + count > kMaxPoints) {
                fail(loc, QStringLiteral("more than %1 points in one source").arg(kMaxPoints));
                return {};
            }
            *total += qsizetype(count);
            Gen gen;
            const QStringList grid{QStringLiteral("label"), QStringLiteral("from"), QStringLiteral("to"),
                                   QStringLiteral("step"), QStringLiteral("add")};
            if (!parseGen(obj, loc, grid, seedFor(channel.label, 0), &gen)) {
                return {};
            }
            for (qsizetype i = 0; i < qsizetype(count); ++i) {
                channel.t << *from + double(i) * *step;
            }
            for (qsizetype i = 0; i < channel.t.size(); ++i) {
                channel.v << gen.next(channel.t.at(i), channel.t.first(), channel.t.last());
            }
        }
        if (obj.contains(QStringLiteral("add")) && !addTerms(obj.value(QStringLiteral("add")), loc / QStringLiteral("add"), 1, &channel)) {
            return {};
        }
        return channel;
    }

    // [[time, value], …], or {"$file": "points.json"} holding that array; at most
    // `budget` of them, checked before any is read.
    bool points(const QJsonValue &value, const Loc &loc, qsizetype budget, Channel *channel) {
        QJsonValue array = value;
        Loc at = loc;
        if (value.isObject()) {
            if (!onlyKeys(value.toObject(), {QStringLiteral("$file")}, loc)) {
                return false;
            }
            const std::optional<QJsonValue> doc = readFile(value.toObject().value(QStringLiteral("$file")), loc / QStringLiteral("$file"), &at);
            if (!doc) {
                return false;
            }
            array = *doc;
        }
        if (!array.isArray()) {
            return fail(at, QStringLiteral("expected an array of [time, value] pairs, got %1").arg(jsonType(array)));
        }
        const QJsonArray pairs = array.toArray();
        if (pairs.size() > budget) {
            return fail(at, QStringLiteral("more than %1 points in one source").arg(kMaxPoints));
        }
        channel->t.reserve(pairs.size());
        channel->v.reserve(pairs.size());
        for (qsizetype i = 0; i < pairs.size(); ++i) {
            const QJsonArray pair = pairs.at(i).toArray();
            if (!pairs.at(i).isArray() || pair.size() != 2) {
                return fail(at / i, QStringLiteral("expected [time, value]"));
            }
            const std::optional<double> t = duration(pair.at(0), at / i / 0);
            const std::optional<double> v = t ? number(pair.at(1), at / i / 1) : std::nullopt;
            if (!t || !v) {
                return false;
            }
            if (!channel->t.isEmpty() && *t <= channel->t.last()) {
                return fail(at / i / 0, QStringLiteral("expected strictly increasing time"));
            }
            channel->t << *t;
            channel->v << *v;
        }
        return true;
    }

    // Adds each term in the array `terms` to the channel's values, in order.
    bool addTerms(const QJsonValue &terms, const Loc &loc, qsizetype seedBase, Channel *channel) {
        if (!terms.isArray()) {
            return fail(loc, QStringLiteral("expected an array of generators, got %1").arg(jsonType(terms)));
        }
        const QJsonArray array = terms.toArray();
        for (qsizetype k = 0; k < array.size(); ++k) {
            if (!array.at(k).isObject()) {
                return fail(loc / k, QStringLiteral("expected a generator object, got %1").arg(jsonType(array.at(k))));
            }
            Gen gen;
            if (!parseGen(array.at(k).toObject(), loc / k, {}, seedFor(channel->label, seedBase + k), &gen)) {
                return false;
            }
            for (qsizetype i = 0; i < channel->t.size(); ++i) {
                channel->v[i] += gen.next(channel->t.at(i), channel->t.first(), channel->t.last());
            }
        }
        return true;
    }

    // Reads {"gen": "<name>", <its parameters>}; `extra` are other keys allowed beside them.
    bool parseGen(const QJsonObject &obj, const Loc &loc, const QStringList &extra, quint32 defaultSeed, Gen *gen) {
        const QString name = obj.value(QStringLiteral("gen")).toString();
        QStringList params;
        if (name == QLatin1String("constant")) {
            gen->type = Gen::Constant;
            params = {QStringLiteral("value")};
        } else if (name == QLatin1String("noise")) {
            gen->type = Gen::Noise;
            params = {QStringLiteral("base"), QStringLiteral("spread"), QStringLiteral("seed")};
        } else if (name == QLatin1String("steps")) {
            gen->type = Gen::Steps;
            params = {QStringLiteral("base"), QStringLiteral("changes")};
        } else if (name == QLatin1String("ramp")) {
            gen->type = Gen::Ramp;
            params = {QStringLiteral("start"), QStringLiteral("end")};
        } else if (name == QLatin1String("spike")) {
            gen->type = Gen::Spike;
            params = {QStringLiteral("at"), QStringLiteral("for"), QStringLiteral("by")};
        } else if (name == QLatin1String("cycle")) {
            gen->type = Gen::Cycle;
            params = {QStringLiteral("on"), QStringLiteral("off"), QStringLiteral("low"), QStringLiteral("high")};
        } else {
            return fail(loc / QStringLiteral("gen"), QStringLiteral("unknown generator \"%1\"").arg(obj.value(QStringLiteral("gen")).toString()));
        }
        if (!onlyKeys(obj, QStringList{QStringLiteral("gen")} + params + extra, loc)) {
            return false;
        }
        for (const QString &param : std::as_const(params)) {
            if (!obj.contains(param) && param != QLatin1String("seed")) {
                return fail(loc, QStringLiteral("missing parameter \"%1\"").arg(param));
            }
        }
        const auto num = [&](const char *key, double *out) {
            const std::optional<double> v = number(obj.value(QLatin1String(key)), loc / QLatin1String(key));
            if (v) {
                *out = *v;
            }
            return v.has_value();
        };
        const auto time = [&](const char *key, double *out, bool positive) {
            const QJsonValue v = obj.value(QLatin1String(key));
            const std::optional<double> d = positive ? positiveDuration(v, loc / QLatin1String(key)) : duration(v, loc / QLatin1String(key));
            if (d) {
                *out = *d;
            }
            return d.has_value();
        };
        switch (gen->type) {
        case Gen::Constant:
            return num("value", &gen->value);
        case Gen::Noise: {
            if (!num("base", &gen->base) || !num("spread", &gen->spread)) {
                return false;
            }
            if (gen->spread < 0) {
                return fail(loc / QStringLiteral("spread"), QStringLiteral("expected a spread of zero or more"));
            }
            gen->state = defaultSeed;
            if (obj.contains(QStringLiteral("seed"))) {
                const double seed = obj.value(QStringLiteral("seed")).toDouble(-1);
                if (seed < 0 || seed > 4294967295.0 || seed != std::floor(seed)) {
                    return fail(loc / QStringLiteral("seed"), QStringLiteral("expected a whole number from 0 to 4294967295"));
                }
                gen->state = quint32(seed);
            }
            return true;
        }
        case Gen::Steps: {
            if (!num("base", &gen->base)) {
                return false;
            }
            const Loc changesLoc = loc / QStringLiteral("changes");
            if (!obj.value(QStringLiteral("changes")).isArray()) {
                return fail(changesLoc, QStringLiteral("expected an array of [time, value] pairs"));
            }
            const QJsonArray changes = obj.value(QStringLiteral("changes")).toArray();
            for (qsizetype i = 0; i < changes.size(); ++i) {
                const QJsonArray pair = changes.at(i).toArray();
                if (!changes.at(i).isArray() || pair.size() != 2) {
                    return fail(changesLoc / i, QStringLiteral("expected [time, value]"));
                }
                const std::optional<double> t = duration(pair.at(0), changesLoc / i / 0);
                const std::optional<double> v = t ? number(pair.at(1), changesLoc / i / 1) : std::nullopt;
                if (!t || !v) {
                    return false;
                }
                if (!gen->changes.isEmpty() && *t <= gen->changes.last().first) {
                    return fail(changesLoc / i / 0, QStringLiteral("expected strictly increasing time"));
                }
                gen->changes.append({*t, *v});
            }
            return true;
        }
        case Gen::Ramp:
            return num("start", &gen->start) && num("end", &gen->end);
        case Gen::Spike:
            return time("at", &gen->at, false) && time("for", &gen->length, true) && num("by", &gen->by);
        case Gen::Cycle:
            return time("on", &gen->on, true) && time("off", &gen->off, true) && num("low", &gen->low)
                && num("high", &gen->high);
        }
        return false;
    }

    QDir m_roundDir;
    QStringList m_libraries;
    qint64 m_anchorMs;
    QString m_kind;
    QHash<QString, ScenarioData::ParsedFile> *m_files;
    QHash<QString, ScenarioData::Entry> *m_entries;
};

QString summarize(const QString &kind, const QVariant &value) {
    if (kind == QLatin1String("series")) {
        QStringList parts;
        const QVariantList channels = value.toList();
        for (const QVariant &c : channels) {
            const QVariantMap channel = c.toMap();
            const QVariantList points = channel.value(QStringLiteral("points")).toList();
            QString part = QStringLiteral("%1: %2 points").arg(channel.value(QStringLiteral("label")).toString()).arg(points.size());
            if (!points.isEmpty()) {
                double lo = INFINITY, hi = -INFINITY;
                for (const QVariant &p : points) {
                    const double v = p.toList().value(1).toDouble();
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                }
                part += QStringLiteral(", %1 to %2").arg(compactNumber(lo), compactNumber(hi));
            }
            parts << part;
        }
        return parts.isEmpty() ? QStringLiteral("no channels") : parts.join(QStringLiteral(" · "));
    }
    if (kind == QLatin1String("list")) {
        const QVariantList rows = value.toList();
        if (rows.isEmpty()) {
            return QStringLiteral("no rows");
        }
        QStringList fields;
        for (const QVariant &row : rows) {
            for (const QString &key : row.toMap().keys()) {
                if (!fields.contains(key)) {
                    fields << key;
                }
            }
        }
        return elided(QStringLiteral("%1 %2: %3").arg(rows.size()).arg(rows.size() == 1 ? QStringLiteral("row") : QStringLiteral("rows"),
                                                         fields.join(QStringLiteral(", "))));
    }
    const QVariantMap fields = value.toMap();
    if (fields.isEmpty()) {
        return QStringLiteral("no fields");
    }
    QStringList parts;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        parts << it.key() + QStringLiteral(": ") + compactJson(it.value());
    }
    return elided(parts.join(QStringLiteral(", ")));
}

}  // namespace

ScenarioData::ScenarioData(const QDir &roundDir, const QStringList &libraries,
                           const QMap<QString, QString> &declared, qint64 anchorMs)
    : m_roundDir(roundDir), m_libraries(libraries), m_declared(declared), m_anchorMs(anchorMs) {}

QList<ResolvedSource> ScenarioData::resolve(int index, const QJsonObject &scenario) const {
    const QString id = scenario.value(QStringLiteral("id")).toString();
    const Loc root{QString(), QStringLiteral("/scenarios/%1/sources").arg(index), m_roundDir};
    const auto line = [&](const QString &name, const QString &where, const QString &reason) {
        return QStringLiteral("scenario \"%1\" source \"%2\" at %3: %4").arg(id, name, where, reason);
    };
    QList<ResolvedSource> result;
    if (!scenario.contains(QStringLiteral("sources"))) {
        return result;
    }
    const QJsonValue sources = scenario.value(QStringLiteral("sources"));
    if (!sources.isObject()) {
        ResolvedSource bad;
        bad.name = QStringLiteral("<sources>");
        bad.where = root.text();
        bad.error = line(bad.name, bad.where, QStringLiteral("expected an object of sources by name, got %1").arg(jsonType(sources)));
        return {bad};
    }
    const QJsonObject obj = sources.toObject();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        ResolvedSource source;
        source.name = it.key();
        const Loc loc = root / it.key();
        source.where = loc.text();
        if (!m_declared.contains(it.key())) {
            const QStringList known = m_declared.keys();
            source.error = line(source.name, source.where,
                                known.isEmpty() ? QStringLiteral("unknown source (the host declares none)")
                                                : QStringLiteral("unknown source (the host declares %1)").arg(known.join(QStringLiteral(", "))));
            result << source;
            continue;
        }
        source.kind = m_declared.value(it.key());
        Resolver resolver(m_roundDir, m_libraries, m_anchorMs, source.kind, &m_files, &m_entries);
        const std::optional<QVariant> value = resolver.source(it.value(), loc);
        source.origin = resolver.origin;
        if (value) {
            source.value = *value;
            source.record = resolver.record;
            if (resolver.entryKey.isEmpty()) {
                source.summary = summarize(source.kind, *value);
            } else {
                QString &summary = m_entries[resolver.entryKey].summary;
                if (summary.isEmpty()) {
                    summary = summarize(source.kind, *value);
                }
                source.summary = summary;
            }
        } else {
            source.error = line(source.name, resolver.errorWhere, resolver.error);
        }
        result << source;
    }
    return result;
}

bool ScenarioData::adjust(ResolvedSource *source, const QJsonObject &changes) const {
    if (source->record.isEmpty() || !source->value.isValid()) {
        return false;
    }
    const Loc loc{QString(), source->where, m_roundDir};
    const auto resolver = [&] { return Resolver(m_roundDir, m_libraries, m_anchorMs, source->kind, &m_files, &m_entries); };
    QJsonObject record = source->record, adjusted;
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        if (!record.contains(it.key()) || record.value(it.key()) == it.value()) {
            continue;
        }
        Resolver field = resolver();
        if (!field.fromRecord({{it.key(), it.value()}}, loc)) {
            qWarning("protoboard: %s: %s", qPrintable(field.errorWhere), qPrintable(field.error));
            continue;
        }
        record.insert(it.key(), it.value());
        adjusted.insert(it.key(), it.value());
    }
    if (adjusted == source->adjusted) {
        return false;
    }
    source->adjusted = adjusted;
    source->value = *resolver().fromRecord(record, loc);
    source->summary = summarize(source->kind, source->value);
    return true;
}

QStringList ScenarioData::libraryDirs(const QDir &roundDir) {
    QStringList dirs{roundDir.absoluteFilePath(QStringLiteral("data"))};
    const QString env = qEnvironmentVariable("PROTOBOARD_DATA");
    if (!env.isEmpty()) {
        dirs << QDir(env).absolutePath();
        return dirs;
    }
    QDir dir(roundDir.absolutePath());
    do {
        const QString candidate = dir.absoluteFilePath(QStringLiteral(".protoboard/data"));
        if (QFileInfo(candidate).isDir()) {
            dirs << candidate;
            break;
        }
    } while (dir.cdUp());
    return dirs;
}

qint64 ScenarioData::anchorNow() {
    const QString env = qEnvironmentVariable("PROTOBOARD_NOW");
    qint64 ms = QDateTime::currentMSecsSinceEpoch();
    if (!env.isEmpty()) {
        bool ok = false;
        const qint64 number = env.toLongLong(&ok);
        if (ok) {
            ms = number;
        } else if (const QDateTime t = QDateTime::fromString(env, Qt::ISODate); t.isValid()) {
            ms = t.toMSecsSinceEpoch();
        } else {
            qWarning("protoboard: PROTOBOARD_NOW is neither milliseconds nor an ISO 8601 time: %s", qPrintable(env));
        }
    }
    return ms - ms % 1000;
}

}  // namespace protoboard
