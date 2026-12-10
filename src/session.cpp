#include "session.hh"

#include "sourceadapter.hh"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>

#include <algorithm>

namespace protoboard {

namespace {

constexpr auto kRoundFile = "round.json";
constexpr auto kDraftFile = "review-draft.json";
constexpr auto kFeedbackFile = "feedback.json";
constexpr auto kSnapshotDir = "feedback";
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

}  // namespace

Session::Session(const QString &dir, bool checking, const QList<SourceAdapter *> &sources, QObject *parent)
    : QObject(parent), m_dir(dir), m_checking(checking) {
    const QJsonObject round = readJson(m_dir.filePath(kRoundFile), &m_error);
    m_round = round.toVariantMap();
    if (m_checking) {
        QFile::remove(m_dir.filePath(kCheckFile));
        QDir(m_dir.filePath(kCheckDir)).removeRecursively();
    } else {
        if (QFile::exists(m_dir.filePath(kDraftFile))) {
            m_draft = readJson(m_dir.filePath(kDraftFile), nullptr).toVariantMap();
        }
        // A feedback.json from an earlier review of this round would read as this one's
        // answer to whoever waits for the app to exit; the snapshots are made again.
        QFile::remove(m_dir.filePath(kFeedbackFile));
        QDir(m_dir.filePath(kSnapshotDir)).removeRecursively();
    }

    for (SourceAdapter *adapter : sources) {
        m_adapters << adapter;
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
    writeJson(kCheckFile, {{QStringLiteral("format"), QStringLiteral("protoboard-check/1")},
                           {QStringLiteral("views"), views}});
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
    // Every source starts empty, so one scenario's data never shows in the next.
    for (const auto &adapter : std::as_const(m_adapters)) {
        if (adapter) {
            adapter->reset();
        }
    }
    for (ResolvedSource &source : m_fed[id]) {
        for (const auto &adapter : std::as_const(m_adapters)) {
            if (adapter && adapter->name() == source.name && source.value.isValid()) {
                apply(adapter, &source);
            }
        }
    }
}

void Session::apply(SourceAdapter *adapter, ResolvedSource *source) {
    m_applying = adapter;
    const QString failure = adapter->apply(source->value);
    m_applying = nullptr;
    if (!failure.isEmpty() && source->error.isEmpty()) {
        source->error = QStringLiteral("scenario \"%1\" source \"%2\" at %3: apply failed: %4")
                            .arg(m_active, source->name, source->where, failure.simplified());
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
        bool pulled = false;
        for (const auto &adapter : m_adapters) {
            if (adapter && adapter->name() == source.name) {
                pulled = adapter->pulled();
            }
        }
        result << QVariantMap{{QStringLiteral("name"), source.name},
                              {QStringLiteral("kind"), source.kind},
                              {QStringLiteral("pulled"), pulled},
                              {QStringLiteral("origin"), source.origin},
                              {QStringLiteral("summary"), source.summary},
                              {QStringLiteral("error"), source.error}};
    }
    return result;
}

QString Session::sourceErrors(const QString &id) const {
    QStringList errors;
    for (const ResolvedSource &source : m_fed.value(id)) {
        if (!source.error.isEmpty()) {
            errors << source.error;
        }
    }
    return errors.join(QLatin1Char('\n'));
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
