#include "session.hh"

#include "convert.hh"
#include "noteimage.hh"
#include "sourceadapter.hh"

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QMetaProperty>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTextStream>
#include <QTimer>

#include <algorithm>

namespace protoboard {

namespace {

constexpr auto kRoundFile = "round.json";
constexpr auto kRoundFormat = "protoboard-round/1";
constexpr auto kDraftFile = "review-draft.json";
constexpr auto kLockFile = "review.lock";
constexpr auto kCheckLockFile = "check.lock";
constexpr auto kFeedbackFile = "feedback.json";
constexpr auto kImageDir = "feedback";
constexpr auto kCaptureDir = "captures";
constexpr auto kCheckFile = "check.json";
constexpr auto kCheckDir = "check";

QJsonObject readJson(const QString &path, QString *error) {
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
    return doc.object();
}

// Why round.json cannot be reviewed, one line per problem; empty when it can. Ids name
// files (feedback/<prototype>--<scenario>.png) and views ("<prototype>|<scenario>"), so
// they are letters and digits with single "-" or "_" between them, and differ in more
// than case: no two views then share a name, on any file system, and none starts like
// an inherited JavaScript member ("__proto__").
QStringList validate(const QJsonObject &round) {
    // \A and \z: PCRE's $ would also match before a final newline ("A\n").
    static const QRegularExpression idPattern(QStringLiteral("\\A[A-Za-z0-9]+([_-][A-Za-z0-9]+)*\\z"));
    static const QRegularExpression typePattern(QStringLiteral("\\A[A-Za-z_][A-Za-z0-9_]*(\\.[A-Za-z_][A-Za-z0-9_]*)*\\.[A-Za-z_][A-Za-z0-9_]*\\z"));
    QStringList errors;
    const auto at = [&](const QString &where, const QString &reason) {
        errors << QStringLiteral("round.json at %1: %2").arg(where, reason);
    };
    // `settle`: the least time a view takes to settle, in milliseconds.
    const auto checkSettle = [&](const QJsonObject &obj, const QString &where) {
        const QJsonValue settle = obj.value(QStringLiteral("settle"));
        if (!settle.isUndefined() && (!settle.isDouble() || settle.toDouble() < 0 || settle.toDouble() > 10000)) {
            at(where + QStringLiteral("/settle"), QStringLiteral("expected milliseconds from 0 to 10000"));
        }
    };
    checkSettle(round, QString());
    // Each entry's id: present, well formed and not used before in its list.
    const auto checkIds = [&](const QJsonArray &list, const QString &name, QSet<QString> *seen) {
        for (qsizetype i = 0; i < list.size(); ++i) {
            const QString where = QStringLiteral("/%1/%2").arg(name).arg(i);
            if (!list.at(i).isObject()) {
                at(where, QStringLiteral("expected an object"));
                continue;
            }
            const QJsonValue id = list.at(i).toObject().value(QStringLiteral("id"));
            if (!id.isString() || !idPattern.match(id.toString()).hasMatch()) {
                at(where + QStringLiteral("/id"),
                   QStringLiteral("expected an id of letters and digits, with single \"-\" or \"_\" between them"));
            } else if (seen->contains(id.toString().toLower())) {
                at(where + QStringLiteral("/id"), QStringLiteral("\"%1\" is used twice (ids differ in more than case)").arg(id.toString()));
            } else {
                seen->insert(id.toString().toLower());
            }
        }
    };

    const QJsonValue prototypes = round.value(QStringLiteral("prototypes"));
    if (!prototypes.isArray() || prototypes.toArray().isEmpty()) {
        at(QStringLiteral("/prototypes"), QStringLiteral("expected a non-empty array of prototypes"));
    } else {
        QSet<QString> seen;
        const QJsonArray list = prototypes.toArray();
        checkIds(list, QStringLiteral("prototypes"), &seen);
        for (qsizetype i = 0; i < list.size(); ++i) {
            const QJsonObject proto = list.at(i).toObject();
            const QString where = QStringLiteral("/prototypes/%1").arg(i);
            const bool hasFile = proto.contains(QStringLiteral("file"));
            const bool hasType = proto.contains(QStringLiteral("type"));
            if (!list.at(i).isObject()) {
                continue;
            }
            checkSettle(proto, where);
            if (hasFile == hasType) {
                at(where, hasFile ? QStringLiteral("expected \"file\" or \"type\", not both")
                                  : QStringLiteral("expected a \"file\" or a \"type\""));
            } else if (hasFile && proto.value(QStringLiteral("file")).toString().isEmpty()) {
                at(where + QStringLiteral("/file"), QStringLiteral("expected a file of the round"));
            } else if (hasType && !typePattern.match(proto.value(QStringLiteral("type")).toString()).hasMatch()) {
                at(where + QStringLiteral("/type"), QStringLiteral("expected \"<module URI>.<Type>\""));
            }
        }
    }

    const QJsonValue scenarios = round.value(QStringLiteral("scenarios"));
    if (!scenarios.isUndefined() && !scenarios.isArray()) {
        at(QStringLiteral("/scenarios"), QStringLiteral("expected an array of scenarios"));
    } else if (scenarios.isArray()) {
        QSet<QString> seen;
        const QJsonArray list = scenarios.toArray();
        checkIds(list, QStringLiteral("scenarios"), &seen);
        for (qsizetype i = 0; i < list.size(); ++i) {
            const QJsonObject scenario = list.at(i).toObject();
            for (const QString &key : {QStringLiteral("data"), QStringLiteral("properties")}) {
                if (scenario.contains(key) && !scenario.value(key).isObject()) {
                    at(QStringLiteral("/scenarios/%1/%2").arg(i).arg(key), QStringLiteral("expected an object"));
                }
            }
            if (scenario.contains(QStringLiteral("setup")) && scenario.value(QStringLiteral("setup")).toString().isEmpty()) {
                at(QStringLiteral("/scenarios/%1/setup").arg(i), QStringLiteral("expected a file of the round"));
            }
        }
    }
    return errors;
}

// What is wrong in a round.json that opens all the same, one line per problem: a key no part
// of protoboard reads (a misspelled "properties" leaves the prototypes their defaults, and
// everything looks well) and a value that is not what its key takes.
QStringList mistakesIn(const QJsonObject &round) {
    enum Type { Text, Number, Size, Bool, Any };
    using Keys = QList<QPair<QLatin1String, Type>>;
    static const Keys roundKeys{{QLatin1String("format"), Text}, {QLatin1String("title"), Text}, {QLatin1String("round"), Number},
                                {QLatin1String("brief"), Text}, {QLatin1String("canvas"), Any}, {QLatin1String("settle"), Any},
                                {QLatin1String("scenarios"), Any}, {QLatin1String("prototypes"), Any}};
    static const Keys canvasKeys{{QLatin1String("width"), Size}, {QLatin1String("height"), Size},
                                 {QLatin1String("background"), Text}, {QLatin1String("backdrop"), Text},
                                 {QLatin1String("window"), Bool}};
    static const Keys scenarioKeys{{QLatin1String("id"), Text}, {QLatin1String("label"), Text}, {QLatin1String("description"), Text},
                                   {QLatin1String("sources"), Any}, {QLatin1String("properties"), Any},
                                   {QLatin1String("data"), Any}, {QLatin1String("setup"), Text}};
    static const Keys prototypeKeys{{QLatin1String("id"), Text}, {QLatin1String("label"), Text}, {QLatin1String("summary"), Text},
                                    {QLatin1String("file"), Text}, {QLatin1String("type"), Text}, {QLatin1String("baseline"), Bool},
                                    {QLatin1String("width"), Size}, {QLatin1String("height"), Size}, {QLatin1String("settle"), Any}};
    QStringList mistakes;
    const auto at = [&](const QString &where, const QString &reason) {
        mistakes << QStringLiteral("round.json at %1: %2").arg(where, reason);
    };
    const auto look = [&](const QJsonObject &object, const Keys &keys, const QString &where) {
        for (auto it = object.begin(); it != object.end(); ++it) {
            const auto key = std::find_if(keys.begin(), keys.end(), [&](const auto &known) { return it.key() == known.first; });
            const QString place = where + QLatin1Char('/') + it.key();
            if (key == keys.end()) {
                QStringList known;
                for (const auto &[name, type] : keys) {
                    known << name;
                }
                at(place, QStringLiteral("unknown key \"%1\" (it takes %2)").arg(it.key(), known.join(QStringLiteral(", "))));
            } else if (key->second == Text && !it->isString()) {
                at(place, QStringLiteral("expected text"));
            } else if (key->second == Number && !it->isDouble()) {
                at(place, QStringLiteral("expected a number"));
            } else if (key->second == Size && !(it->toDouble() > 0)) {
                at(place, QStringLiteral("expected a size in pixels"));
            } else if (key->second == Bool && !it->isBool()) {
                at(place, QStringLiteral("expected true or false"));
            }
        }
    };
    look(round, roundKeys, QString());
    if (const QJsonValue format = round.value(QStringLiteral("format")); format.isString() && format.toString() != QLatin1String(kRoundFormat)) {
        at(QStringLiteral("/format"), QStringLiteral("expected \"%1\"").arg(QLatin1String(kRoundFormat)));
    }
    if (const QJsonValue canvas = round.value(QStringLiteral("canvas")); canvas.isObject()) {
        look(canvas.toObject(), canvasKeys, QStringLiteral("/canvas"));
        const QString background = canvas.toObject().value(QStringLiteral("background")).toString();
        if (!background.isEmpty() && !QColor::isValidColorName(background)) {
            at(QStringLiteral("/canvas/background"), QStringLiteral("\"%1\" is not a colour").arg(background));
        }
    } else if (!canvas.isUndefined()) {
        at(QStringLiteral("/canvas"), QStringLiteral("expected an object"));
    }
    for (const auto &[list, keys] : {qMakePair(QStringLiteral("scenarios"), &scenarioKeys), qMakePair(QStringLiteral("prototypes"), &prototypeKeys)}) {
        const QJsonArray entries = round.value(list).toArray();
        for (qsizetype i = 0; i < entries.size(); ++i) {
            look(entries.at(i).toObject(), *keys, QStringLiteral("/%1/%2").arg(list).arg(i));
        }
    }
    return mistakes;
}

// Why `draft` is not one the window can restore, "" when it is: what Store.restore() and
// the notes it rebuilds read, in the types they read it as.
QString checkDraft(const QJsonObject &draft) {
    if (draft.value(QStringLiteral("format")).toString() != QLatin1String("protoboard-draft/1")) {
        return QStringLiteral("it is not a protoboard-draft/1");
    }
    const auto isNumbers = [](const QJsonValue &v) {
        if (!v.isArray()) {
            return false;
        }
        for (const QJsonValue &n : v.toArray()) {
            if (!n.isDouble()) {
                return false;
            }
        }
        return true;
    };
    for (const char *key : {"protos", "views"}) {
        const QJsonValue v = draft.value(QLatin1String(key));
        if (!v.isUndefined() && !v.isObject()) {
            return QStringLiteral("its \"%1\" is not an object").arg(QLatin1String(key));
        }
    }
    if (const QJsonValue note = draft.value(QStringLiteral("roundNote")); !note.isUndefined() && !note.isString()) {
        return QStringLiteral("its \"roundNote\" is not text");
    }
    const QJsonObject protos = draft.value(QStringLiteral("protos")).toObject();
    for (auto it = protos.begin(); it != protos.end(); ++it) {
        const QJsonObject proto = it.value().toObject();
        if (!it.value().isObject() || !proto.value(QStringLiteral("selected")).isBool()
            || !proto.value(QStringLiteral("note")).isString()) {
            return QStringLiteral("prototype \"%1\" in it is not {selected, note}").arg(it.key());
        }
    }
    const QJsonObject views = draft.value(QStringLiteral("views")).toObject();
    for (auto it = views.begin(); it != views.end(); ++it) {
        if (!it.value().isArray()) {
            return QStringLiteral("view \"%1\" in it is not a list of notes").arg(it.key());
        }
        for (const QJsonValue &value : it.value().toArray()) {
            const QJsonObject note = value.toObject();
            const QString kind = note.value(QStringLiteral("kind")).toString();
            // A colour is "#rrggbb", or the {r, g, b, a} an earlier build wrote for a pin's.
            const QJsonValue color = note.value(QStringLiteral("color"));
            const bool colorGood = color.isString()
                || (color.isObject() && color.toObject().value(QStringLiteral("r")).isDouble()
                    && color.toObject().value(QStringLiteral("g")).isDouble()
                    && color.toObject().value(QStringLiteral("b")).isDouble());
            // Its capture names files; one that could not be written is "", and a note from
            // before there were captures has none.
            static const QRegularExpression capturePattern(QStringLiteral("\\A[A-Za-z0-9_-]*\\z"));
            const QJsonValue capture = note.value(QStringLiteral("capture"));
            bool good = value.isObject() && note.value(QStringLiteral("n")).isDouble()
                && note.value(QStringLiteral("text")).isString() && colorGood
                && (capture.isUndefined() || (capture.isString() && capturePattern.match(capture.toString()).hasMatch()));
            if (good && kind == QLatin1String("pin")) {
                good = note.value(QStringLiteral("x")).isDouble() && note.value(QStringLiteral("y")).isDouble();
            } else if (good && kind == QLatin1String("drawing")) {
                const QJsonArray strokes = note.value(QStringLiteral("strokes")).toArray();
                good = !strokes.isEmpty();
                for (const QJsonValue &stroke : strokes) {
                    const QJsonValue points = stroke.toObject().value(QStringLiteral("points"));
                    good = good && isNumbers(points) && points.toArray().size() >= 2 && points.toArray().size() % 2 == 0
                        && stroke.toObject().value(QStringLiteral("width")).isDouble();
                }
            } else {
                good = false;
            }
            if (!good) {
                return QStringLiteral("a note of view \"%1\" in it is not a pin or a drawing").arg(it.key());
            }
        }
    }
    return {};
}

// The views and prototypes `draft` has notes or a choice on that `round` no longer has:
// view keys as "<prototype> / <scenario>", prototypes by id.
QStringList orphansOf(const QVariantMap &draft, const QJsonObject &round) {
    QSet<QString> protoIds, scenarioIds;
    for (const QJsonValue &p : round.value(QStringLiteral("prototypes")).toArray()) {
        protoIds.insert(p.toObject().value(QStringLiteral("id")).toString());
    }
    for (const QJsonValue &s : round.value(QStringLiteral("scenarios")).toArray()) {
        scenarioIds.insert(s.toObject().value(QStringLiteral("id")).toString());
    }
    if (scenarioIds.isEmpty()) {
        scenarioIds.insert(QStringLiteral("default"));
    }
    QStringList orphans;
    const QVariantMap views = draft.value(QStringLiteral("views")).toMap();
    for (auto it = views.cbegin(); it != views.cend(); ++it) {
        const QStringList parts = it.key().split(QLatin1Char('|'));
        if (!it.value().toList().isEmpty()
            && (parts.size() != 2 || !protoIds.contains(parts.at(0)) || !scenarioIds.contains(parts.at(1)))) {
            orphans << QString(it.key()).replace(QLatin1Char('|'), QStringLiteral(" / "));
        }
    }
    const QVariantMap protos = draft.value(QStringLiteral("protos")).toMap();
    for (auto it = protos.cbegin(); it != protos.cend(); ++it) {
        const QVariantMap proto = it.value().toMap();
        if (!protoIds.contains(it.key())
            && (proto.value(QStringLiteral("selected")).toBool() || !proto.value(QStringLiteral("note")).toString().isEmpty())) {
            orphans << it.key();
        }
    }
    return orphans;
}

// `draft` with only what `round` still has.
QVariantMap withoutOrphans(QVariantMap draft, const QJsonObject &round) {
    QSet<QString> protoIds, keys;
    QStringList scenarioIds;
    for (const QJsonValue &s : round.value(QStringLiteral("scenarios")).toArray()) {
        scenarioIds << s.toObject().value(QStringLiteral("id")).toString();
    }
    if (scenarioIds.isEmpty()) {
        scenarioIds << QStringLiteral("default");
    }
    for (const QJsonValue &p : round.value(QStringLiteral("prototypes")).toArray()) {
        const QString id = p.toObject().value(QStringLiteral("id")).toString();
        protoIds.insert(id);
        for (const QString &scenario : std::as_const(scenarioIds)) {
            keys.insert(id + QLatin1Char('|') + scenario);
        }
    }
    QVariantMap views = draft.value(QStringLiteral("views")).toMap();
    for (auto it = views.begin(); it != views.end();) {
        it = keys.contains(it.key()) ? std::next(it) : views.erase(it);
    }
    draft.insert(QStringLiteral("views"), views);
    QVariantMap protos = draft.value(QStringLiteral("protos")).toMap();
    for (auto it = protos.begin(); it != protos.end();) {
        it = protoIds.contains(it.key()) ? std::next(it) : protos.erase(it);
    }
    draft.insert(QStringLiteral("protos"), protos);
    return draft;
}

}  // namespace

Session::Session(const QString &dir, bool checking, const QList<SourceAdapter *> &sources, QObject *parent)
    : QObject(parent), m_dir(dir), m_checking(checking) {
    connect(&m_popups, &Popups::choosingChanged, this, &Session::choosingChanged);
    // The round's lock comes first, before anything is read or written: two windows on one
    // round would overwrite each other's draft and answer, and two checks each other's
    // renders and report, even one that only reports a broken round.json.
    const QString refused = m_checking ? lock(kCheckLockFile, QStringLiteral("checked by another process"))
                                       : lock(kLockFile, QStringLiteral("open in another review window"));
    if (!refused.isEmpty()) {
        m_error = refused;
        m_refused = true;
    }
    QJsonObject round;
    if (m_error.isEmpty()) {
        round = readJson(m_dir.filePath(kRoundFile), &m_error);
    }
    if (m_error.isEmpty()) {
        m_error = validate(round).join(QLatin1Char('\n'));
    }
    if (m_error.isEmpty()) {
        m_mistakes = mistakesIn(round);
        for (const QString &mistake : std::as_const(m_mistakes)) {
            qWarning("protoboard: %s", qPrintable(mistake));
        }
    }
    // A round that cannot be reviewed leaves what an earlier review wrote as it was.
    if (m_error.isEmpty()) {
        if (m_checking) {
            QFile::remove(m_dir.filePath(kCheckFile));
            QDir(m_dir.filePath(kCheckDir)).removeRecursively();
        } else {
            bool draftKept = false;
            if (QFile::exists(m_dir.filePath(kDraftFile))) {
                QString failure;
                const QJsonObject draft = readJson(m_dir.filePath(kDraftFile), &failure);
                if (failure.isEmpty()) {
                    failure = checkDraft(draft);
                }
                const QString everything = QStringLiteral("%1, %2, %3/ and %4/")
                                               .arg(QString::fromLatin1(kDraftFile), QString::fromLatin1(kFeedbackFile),
                                                    QString::fromLatin1(kImageDir), QString::fromLatin1(kCaptureDir));
                if (failure.isEmpty()) {
                    m_draft = draft.toVariantMap();
                    draftKept = true;
                    // Notes on views the round no longer has (an id renamed since) could not
                    // be shown or sent: a copy of the draft and its images keeps them.
                    if (const QStringList orphans = orphansOf(m_draft, round); !orphans.isEmpty()) {
                        if (QString folder, copied = setAside(&folder, false); copied.isEmpty()) {
                            m_draft = withoutOrphans(m_draft, round);
                            m_draftNotice = QStringLiteral("The saved draft has notes on %1, which this round no longer has; "
                                                           "a copy of it and its images is in %2/, and the rest is restored.")
                                                .arg(orphans.join(QStringLiteral(", ")), folder);
                        } else {
                            m_error = QStringLiteral("The saved draft has notes on %1, which this round no longer has, and it "
                                                     "could not be copied aside (%2). Copy %3 out of the round folder, or "
                                                     "put those ids back, then open the round again.")
                                          .arg(orphans.join(QStringLiteral(", ")), copied, everything);
                        }
                    }
                } else if (QString folder, moved = setAside(&folder, true); moved.isEmpty()) {
                    m_draftNotice = QStringLiteral("The saved draft could not be used (%1). It was moved with the earlier "
                                                   "feedback into %2/, and this review starts without it.")
                                        .arg(failure, folder);
                } else {
                    // Nothing of the earlier review may be overwritten, so the review does
                    // not start.
                    m_error = QStringLiteral("The saved draft %1 cannot be used (%2), and it could not be moved aside "
                                             "(%3). Move %4 out of the round folder, then open the round again.")
                                  .arg(QString::fromLatin1(kDraftFile), failure, moved, everything);
                }
            }
            if (m_error.isEmpty()) {
                // A feedback.json from an earlier review of this round would read as this
                // one's answer to whoever waits for the app to exit. What its notes were made
                // on stays with the draft that has them.
                QFile::remove(m_dir.filePath(kFeedbackFile));
                if (!draftKept) {
                    QDir(m_dir.filePath(kImageDir)).removeRecursively();
                    QDir(m_dir.filePath(kCaptureDir)).removeRecursively();
                }
            }
        }
    }
    if (m_error.isEmpty()) {
        m_round = round.toVariantMap();
    }

    for (SourceAdapter *adapter : sources) {
        m_adapters << adapter;
        m_byName.insert(adapter->name(), adapter);
        if (adapter->pulled()) {
            connect(adapter, &SourceAdapter::requested, this, [this, adapter] { requested(adapter); });
        }
    }
    std::sort(m_adapters.begin(), m_adapters.end(),
              [](const auto &a, const auto &b) { return a->name() < b->name(); });
    if (m_error.isEmpty()) {
        resolveSources(round);
        // The window shows the first scenario: its data is in place before any of it is built.
        const QJsonArray scenarios = round.value(QStringLiteral("scenarios")).toArray();
        showScenario(scenarios.isEmpty() ? QStringLiteral("default")
                                         : scenarios.first().toObject().value(QStringLiteral("id")).toString());
    }
}

QUrl Session::url(const QString &relative) const {
    return QUrl::fromLocalFile(m_dir.absoluteFilePath(relative));
}

QString Session::capture(QObject *prototype, const QString &view) {
    if (!m_error.isEmpty() || m_checking || !m_dir.mkpath(kCaptureDir)) {
        return {};
    }
    // One still being restored would go on writing into what is captured now.
    m_state.forget();
    keepCapture();
    // A name no file has yet, a leftover of a removed note's included.
    QString name;
    for (int i = 1; name.isEmpty() || QFile::exists(statePath(name)); ++i) {
        name = QStringLiteral("%1--%2").arg(view).arg(i);
    }
    m_captured.insert(name, {UiState::capture(prototype), {}, false});
    return name;
}

void Session::setPicture(const QString &capture, const QImage &picture) {
    if (const auto it = m_captured.find(capture); it != m_captured.end()) {
        it->picture = picture;
        writeCaptures();
    }
}

void Session::keepCapture() {
    for (Capture &capture : m_captured) {
        capture.kept = true;
    }
    writeCaptures();
}

void Session::writeCaptures() {
    for (auto it = m_captured.begin(); it != m_captured.end();) {
        if (!it->kept) {
            ++it;
            continue;
        }
        // Not writeFile(): that waits for the disk, for seconds when it is busy, with the
        // reviewer drawing. Neither file replaces one, so nothing is lost if it is cut short.
        if (!it->state.isEmpty()) {
            QFile file(statePath(it.key()));
            if (!file.open(QIODevice::WriteOnly) || file.write(UiState::toText(it->state)) < 0) {
                qWarning("protoboard: cannot write %s: %s", qPrintable(file.fileName()), qPrintable(file.errorString()));
                file.remove();
            }
            it->state = {};
        }
        if (it->picture.isNull()) {
            ++it;  // it is on its way
            continue;
        }
        // One that cannot be written is taken again on submit (Review.conclude()).
        if (const QString path = picturePath(it.key()); !it->picture.save(path, "png")) {
            qWarning("protoboard: cannot write %s", qPrintable(path));
            QFile::remove(path);
        }
        it = m_captured.erase(it);
    }
}

QString Session::statePath(const QString &capture) const {
    return m_dir.absoluteFilePath(QStringLiteral("%1/%2.json").arg(kCaptureDir, capture));
}

QString Session::picturePath(const QString &capture) const {
    return m_dir.absoluteFilePath(QStringLiteral("%1/%2.png").arg(kCaptureDir, capture));
}

QUrl Session::pictureUrl(const QString &capture) const {
    return QUrl::fromLocalFile(picturePath(capture));
}

bool Session::hasCapture(const QString &capture) const {
    return QFile::exists(picturePath(capture)) && QFile::exists(statePath(capture));
}

void Session::restoreCapture(QObject *prototype, const QString &capture) {
    m_state.forget();
    if (capture.isEmpty()) {
        return;
    }
    QString failure;
    const QJsonObject state = readJson(statePath(capture), &failure);
    if (failure.isEmpty()) {
        m_state.restore(prototype, state);
    } else {
        qWarning("protoboard: %s", qPrintable(failure));
    }
}

void Session::resumeCapture() {
    m_state.again();
    m_state.forget();
}

QString Session::writeNote(const QString &name, const QString &capture, const QString &note, const QSize &canvas) const {
    m_dir.mkpath(kImageDir);
    const QString failure = writeNoteImage(picturePath(capture), m_dir.absoluteFilePath(QStringLiteral("%1/%2.png").arg(kImageDir, name)),
                                           QJsonDocument::fromJson(note.toUtf8()).object(), canvas);
    if (!failure.isEmpty()) {
        qWarning("protoboard: %s", qPrintable(failure));
    }
    return failure;
}

QString Session::lock(const char *file, const QString &busy) {
    const QString path = m_dir.absoluteFilePath(QString::fromLatin1(file));
    m_lock = std::make_unique<QLockFile>(path);
    // Only a live process holds it: one left by a crash is taken over.
    m_lock->setStaleLockTime(0);
    if (m_lock->tryLock(0)) {
        return {};
    }
    if (!m_dir.exists()) {
        m_lock.reset();
        return QStringLiteral("There is no round folder at %1.").arg(m_dir.absolutePath());
    }
    const QLockFile::LockError error = m_lock->error();
    qint64 pid = 0;
    QString host, app;
    const bool known = m_lock->getLockInfo(&pid, &host, &app);
    m_lock.reset();
    if (error == QLockFile::LockFailedError) {
        return QStringLiteral("This round is %1 (%2). Wait for it or close it; this one leaves the round as it is.")
            .arg(busy, known ? QStringLiteral("%1, process %2 on %3").arg(app).arg(pid).arg(host)
                             : QStringLiteral("it holds %1").arg(path));
    }
    return QStringLiteral("Cannot create %1 (%2), which keeps two processes off one round. Make the round "
                          "folder writable, then try again.")
        .arg(path, error == QLockFile::PermissionError ? QStringLiteral("permission denied")
                                                       : QStringLiteral("an unknown error"));
}

QString Session::setAside(QString *folder, bool move) {
    QString name;
    for (int i = 1; name.isEmpty() || m_dir.exists(name); ++i) {
        name = QStringLiteral("review-recovered-%1").arg(i);
    }
    if (!m_dir.mkdir(name)) {
        return QStringLiteral("cannot create %1/").arg(name);
    }
    const QDir into(m_dir.filePath(name));
    if (!move) {
        // A copy: the draft, feedback.json and every image and capture, each checked, and
        // every capture the draft names among them. A copy that fails is removed whole.
        const auto failed = [&](const QString &why) {
            if (QDir(into).removeRecursively()) {
                return why;
            }
            return QStringLiteral("%1; the partial copy in %2/ could not be removed, delete it by hand")
                .arg(why, into.absolutePath());
        };
        QStringList files{QString::fromLatin1(kDraftFile), QString::fromLatin1(kFeedbackFile)};
        for (const char *entry : {kImageDir, kCaptureDir}) {
            const QString folderName = QString::fromLatin1(entry);
            const QString path = m_dir.filePath(folderName);
            if (!QFileInfo(path).isDir()) {
                continue;
            }
            // Read to list it, searched (executable) to reach what is in it.
            if (!QFileInfo(path).isReadable() || !QFileInfo(path).isExecutable()) {
                return failed(QStringLiteral("cannot read %1/").arg(folderName));
            }
            if (!into.mkdir(folderName)) {
                return failed(QStringLiteral("cannot create %1/%2/").arg(name, folderName));
            }
            for (const QString &file : QDir(path).entryList(QDir::Files)) {
                files << folderName + QLatin1Char('/') + file;
            }
        }
        const QVariantMap views = m_draft.value(QStringLiteral("views")).toMap();
        for (const QVariant &notes : views) {
            for (const QVariant &note : notes.toList()) {
                const QString capture = note.toMap().value(QStringLiteral("capture")).toString();
                const QString png = m_dir.relativeFilePath(picturePath(capture));
                if (!capture.isEmpty() && hasCapture(capture) && !files.contains(png)) {
                    return failed(QStringLiteral("cannot list %1, which the draft names").arg(png));
                }
            }
        }
        // The draft and feedback.json when there; every file listed, whatever it takes.
        for (qsizetype i = 0; i < files.size(); ++i) {
            const QString &file = files.at(i);
            if ((i >= 2 || QFileInfo::exists(m_dir.filePath(file))) && !QFile::copy(m_dir.filePath(file), into.filePath(file))) {
                return failed(QStringLiteral("cannot copy %1 into %2/").arg(file, name));
            }
        }
        *folder = name;
        return {};
    }
    // A move, the draft last; if one step fails, what moved goes back, so the earlier
    // review is either all in the new folder or all where it was.
    QStringList moved;
    for (const char *entry : {kFeedbackFile, kImageDir, kCaptureDir, kDraftFile}) {
        const QString from = QString::fromLatin1(entry);
        if (!QFileInfo::exists(m_dir.filePath(from))) {
            continue;
        }
        if (!m_dir.rename(from, name + QLatin1Char('/') + from)) {
            QStringList stuck;
            for (auto it = moved.crbegin(); it != moved.crend(); ++it) {
                if (!m_dir.rename(name + QLatin1Char('/') + *it, *it)) {
                    stuck << *it;
                }
            }
            m_dir.rmdir(name);
            return stuck.isEmpty() ? QStringLiteral("cannot move %1 into %2/").arg(from, name)
                                   : QStringLiteral("cannot move %1 into %2/, and %3 could not be moved back from there")
                                         .arg(from, name, stuck.join(QStringLiteral(", ")));
        }
        moved << from;
    }
    *folder = name;
    return {};
}

QVariantMap Session::checkProperty(QObject *object, const QString &name, const QVariant &value) const {
    const auto refused = [](const QString &error) { return QVariantMap{{QStringLiteral("error"), error}}; };
    if (!object) {
        return refused(QStringLiteral("it did not load"));
    }
    const QMetaObject *meta = object->metaObject();
    const int index = meta->indexOfProperty(name.toUtf8().constData());
    if (index < 0) {
        return refused(QStringLiteral("has no property \"%1\"").arg(name));
    }
    const QMetaProperty property = meta->property(index);
    if (!property.isWritable()) {
        return refused(QStringLiteral("cannot set \"%1\": it is read-only").arg(name));
    }
    const std::optional<QVariant> converted = convertTo(value, property.metaType());
    if (!converted) {
        return refused(QStringLiteral("\"%1\" (%2) cannot take %3")
                           .arg(name, QString::fromLatin1(property.metaType().name()), toText(value)));
    }
    return {{QStringLiteral("error"), QString()}, {QStringLiteral("value"), *converted}};
}

QString Session::saveDraft(const QString &draft) {
    if (!m_error.isEmpty() || m_checking) {
        return {};
    }
    return writeFile(kDraftFile, draft.toUtf8());
}

QString Session::finish(const QVariantMap &feedback, int exitCode) {
    QTextStream out(stdout);
    if (!m_error.isEmpty()) {
        // Nothing is written: the round is not this review's to answer.
        out << "protoboard: the round could not be opened:\n" << m_error << Qt::endl;
        exitCode = 1;
    } else if (const QString failure = writeJson(kFeedbackFile, feedback); !failure.isEmpty()) {
        out << "protoboard: could not write " << m_dir.absoluteFilePath(kFeedbackFile) << ": " << failure << Qt::endl;
        if (exitCode != 2) {
            return failure;
        }
        exitCode = 1;
    } else {
        tidy(feedback);
        out << "protoboard: " << feedback.value(QStringLiteral("decision")).toString() << " - feedback in "
            << m_dir.absoluteFilePath(kFeedbackFile) << Qt::endl;
    }
    // Queued: the window may be in the middle of closing.
    QTimer::singleShot(0, qApp, [exitCode] { QCoreApplication::exit(exitCode); });
    return {};
}

void Session::tidy(const QVariantMap &feedback) const {
    QSet<QString> named;
    for (const QVariant &prototype : feedback.value(QStringLiteral("prototypes")).toList()) {
        for (const QVariant &view : prototype.toMap().value(QStringLiteral("views")).toList()) {
            for (const QVariant &note : view.toMap().value(QStringLiteral("notes")).toList()) {
                const QString state = note.toMap().value(QStringLiteral("state")).toString();
                named << note.toMap().value(QStringLiteral("image")).toString() << state
                      << QString(state).replace(QRegularExpression(QStringLiteral("json$")), QStringLiteral("png"));
            }
        }
    }
    for (const char *entry : {kImageDir, kCaptureDir}) {
        const QString folder = QString::fromLatin1(entry);
        for (const QString &file : QDir(m_dir.filePath(folder)).entryList(QDir::Files)) {
            if (const QString path = folder + QLatin1Char('/') + file; !named.contains(path)) {
                QFile::remove(m_dir.filePath(path));
            }
        }
        m_dir.rmdir(folder);  // only when nothing is left in it
    }
}

QString Session::checkPath(const QString &name) const {
    m_dir.mkpath(kCheckDir);
    return m_dir.absoluteFilePath(QStringLiteral("%1/%2.png").arg(kCheckDir, name));
}

void Session::finishCheck(const QVariantList &views) {
    QTextStream out(stdout);
    int failed = 0;
    const QString roundError = m_error.isEmpty() ? m_mistakes.join(QLatin1Char('\n')) : m_error;
    if (!roundError.isEmpty()) {
        ++failed;
        const QStringList lines = roundError.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        out << "protoboard check: FAILED " << lines.value(0) << Qt::endl;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            out << "                         " << lines.at(i) << Qt::endl;
        }
    }
    for (const QVariant &entry : views) {
        const QVariantMap view = entry.toMap();
        const QString error = view.value(QStringLiteral("error")).toString();
        failed += error.isEmpty() ? 0 : 1;
        out << "protoboard check: " << (error.isEmpty() ? "ok     " : "FAILED ")
            << view.value(QStringLiteral("prototype")).toString() << " / "
            << view.value(QStringLiteral("scenario")).toString() << "  ";
        if (error.isEmpty()) {
            out << view.value(QStringLiteral("image")).toString() << Qt::endl;
            continue;
        }
        // A load error and each data error on a line of its own.
        const QStringList lines = error.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        out << lines.value(0).simplified() << Qt::endl;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            out << "                         " << lines.at(i).simplified() << Qt::endl;
        }
    }
    if (m_refused) {
        // Another check has the round: its check/ and check.json are left to it.
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(1); });
        return;
    }
    QVariantMap report{{QStringLiteral("format"), QStringLiteral("protoboard-check/1")},
                       {QStringLiteral("views"), views}};
    if (!roundError.isEmpty()) {
        report.insert(QStringLiteral("error"), roundError);
    }
    if (const QString failure = writeJson(kCheckFile, report); !failure.isEmpty()) {
        out << "protoboard check: could not write " << m_dir.absoluteFilePath(kCheckFile) << ": " << failure << Qt::endl;
        ++failed;
    }
    const int exitCode = failed > 0 ? 1 : 0;
    QTimer::singleShot(0, qApp, [exitCode] { QCoreApplication::exit(exitCode); });
}

