#include "session.hh"

#include "convert.hh"
#include "noteimage.hh"
#include "sourceadapter.hh"

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QMetaProperty>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSet>
#include <QSettings>
#include <QTextStream>
#include <QTimer>

#include <algorithm>
#include <functional>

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
// The id of the reviewer's own scenario (Review.customId), which no scenario of a round has.
constexpr auto kCustom = "custom";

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

using Report = std::function<void(const QString &where, const QString &reason)>;

// `ranges`: the least and the most a number the reviewer adjusts may be, by property and by
// source and field. Each names one some scenario gives, so a typo does not go unseen.
void checkRanges(const QJsonObject &round, const Report &at) {
    const QJsonValue value = round.value(QStringLiteral("ranges"));
    if (value.isUndefined()) {
        return;
    }
    if (!value.isObject()) {
        at(QStringLiteral("/ranges"), QStringLiteral("expected an object of \"properties\" and \"sources\""));
        return;
    }
    QSet<QString> properties, sources;
    for (const QJsonValue &scenario : round.value(QStringLiteral("scenarios")).toArray()) {
        for (const QString &name : scenario.toObject().value(QStringLiteral("properties")).toObject().keys()) {
            properties.insert(name);
        }
        for (const QString &name : scenario.toObject().value(QStringLiteral("sources")).toObject().keys()) {
            sources.insert(name);
        }
    }
    const auto checkRange = [&](const QJsonValue &range, const QString &where) {
        const QJsonObject obj = range.toObject();
        const QJsonValue min = obj.value(QStringLiteral("min")), max = obj.value(QStringLiteral("max")),
                         step = obj.value(QStringLiteral("step"));
        if (!min.isDouble() || !max.isDouble() || min.toDouble() >= max.toDouble()) {
            at(where, QStringLiteral("expected a \"min\" and a larger \"max\""));
        } else if (!step.isUndefined() && (!step.isDouble() || step.toDouble() <= 0)) {
            at(where + QStringLiteral("/step"), QStringLiteral("expected a number above zero"));
        }
    };
    const QJsonObject ranges = value.toObject();
    for (auto it = ranges.begin(); it != ranges.end(); ++it) {
        const QString where = QStringLiteral("/ranges/") + it.key();
        const bool isProperties = it.key() == QLatin1String("properties");
        if (!isProperties && it.key() != QLatin1String("sources")) {
            at(where, QStringLiteral("expected \"properties\" or \"sources\""));
            continue;
        }
        if (!it.value().isObject()) {
            at(where, QStringLiteral("expected an object of ranges by name"));
            continue;
        }
        const QJsonObject named = it.value().toObject();
        for (auto entry = named.begin(); entry != named.end(); ++entry) {
            const QString place = where + QLatin1Char('/') + entry.key();
            if (!(isProperties ? properties : sources).contains(entry.key())) {
                at(place, isProperties ? QStringLiteral("no scenario gives this property")
                                       : QStringLiteral("no scenario feeds this source"));
            } else if (isProperties) {
                checkRange(entry.value(), place);
            } else if (!entry.value().isObject()) {
                at(place, QStringLiteral("expected an object of ranges by field"));
            } else {
                const QJsonObject fields = entry.value().toObject();
                for (auto field = fields.begin(); field != fields.end(); ++field) {
                    checkRange(field.value(), place + QLatin1Char('/') + field.key());
                }
            }
        }
    }
}

// `web`, on the round or a scenario: how its pages are shown and answered.
void checkWeb(const QJsonObject &of, const QString &where, const Report &at) {
    const QJsonValue value = of.value(QStringLiteral("web"));
    if (value.isUndefined()) {
        return;
    }
    const QString place = where + QStringLiteral("/web");
    if (!value.isObject()) {
        at(place, QStringLiteral("expected an object"));
        return;
    }
    const QJsonObject web = value.toObject();
    for (auto it = web.begin(); it != web.end(); ++it) {
        const QString key = it.key();
        const QJsonValue v = it.value();
        const QString here = place + QLatin1Char('/') + key;
        if (key == QLatin1String("touch") || key == QLatin1String("standalone")) {
            if (!v.isBool()) {
                at(here, QStringLiteral("expected true or false"));
            }
        } else if (key == QLatin1String("userAgent")) {
            if (!v.isString()) {
                at(here, QStringLiteral("expected text"));
            }
        } else if (key == QLatin1String("pixelRatio")) {
            if (!v.isDouble() || v.toDouble() < 1 || v.toDouble() > 4) {
                at(here, QStringLiteral("expected a number from 1 to 4"));
            }
        } else if (key == QLatin1String("colorScheme")) {
            if (v.toString() != QLatin1String("light") && v.toString() != QLatin1String("dark")) {
                at(here, QStringLiteral("expected \"light\" or \"dark\""));
            }
        } else if (key == QLatin1String("safeArea")) {
            static const QStringList sides{QStringLiteral("top"), QStringLiteral("right"), QStringLiteral("bottom"), QStringLiteral("left")};
            const QJsonObject area = v.toObject();
            bool good = v.isObject();
            for (auto side = area.begin(); side != area.end(); ++side) {
                good = good && sides.contains(side.key()) && side.value().isDouble() && side.value().toDouble() >= 0;
            }
            if (!good) {
                at(here, QStringLiteral("expected pixels for any of top, right, bottom and left"));
            }
        } else if (key == QLatin1String("responses")) {
            const QJsonObject responses = v.toObject();
            if (!v.isObject()) {
                at(here, QStringLiteral("expected an object of responses by source"));
            }
            for (auto entry = responses.begin(); entry != responses.end(); ++entry) {
                const QJsonObject response = entry.value().toObject();
                const QString there = here + QLatin1Char('/') + entry.key();
                const QJsonValue status = response.value(QStringLiteral("status")), delay = response.value(QStringLiteral("delay")),
                                 pending = response.value(QStringLiteral("pending"));
                if (!entry.value().isObject()) {
                    at(there, QStringLiteral("expected any of \"status\", \"body\", \"delay\" and \"pending\""));
                }
                for (const QString &name : response.keys()) {
                    if (name != QLatin1String("status") && name != QLatin1String("body") && name != QLatin1String("delay")
                        && name != QLatin1String("pending")) {
                        at(there + QLatin1Char('/') + name, QStringLiteral("unknown; expected status, body, delay or pending"));
                    }
                }
                if (!status.isUndefined() && (status.toInt() < 200 || status.toInt() > 599)) {
                    at(there + QStringLiteral("/status"), QStringLiteral("expected an HTTP status from 200 to 599"));
                }
                if (!delay.isUndefined() && (!delay.isDouble() || delay.toDouble() < 0)) {
                    at(there + QStringLiteral("/delay"), QStringLiteral("expected milliseconds"));
                }
                if (!pending.isUndefined() && !pending.isBool()) {
                    at(there + QStringLiteral("/pending"), QStringLiteral("expected true or false"));
                }
            }
        } else {
            at(here, QStringLiteral("unknown; expected touch, safeArea, colorScheme, pixelRatio, standalone, userAgent or responses"));
        }
    }
}