void Session::resolveSources(const QJsonObject &round) {
    QMap<QString, QString> declared;
    for (const auto &adapter : std::as_const(m_adapters)) {
        declared.insert(adapter->name(), SourceAdapter::kindName(adapter->kind()));
    }
    const ScenarioData data(m_dir, ScenarioData::libraryDirs(m_dir), declared, ScenarioData::anchorNow());
    const QJsonArray scenarios = round.value(QStringLiteral("scenarios")).toArray();
    for (qsizetype i = 0; i < scenarios.size(); ++i) {
        const QJsonObject scenario = scenarios.at(i).toObject();
        m_fed.insert(scenario.value(QStringLiteral("id")).toString(), data.resolve(int(i), scenario));
    }
}

void Session::showScenario(const QString &id) {
    if (m_activated && id == m_active) {
        return;
    }
    m_active = id;
    m_activated = true;
    // A capture still being restored is of the scenario left.
    m_state.forget();
    // Every source starts empty, so one scenario's data never shows in the next.
    for (const auto &adapter : std::as_const(m_adapters)) {
        if (adapter) {
            adapter->reset();
        }
    }
    for (ResolvedSource &source : m_fed[id]) {
        if (SourceAdapter *adapter = m_byName.value(source.name); adapter && source.value.isValid()) {
            apply(adapter, &source);
        }
    }
}

// Applies the source and keeps what the adapter said of it: the latest apply decides, so
// a source refused once and taken on a later request shows as good again.
void Session::apply(SourceAdapter *adapter, ResolvedSource *source) {
    m_applying = adapter;
    const QString failure = adapter->apply(source->value);
    m_applying = nullptr;
    const QString applyError = failure.isEmpty()
        ? QString()
        : QStringLiteral("scenario \"%1\" source \"%2\" at %3: apply failed: %4")
              .arg(m_active, source->name, source->where, failure.simplified());
    if (applyError != source->applyError) {
        source->applyError = applyError;
        ++m_sourcesRev;
        emit sourcesChanged();
    }
}

// Answered on the next pass of the event loop, as a backend would, with the data of
// whatever scenario is on show by then. A request made while the source is being applied
// is answered by that very apply.
void Session::requested(SourceAdapter *adapter) {
    if (adapter == m_applying || m_replying.contains(adapter)) {
        return;
    }
    m_replying.insert(adapter);
    QTimer::singleShot(0, this, [this, adapter = QPointer<SourceAdapter>(adapter), raw = adapter] {
        m_replying.remove(raw);
        if (!adapter) {
            return;
        }
        if (ResolvedSource *source = fed(m_active, adapter->name()); source && source->value.isValid()) {
            apply(adapter, source);
        }
    });
}