// `answers`: what became of each note of the round before. The note as "<prototype>/<scenario>/<n>",
// "<prototype>" for its overall note, or "roundNote"; whether it was there is resolveAnswers()'s.
void checkAnswers(const QJsonObject &round, const Report &at) {
    const QJsonValue value = round.value(QStringLiteral("answers"));
    if (value.isUndefined()) {
        return;
    }
    if (!value.isArray()) {
        at(QStringLiteral("/answers"), QStringLiteral("expected an array of answers"));
        return;
    }
    static const QRegularExpression notePattern(QStringLiteral("\\A[A-Za-z0-9_-]+(/[A-Za-z0-9_-]+/[1-9][0-9]*)?\\z"));
    QSet<QString> ids, answered;
    for (const QJsonValue &prototype : round.value(QStringLiteral("prototypes")).toArray()) {
        ids.insert(prototype.toObject().value(QStringLiteral("id")).toString());
    }
    const QJsonArray answers = value.toArray();
    for (qsizetype i = 0; i < answers.size(); ++i) {
        const QString where = QStringLiteral("/answers/%1").arg(i);
        const QJsonObject answer = answers.at(i).toObject();
        const QString note = answer.value(QStringLiteral("note")).toString();
        if (!notePattern.match(note).hasMatch()) {
            at(where + QStringLiteral("/note"),
               QStringLiteral("expected a note of the round before: \"<prototype>/<scenario>/<n>\", \"<prototype>\" or \"roundNote\""));
        } else if (answered.contains(note)) {
            at(where + QStringLiteral("/note"), QStringLiteral("\"%1\" is answered twice").arg(note));
        }
        answered.insert(note);
        if (answer.value(QStringLiteral("text")).toString().trimmed().isEmpty()) {
            at(where + QStringLiteral("/text"), QStringLiteral("expected what became of the note"));
        }
        const QJsonValue in = answer.value(QStringLiteral("in"));
        if (!in.isUndefined() && !in.isArray()) {
            at(where + QStringLiteral("/in"), QStringLiteral("expected an array of prototype ids"));
        }
        for (const QJsonValue &id : in.toArray()) {
            if (!ids.contains(id.toString())) {
                at(where + QStringLiteral("/in"), QStringLiteral("this round has no prototype \"%1\"").arg(id.toString()));
            }
        }
    }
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
    static const QRegularExpression urlPattern(QStringLiteral("\\A(/|https?://)\\S*\\z"));
    QStringList errors;
    const Report at = [&](const QString &where, const QString &reason) {
        errors << QStringLiteral("round.json at %1: %2").arg(where, reason);
    };
    checkWeb(round, QString(), at);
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
            const bool hasUrl = proto.contains(QStringLiteral("url"));
            if (!list.at(i).isObject()) {
                continue;
            }
            checkSettle(proto, where);
            if (hasFile + hasType + hasUrl != 1) {
                at(where, hasFile || hasType || hasUrl ? QStringLiteral("expected one of \"file\", \"type\" and \"url\", not several")
                                                       : QStringLiteral("expected a \"file\", a \"type\" or a \"url\""));
            } else if (hasFile && proto.value(QStringLiteral("file")).toString().isEmpty()) {
                at(where + QStringLiteral("/file"), QStringLiteral("expected a file of the round"));
            } else if (hasType && !typePattern.match(proto.value(QStringLiteral("type")).toString()).hasMatch()) {
                at(where + QStringLiteral("/type"), QStringLiteral("expected \"<module URI>.<Type>\""));
            } else if (hasUrl && !urlPattern.match(proto.value(QStringLiteral("url")).toString()).hasMatch()) {
                at(where + QStringLiteral("/url"), QStringLiteral("expected a path from \"/\" on the dev server, or a whole http address"));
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
            if (scenario.value(QStringLiteral("id")).toString().toLower() == QLatin1String(kCustom)) {
                at(QStringLiteral("/scenarios/%1/id").arg(i),
                   QStringLiteral("\"custom\" is the reviewer's own scenario; give this one another id"));
            }
            for (const QString &key : {QStringLiteral("data"), QStringLiteral("properties")}) {
                if (scenario.contains(key) && !scenario.value(key).isObject()) {
                    at(QStringLiteral("/scenarios/%1/%2").arg(i).arg(key), QStringLiteral("expected an object"));
                }
            }
            if (scenario.contains(QStringLiteral("setup")) && scenario.value(QStringLiteral("setup")).toString().isEmpty()) {
                at(QStringLiteral("/scenarios/%1/setup").arg(i), QStringLiteral("expected a file of the round"));
            }
            checkWeb(scenario, QStringLiteral("/scenarios/%1").arg(i), at);
        }
    }
    checkRanges(round, at);
    checkAnswers(round, at);
    return errors;
}

// Whether a prototype is a web page, as Review.isPage() has it.
bool isPage(const QJsonObject &prototype) {
    static const QRegularExpression html(QStringLiteral("\\.html?([?#].*)?\\z"), QRegularExpression::CaseInsensitiveOption);
    return prototype.contains(QStringLiteral("url")) || html.match(prototype.value(QStringLiteral("file")).toString()).hasMatch();
}

// What of `round`'s web pages this host cannot show: any at all without `web`, and responses
// for a source it does not have. One line per problem.
QStringList pageProblems(const QJsonObject &round, bool web, const QList<SourceAdapter *> &sources) {
    QStringList errors;
    const QJsonArray prototypes = round.value(QStringLiteral("prototypes")).toArray();
    for (qsizetype i = 0; !web && i < prototypes.size(); ++i) {
        if (isPage(prototypes.at(i).toObject())) {
            errors << QStringLiteral("round.json at /prototypes/%1: it is a web page, which this app does not show; open the round "
                                     "with protoboard-web")
                          .arg(i);
        }
    }
    if (!web) {
        return errors;
    }
    QStringList names;
    for (const SourceAdapter *source : sources) {
        names << source->name();
    }
    const auto check = [&](const QJsonObject &of, const QString &where) {
        const QJsonObject responses = of.value(QStringLiteral("web")).toObject().value(QStringLiteral("responses")).toObject();
        for (const QString &name : responses.keys()) {
            if (!names.contains(name)) {
                errors << QStringLiteral("round.json at %1/web/responses/%2: unknown source (declared: %3)")
                              .arg(where, name, names.isEmpty() ? QStringLiteral("none") : names.join(QStringLiteral(", ")));
            }
        }
    };
    check(round, QString());
    const QJsonArray scenarios = round.value(QStringLiteral("scenarios")).toArray();
    for (qsizetype i = 0; i < scenarios.size(); ++i) {
        check(scenarios.at(i).toObject(), QStringLiteral("/scenarios/%1").arg(i));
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
                                {QLatin1String("scenarios"), Any}, {QLatin1String("prototypes"), Any},
                                {QLatin1String("ranges"), Any}, {QLatin1String("answers"), Any}, {QLatin1String("web"), Any}};
    static const Keys canvasKeys{{QLatin1String("width"), Size}, {QLatin1String("height"), Size},
                                 {QLatin1String("background"), Text}, {QLatin1String("backdrop"), Text},
                                 {QLatin1String("window"), Bool}};
    static const Keys scenarioKeys{{QLatin1String("id"), Text}, {QLatin1String("label"), Text}, {QLatin1String("description"), Text},
                                   {QLatin1String("sources"), Any}, {QLatin1String("properties"), Any},
                                   {QLatin1String("data"), Any}, {QLatin1String("setup"), Text}, {QLatin1String("web"), Any}};
    static const Keys prototypeKeys{{QLatin1String("id"), Text}, {QLatin1String("label"), Text}, {QLatin1String("summary"), Text},
                                    {QLatin1String("file"), Text}, {QLatin1String("type"), Text}, {QLatin1String("url"), Text}, {QLatin1String("baseline"), Bool},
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
    // Values the reviewer gave a scenario's data: {properties: {…}, sources: {<name>: {…}}}.
    const auto isAdjusted = [](const QJsonValue &v) {
        const QJsonValue properties = v.toObject().value(QStringLiteral("properties"));
        const QJsonValue sources = v.toObject().value(QStringLiteral("sources"));
        bool good = v.isObject() && (properties.isUndefined() || properties.isObject())
            && (sources.isUndefined() || sources.isObject());
        for (const QJsonValue &fields : sources.toObject()) {
            good = good && fields.isObject();
        }
        return good;
    };
    if (const QJsonValue custom = draft.value(QStringLiteral("custom")); !custom.isUndefined()
        && (!custom.toObject().value(QStringLiteral("from")).isString()
            || !isAdjusted(custom.toObject().value(QStringLiteral("adjusted"))))) {
        return QStringLiteral("its \"custom\" is not {from, adjusted}");
    }
    if (const QJsonValue saved = draft.value(QStringLiteral("scenarios")); !saved.isUndefined()) {
        bool good = saved.isArray();
        for (const QJsonValue &value : saved.toArray()) {
            const QJsonObject scenario = value.toObject();
            good = good && scenario.value(QStringLiteral("label")).isString()
                && scenario.value(QStringLiteral("from")).isString() && isAdjusted(scenario.value(QStringLiteral("adjusted")));
        }
        if (!good) {
            return QStringLiteral("its \"scenarios\" are not {label, from, adjusted} each");
        }
    }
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
                && (capture.isUndefined() || (capture.isString() && capturePattern.match(capture.toString()).hasMatch()))
                && (!it.key().endsWith(QLatin1String("|custom"))
                    || (note.value(QStringLiteral("from")).isString() && isAdjusted(note.value(QStringLiteral("adjusted")))));
            if (good && kind == QLatin1String("pin")) {
                good = note.value(QStringLiteral("x")).isDouble() && note.value(QStringLiteral("y")).isDouble();
            } else if (good && kind == QLatin1String("element")) {
                const auto isElement = [&](const QJsonValue &element, const QJsonValue &box) {
                    return isNumbers(box) && box.toArray().size() == 4 && element.toObject().value(QStringLiteral("path")).isString();
                };
                const QJsonArray elements = note.value(QStringLiteral("elements")).toArray();
                // An earlier build's has one `element`, with its box in the note (Store.restore()).
                good = elements.isEmpty()
                    ? isElement(note.value(QStringLiteral("element")), note.value(QStringLiteral("box")))
                    : std::all_of(elements.begin(), elements.end(), [&](const QJsonValue &element) {
                          return isElement(element, element.toObject().value(QStringLiteral("box")));
                      });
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
                return QStringLiteral("a note of view \"%1\" in it is not a pin, an element or a drawing").arg(it.key());
            }
        }
    }
    return {};
}