ResolvedSource *Session::fed(const QString &scenarioId, const QString &name) {
    auto it = m_fed.find(scenarioId);
    if (it == m_fed.end()) {
        return nullptr;
    }
    for (ResolvedSource &source : *it) {
        if (source.name == name) {
            return &source;
        }
    }
    return nullptr;
}

QVariantList Session::sources(const QString &id) const {
    QVariantList result;
    for (const ResolvedSource &source : m_fed.value(id)) {
        const SourceAdapter *adapter = m_byName.value(source.name);
        const bool pulled = adapter && adapter->pulled();
        result << QVariantMap{{QStringLiteral("name"), source.name},
                              {QStringLiteral("kind"), source.kind},
                              {QStringLiteral("pulled"), pulled},
                              {QStringLiteral("origin"), source.origin},
                              {QStringLiteral("summary"), source.summary},
                              {QStringLiteral("error"), source.problem()}};
    }
    return result;
}

QString Session::sourceErrors(const QString &id) const {
    QStringList errors;
    for (const ResolvedSource &source : m_fed.value(id)) {
        if (!source.problem().isEmpty()) {
            errors << source.problem();
        }
    }
    return errors.join(QLatin1Char('\n'));
}

QString Session::writeJson(const QString &name, const QVariantMap &content) const {
    return writeFile(name, QJsonDocument(QJsonObject::fromVariantMap(content)).toJson(QJsonDocument::Indented));
}

QString Session::writeFile(const QString &name, const QByteArray &content) const {
    QSaveFile file(m_dir.filePath(name));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(content);
        if (file.commit()) {
            return {};
        }
    }
    qWarning("protoboard: cannot write %s: %s", qPrintable(file.fileName()), qPrintable(file.errorString()));
    return file.errorString();
}

}  // namespace protoboard