// The views and prototypes `draft` has notes or a choice on, and the scenarios it saved data
// for, that `round` no longer has: view keys as "<prototype> / <scenario>", prototypes by id,
// saved data by its label.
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
        const QVariantList notes = it.value().toList();
        // A note on the reviewer's own scenario is of the one that started from.
        const bool there = parts.value(1) == QLatin1String(kCustom)
            ? std::all_of(notes.begin(), notes.end(), [&](const QVariant &note) {
                  return scenarioIds.contains(note.toMap().value(QStringLiteral("from")).toString());
              })
            : scenarioIds.contains(parts.value(1));
        if (!notes.isEmpty() && (parts.size() != 2 || !protoIds.contains(parts.at(0)) || !there)) {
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
    for (const QVariant &saved : draft.value(QStringLiteral("scenarios")).toList()) {
        if (!scenarioIds.contains(saved.toMap().value(QStringLiteral("from")).toString())) {
            orphans << QStringLiteral("data saved as \"%1\"").arg(saved.toMap().value(QStringLiteral("label")).toString());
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
        keys.insert(id + QLatin1Char('|') + QLatin1String(kCustom));
    }
    const auto gone = [&](const QVariant &made) {
        return !scenarioIds.contains(made.toMap().value(QStringLiteral("from")).toString());
    };
    QVariantMap views = draft.value(QStringLiteral("views")).toMap();
    for (auto it = views.begin(); it != views.end();) {
        if (!keys.contains(it.key())) {
            it = views.erase(it);
            continue;
        }
        if (it.key().endsWith(QLatin1String("|custom"))) {
            QVariantList notes = it.value().toList();
            notes.removeIf(gone);
            // Notes are numbered 1..n.
            for (qsizetype i = 0; i < notes.size(); ++i) {
                QVariantMap note = notes.at(i).toMap();
                note.insert(QStringLiteral("n"), i + 1);
                notes[i] = note;
            }
            it.value() = notes;
        }
        ++it;
    }
    if (gone(draft.value(QStringLiteral("custom")))) {
        draft.remove(QStringLiteral("custom"));
    }
    draft.insert(QStringLiteral("views"), views);
    QVariantMap protos = draft.value(QStringLiteral("protos")).toMap();
    for (auto it = protos.begin(); it != protos.end();) {
        it = protoIds.contains(it.key()) ? std::next(it) : protos.erase(it);
    }
    draft.insert(QStringLiteral("protos"), protos);
    QVariantList saved = draft.value(QStringLiteral("scenarios")).toList();
    saved.removeIf(gone);
    draft.insert(QStringLiteral("scenarios"), saved);
    return draft;
}

// What the stage names the item each prototype is in (Stage.qml), with the prototype's id.
constexpr auto kPrototypeName = "protoboard-prototype:";

// That item, for an `object` of a prototype on the stage; null for any other.
const QQuickItem *canvasOf(const QObject *object) {
    while (object && !object->objectName().startsWith(QLatin1String(kPrototypeName))) {
        const auto *item = qobject_cast<const QQuickItem *>(object);
        object = item && item->parentItem() ? item->parentItem() : object->parent();
    }
    return qobject_cast<const QQuickItem *>(object);
}

// The prototype on the stage `object` belongs to, by id; "" when it is in none.
QString prototypeOf(const QObject *object) {
    const QQuickItem *canvas = canvasOf(object);
    return canvas ? canvas->objectName().mid(QLatin1String(kPrototypeName).size()) : QString();
}

// The reviewer's own settings, the same whichever app the review runs in.
QSettings settings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("protoboard"), QStringLiteral("protoboard"));
}
constexpr auto kWindowSize = "window/size";

}  // namespace

Session::Session(const QString &dir, bool checking, const QList<SourceAdapter *> &sources, QObject *web, QObject *parent)
    : QObject(parent), m_dir(dir), m_checking(checking), m_web(web) {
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
    if (m_error.isEmpty() && m_web) {
        m_error = m_web->property("error").toString();
    }
    if (m_error.isEmpty()) {
        m_error = pageProblems(round, m_web != nullptr, sources).join(QLatin1Char('\n'));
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
    connect(&m_state, &UiState::restored, this, &Session::setNotRestored);
    if (m_error.isEmpty()) {
        resolveAnswers(round);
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
    m_taken = name;
    m_takenElements = Elements(prototype, canvasOf(prototype));
    return name;
}

QVariantList Session::elementsAt(QObject *prototype, const QString &pictured, qreal x, qreal y) const {
    return elementsOf(prototype, pictured).at({x, y});
}

QVariantList Session::elementsWithin(QObject *prototype, const QString &pictured, const QRectF &box) const {
    return elementsOf(prototype, pictured).within(box);
}

Elements Session::elementsOf(QObject *prototype, const QString &pictured) const {
    return !pictured.isEmpty() && pictured == m_taken ? m_takenElements : Elements(prototype, canvasOf(prototype));
}

QString Session::sourceOf(QObject *prototype, const QString &path) const {
    const QString source = protoboard::sourceOf(prototype, path);
    const QString round = m_dir.absolutePath() + QLatin1Char('/');
    return source.startsWith(round) ? source.mid(round.size()) : source;
}

// The state of a capture's file, over what was there of it.
void Session::writeState(const QString &capture, const QJsonObject &state) const {
    // Not writeFile(): that waits for the disk, for seconds when it is busy, with the reviewer
    // drawing. No other capture has this name, so nothing is lost if it is cut short.
    QFile file(statePath(capture));
    if (!file.open(QIODevice::WriteOnly) || file.write(UiState::toText(state)) < 0) {
        qWarning("protoboard: cannot write %s: %s", qPrintable(file.fileName()), qPrintable(file.errorString()));
        file.remove();
    }
}

void Session::setCaptured(const QString &capture, const QString &state) {
    const QJsonObject object = QJsonDocument::fromJson(state.toUtf8()).object();
    if (object.isEmpty()) {
        return;
    }
    if (const auto it = m_captured.find(capture); it != m_captured.end() && !it->kept) {
        it->state = object;
    } else if (QFile::exists(statePath(capture))) {
        writeState(capture, object);
    }
}

QString Session::capturedState(const QString &capture) const {
    QFile file(statePath(capture));
    return !capture.isEmpty() && file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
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
        if (!it->state.isEmpty()) {
            writeState(it.key(), it->state);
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

void Session::setNotRestored(const QStringList &paths) {
    if (paths != m_notRestored) {
        m_notRestored = paths;
        emit notRestoredChanged();
    }
}

void Session::restoreCapture(QObject *prototype, const QString &capture) {
    m_state.forget();
    setNotRestored({});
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
    if (const QString failure = writeJson(kFeedbackFile, feedback); !failure.isEmpty()) {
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

bool Session::takesKeys(QObject *focused) const {
    const auto *item = qobject_cast<QQuickItem *>(focused);
    if (!item || prototypeOf(item).isEmpty()) {
        return false;
    }
    // Of Qt's own items only a ComboBox (its type-ahead) and text fields, which the window sees
    // for itself, take letters; of the host's C++ items any may.
    const QMetaObject *type = item->metaObject();
    while (QByteArrayView(type->className()).contains("_QML")) {
        type = type->superClass();
    }
    if (item->inherits("QQuickComboBox") || !QByteArrayView(type->className()).startsWith("QQuick")) {
        return true;
    }
    for (; item && !item->objectName().startsWith(QLatin1String(kPrototypeName)); item = item->parentItem()) {
        for (const QObject *child : item->children()) {
            if (child->inherits("QQuickKeysAttached")) {
                return true;
            }
        }
    }
    return false;
}

void Session::refuse() {
    if (m_checking) {
        finishCheck({});
        return;
    }
    // Nothing is written: the round is not this review's to answer.
    QTextStream(stdout) << "protoboard: the round could not be opened:\n" << m_error << Qt::endl;
    // For a host that starts its event loop all the same.
    QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(1); });
}

QSize Session::windowSize(const QSize &preferred) const {
    if (m_checking) {
        return preferred;
    }
    QSize size = settings().value(QLatin1String(kWindowSize)).toSize();
    if (size.isEmpty()) {
        size = preferred;
    }
    const QScreen *screen = QGuiApplication::primaryScreen();
    // The window's title bar takes room too, and is not in its size.
    return screen ? size.boundedTo(screen->availableSize() - QSize(0, 40)) : size;
}

void Session::keepWindowSize(const QSize &size) const {
    if (!m_checking) {
        settings().setValue(QLatin1String(kWindowSize), size);
    }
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

void Session::watch(QQmlEngine *engine) {
    connect(engine, &QQmlEngine::warnings, this, [this](const QList<QQmlError> &warnings) {
        for (const QQmlError &warning : warnings) {
            // A prototype built earlier takes each scenario's data too, out of sight.
            const QString prototype = prototypeOf(warning.object());
            const QString file = warning.url().isLocalFile() ? warning.url().toLocalFile() : warning.url().toString();
            const QString path = m_dir.relativeFilePath(file);
            const QString line = QStringLiteral("%1:%2: %3")
                                     .arg(warning.url().isLocalFile() && !path.startsWith(QLatin1String("..")) ? path : file)
                                     .arg(warning.line())
                                     .arg(warning.description());
            warn(prototype, line);
        }
    });
}

void Session::warn(const QString &prototype, const QString &line) {
    if (!m_checking) {
        return;
    }
    QStringList &list = m_warnings[prototype.isEmpty() ? m_showing : qMakePair(prototype, m_active)];
    if (!list.contains(line)) {
        list << line;
    }
}

void Session::showing(const QString &prototype, const QString &scenario) {
    m_showing = {prototype, scenario};
}

void Session::finishCheck(const QVariantList &rendered) {
    QTextStream out(stdout);
    int failed = 0;
    // What is wrong with the round itself, not with one view.
    QStringList problems = m_mistakes;
    if (!m_unknownAnswers.isEmpty()) {
        problems << QStringLiteral("round.json at /answers: the round before has no note %1").arg(m_unknownAnswers.join(QStringLiteral(", ")));
    }
    const QString error = m_error.isEmpty() ? problems.join(QLatin1Char('\n')) : m_error;
    QVariantList views;
    for (const QVariant &entry : rendered) {
        QVariantMap view = entry.toMap();
        view.insert(QStringLiteral("warnings"),
                    m_warnings.value({view.value(QStringLiteral("prototype")).toString(), view.value(QStringLiteral("scenario")).toString()}));
        views << view;
    }
    if (!error.isEmpty()) {
        ++failed;
        const QStringList lines = error.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        out << "protoboard check: FAILED " << lines.value(0) << Qt::endl;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            out << "                         " << lines.at(i) << Qt::endl;
        }
    }
    for (const QVariant &entry : views) {
        const QVariantMap view = entry.toMap();
        const QString error = view.value(QStringLiteral("error")).toString();
        const QStringList warnings = view.value(QStringLiteral("warnings")).toStringList();
        failed += error.isEmpty() ? 0 : 1;
        out << "protoboard check: " << (!error.isEmpty() ? "FAILED " : warnings.isEmpty() ? "ok     " : "WARNED ")
            << view.value(QStringLiteral("prototype")).toString() << " / "
            << view.value(QStringLiteral("scenario")).toString() << "  ";
        // A load error and each data error on a line of its own, then each warning.
        QStringList lines = error.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (lines.isEmpty()) {
            lines << view.value(QStringLiteral("image")).toString();
        }
        for (const QString &warning : warnings) {
            lines << QStringLiteral("warning: ") + warning;
        }
        out << lines.value(0).simplified() << Qt::endl;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            out << "                         " << lines.at(i).simplified() << Qt::endl;
        }
    }
    QStringList unanswered;
    for (const QVariant &answer : std::as_const(m_answers)) {
        if (!answer.toMap().value(QStringLiteral("answered")).toBool()) {
            unanswered << answer.toMap().value(QStringLiteral("note")).toString();
        }
    }
    if (!unanswered.isEmpty()) {
        out << "protoboard check: no answer to " << unanswered.join(QStringLiteral(", ")) << " of the round before" << Qt::endl;
    }
    if (m_refused) {
        // Another check has the round: its check/ and check.json are left to it.
        QTimer::singleShot(0, qApp, [] { QCoreApplication::exit(1); });
        return;
    }
    QVariantMap report{{QStringLiteral("format"), QStringLiteral("protoboard-check/1")},
                       {QStringLiteral("views"), views}};
    if (!error.isEmpty()) {
        report.insert(QStringLiteral("error"), error);
    }
    if (!unanswered.isEmpty()) {
        report.insert(QStringLiteral("unanswered"), unanswered);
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
    m_data.emplace(m_dir, ScenarioData::libraryDirs(m_dir), declared, ScenarioData::anchorNow());
    const QJsonArray scenarios = round.value(QStringLiteral("scenarios")).toArray();
    for (qsizetype i = 0; i < scenarios.size(); ++i) {
        const QJsonObject scenario = scenarios.at(i).toObject();
        m_fed.insert(scenario.value(QStringLiteral("id")).toString(), m_data->resolve(int(i), scenario));
    }
}

void Session::customise(const QString &from, const QVariantMap &changes) {
    const bool shown = m_activated && m_active == QLatin1String(kCustom);
    const bool anew = from != m_customFrom;
    QList<ResolvedSource> &sources = m_fed[QLatin1String(kCustom)];
    if (anew) {
        m_customFrom = from;
        sources = m_fed.value(from);
        for (ResolvedSource &source : sources) {
            source.applyError.clear();
        }
    }
    bool changed = anew;
    for (ResolvedSource &source : sources) {
        if (!m_data->adjust(&source, QJsonObject::fromVariantMap(changes.value(source.name).toMap()))) {
            continue;
        }
        changed = true;
        if (SourceAdapter *adapter = m_byName.value(source.name); adapter && shown && !anew) {
            apply(adapter, &source);
        }
    }
    if (shown && anew) {
        feed();
    }
    if (changed) {
        ++m_sourcesRev;
        emit sourcesChanged();
    }
}

// The notes of the round before come from its feedback.json, in the folder the skill keeps
// it in; without that file, an answer shows with only what round.json says of it.
void Session::resolveAnswers(const QJsonObject &round) {
    const QJsonArray answers = round.value(QStringLiteral("answers")).toArray();
    if (answers.isEmpty()) {
        return;
    }
    const QDir before(m_dir.absoluteFilePath(QStringLiteral("../round-%1").arg(round.value(QStringLiteral("round")).toInt(1) - 1)));
    const QJsonObject feedback = readJson(before.filePath(QString::fromLatin1(kFeedbackFile)), nullptr);
    QStringList order;
    QHash<QString, QVariantMap> notes;
    const auto add = [&](const QString &note, const QString &label, const QJsonValue &said, const QString &image) {
        order << note;
        notes.insert(note, {{QStringLiteral("label"), label},
                            {QStringLiteral("said"), said.toString()},
                            {QStringLiteral("image"), image.isEmpty() ? QUrl() : QUrl::fromLocalFile(before.absoluteFilePath(image))}});
    };
    for (const QJsonValue &value : feedback.value(QStringLiteral("prototypes")).toArray()) {
        const QJsonObject prototype = value.toObject();
        const QString id = prototype.value(QStringLiteral("id")).toString();
        const QString label = prototype.value(QStringLiteral("label")).toString(id);
        if (const QJsonValue note = prototype.value(QStringLiteral("note")); !note.toString().isEmpty()) {
            add(id, label, note, {});
        }
        for (const QJsonValue &view : prototype.value(QStringLiteral("views")).toArray()) {
            const QString scenario = view.toObject().value(QStringLiteral("scenario")).toString();
            for (const QJsonValue &note : view.toObject().value(QStringLiteral("notes")).toArray()) {
                const QString n = QString::number(note.toObject().value(QStringLiteral("n")).toInt());
                add(QStringLiteral("%1/%2/%3").arg(id, scenario, n), QStringLiteral("%1 · %2 · %3").arg(label, scenario, n),
                    note.toObject().value(QStringLiteral("text")), note.toObject().value(QStringLiteral("image")).toString());
            }
        }
    }
    if (const QJsonValue note = feedback.value(QStringLiteral("roundNote")); !note.toString().isEmpty()) {
        add(QStringLiteral("roundNote"), QStringLiteral("The whole round"), note, {});
    }
    const auto entry = [&](const QString &note, const QJsonObject &answer) {
        QVariantMap result = notes.value(note, {{QStringLiteral("label"), note}, {QStringLiteral("said"), QString()},
                                                {QStringLiteral("image"), QUrl()}});
        result.insert(QStringLiteral("note"), note);
        result.insert(QStringLiteral("answered"), !answer.isEmpty());
        result.insert(QStringLiteral("text"), answer.value(QStringLiteral("text")).toString());
        result.insert(QStringLiteral("in"), answer.value(QStringLiteral("in")).toArray().toVariantList());
        m_answers << result;
        order.removeOne(note);
    };
    for (const QJsonValue &answer : answers) {
        const QString note = answer.toObject().value(QStringLiteral("note")).toString();
        if (!feedback.isEmpty() && !notes.contains(note)) {
            m_unknownAnswers << note;
        }
        entry(note, answer.toObject());
    }
    const QStringList unanswered = order;
    for (const QString &note : unanswered) {
        entry(note, {});
    }
}

void Session::showScenario(const QString &id) {
    if (m_activated && id == m_active) {
        return;
    }
    m_active = id;
    m_activated = true;
    feed();
}

void Session::feed() {
    // A capture still being restored is of the scenario left.
    m_state.forget();
    // Every source starts empty, so one scenario's data never shows in the next.
    for (const auto &adapter : std::as_const(m_adapters)) {
        if (adapter) {
            adapter->reset();
        }
    }
    for (ResolvedSource &source : m_fed[m_active]) {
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
        QVariantList fields;
        for (auto it = source.record.begin(); it != source.record.end(); ++it) {
            fields << QVariantMap{{QStringLiteral("name"), it.key()}, {QStringLiteral("value"), it.value().toVariant()}};
        }
        result << QVariantMap{{QStringLiteral("name"), source.name},
                              {QStringLiteral("kind"), source.kind},
                              {QStringLiteral("pulled"), pulled},
                              {QStringLiteral("origin"), source.origin},
                              {QStringLiteral("summary"), source.summary},
                              {QStringLiteral("error"), source.problem()},
                              {QStringLiteral("fields"), fields}};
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
