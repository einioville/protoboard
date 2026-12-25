#include "webproject.hh"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QUrl>
#include <QtWebEngineQuick/QQuickWebEngineProfile>

#include <optional>

namespace protoboard {

namespace {

constexpr auto kFolder = ".protoboard";
constexpr auto kFile = "web.json";
// Of the machine itself, so a page there has what browsers keep for secure origins; port 80
// is never asked, since every request is answered before it leaves the page.
constexpr auto kServedOrigin = "http://protoboard.localhost";

// The nearest `name` in a folder above the round, or in it; "" when there is none.
QString nearest(QDir dir, const QString &name) {
    do {
        if (const QString path = dir.absoluteFilePath(name); QFileInfo::exists(path)) {
            return path;
        }
    } while (dir.cdUp());
    return {};
}

std::optional<SourceAdapter::Kind> kindOf(const QString &name) {
    for (const SourceAdapter::Kind kind : {SourceAdapter::Kind::Series, SourceAdapter::Kind::Record, SourceAdapter::Kind::List}) {
        if (SourceAdapter::kindName(kind) == name) {
            return kind;
        }
    }
    return {};
}

QString typeOf(const QString &path) {
    // Those a browser refuses under another type, whatever the system's own list calls them.
    static const QHash<QString, QString> types{
        {QStringLiteral("html"), QStringLiteral("text/html")},       {QStringLiteral("htm"), QStringLiteral("text/html")},
        {QStringLiteral("js"), QStringLiteral("text/javascript")},   {QStringLiteral("mjs"), QStringLiteral("text/javascript")},
        {QStringLiteral("css"), QStringLiteral("text/css")},         {QStringLiteral("json"), QStringLiteral("application/json")},
        {QStringLiteral("svg"), QStringLiteral("image/svg+xml")},    {QStringLiteral("wasm"), QStringLiteral("application/wasm")},
        {QStringLiteral("woff2"), QStringLiteral("font/woff2")},     {QStringLiteral("webmanifest"), QStringLiteral("application/manifest+json")},
    };
    const QString type = types.value(QFileInfo(path).suffix().toLower());
    const QString name = type.isEmpty() ? QMimeDatabase().mimeTypeForFile(path).name() : type;
    return name.startsWith(QLatin1String("text/")) ? name + QStringLiteral("; charset=utf-8") : name;
}

}  // namespace

WebSource::WebSource(const QString &name, Kind kind, const QString &url, QObject *parent)
    : SourceAdapter(name, kind, false, parent), m_url(url) {}

QString WebSource::apply(const QVariant &value) {
    m_value = value;
    emit changed();
    return {};
}

void WebSource::reset() {
    m_value.clear();
    emit changed();
}

WebProject::WebProject(const QString &roundDir, int devToolsPort, QObject *parent)
    : QObject(parent), m_round(QDir(roundDir).absolutePath()), m_root(m_round), m_devToolsPort(devToolsPort),
      m_origin(QString::fromLatin1(kServedOrigin)) {
    if (const QString folder = nearest(m_round, QString::fromLatin1(kFolder)); !folder.isEmpty()) {
        m_root = QFileInfo(folder).dir();
    }
    if (const QString path = nearest(m_round, QStringLiteral("%1/%2").arg(kFolder, kFile)); !path.isEmpty()) {
        load(path);
    }
}

void WebProject::load(const QString &path) {
    QStringList errors;
    const auto at = [&](const QString &where, const QString &reason) {
        errors << QStringLiteral("%1 at %2: %3").arg(path, where.isEmpty() ? QStringLiteral("/") : where, reason);
    };
    const QDir folder = QFileInfo(path).dir();
    m_root = QFileInfo(folder.absolutePath()).dir();
    QFile file(path);
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(), &parse);
    if (!doc.isObject()) {
        m_error = QStringLiteral("%1 is not a JSON object: %2")
                      .arg(path, file.isOpen() ? parse.errorString() : file.errorString());
        return;
    }
    const QJsonObject config = doc.object();
    // A key misspelt would otherwise do nothing, without a word.
    static const QStringList keys{QStringLiteral("format"), QStringLiteral("root"), QStringLiteral("server"),
                                  QStringLiteral("scripts"), QStringLiteral("sources")};
    for (const QString &key : config.keys()) {
        if (!keys.contains(key)) {
            at(QLatin1Char('/') + key, QStringLiteral("unknown; expected one of %1").arg(keys.join(QStringLiteral(", "))));
        }
    }

    if (const QJsonValue root = config.value(QStringLiteral("root")); !root.isUndefined()) {
        m_root = QDir(QDir::cleanPath(folder.absoluteFilePath(root.toString())));
        if (!root.isString() || !m_root.exists()) {
            at(QStringLiteral("/root"), QStringLiteral("expected a folder, relative to this file"));
        }
    }
    if (const QJsonValue server = config.value(QStringLiteral("server")); !server.isUndefined()) {
        static const QRegularExpression pattern(QStringLiteral("\\Ahttps?://[^/?#\\s]+/?\\z"));
        if (!pattern.match(server.toString()).hasMatch()) {
            at(QStringLiteral("/server"), QStringLiteral("expected the dev server's address, as \"http://localhost:5173\""));
        } else {
            m_origin = server.toString();
            m_origin.chop(m_origin.endsWith(QLatin1Char('/')) ? 1 : 0);
            m_served = false;
        }
    }
    const QJsonValue scripts = config.value(QStringLiteral("scripts"));
    if (!scripts.isUndefined() && !scripts.isArray()) {
        at(QStringLiteral("/scripts"), QStringLiteral("expected an array of files"));
    }
    for (const QJsonValue &script : scripts.toArray()) {
        const QString name = folder.absoluteFilePath(script.toString());
        if (script.toString().isEmpty() || !QFileInfo(name).isFile()) {
            at(QStringLiteral("/scripts"), QStringLiteral("there is no file \"%1\" beside this one").arg(script.toString()));
        } else {
            m_scripts << name;
        }
    }
    const QJsonValue sources = config.value(QStringLiteral("sources"));
    if (!sources.isUndefined() && !sources.isObject()) {
        at(QStringLiteral("/sources"), QStringLiteral("expected an object of sources by name"));
    }
    static const QRegularExpression namePattern(QStringLiteral("\\A[a-z][a-z0-9-]*\\z"));
    static const QRegularExpression urlPattern(QStringLiteral("\\A(/|https?://)\\S*\\z"));
    const QJsonObject declared = sources.toObject();
    for (auto it = declared.begin(); it != declared.end(); ++it) {
        const QString where = QStringLiteral("/sources/") + it.key();
        const QJsonObject source = it.value().toObject();
        const auto kind = kindOf(source.value(QStringLiteral("kind")).toString());
        const QJsonValue url = source.value(QStringLiteral("url"));
        if (!namePattern.match(it.key()).hasMatch()) {
            at(where, QStringLiteral("expected a name of lower-case letters, digits and dashes"));
        } else if (!kind) {
            at(where + QStringLiteral("/kind"), QStringLiteral("expected \"record\", \"list\" or \"series\""));
        } else if (!url.isUndefined() && !urlPattern.match(url.toString()).hasMatch()) {
            at(where + QStringLiteral("/url"), QStringLiteral("expected a path from \"/\", or a whole address"));
        } else {
            auto *made = new WebSource(it.key(), *kind, url.toString(), this);
            connect(made, &WebSource::changed, this, &WebProject::dataChanged);
            m_sources << made;
        }
    }
    m_error = errors.join(QLatin1Char('\n'));
}

QVariantList WebProject::answering() const {
    QVariantList result;
    for (const WebSource *source : m_sources) {
        if (!source->url().isEmpty()) {
            result << QVariantMap{{QStringLiteral("name"), source->name()}, {QStringLiteral("url"), source->url()}};
        }
    }
    return result;
}

QVariantMap WebProject::data() const {
    QVariantMap result;
    for (const WebSource *source : m_sources) {
        if (source->value().isValid()) {
            result.insert(source->name(), source->value());
        }
    }
    return result;
}

QList<SourceAdapter *> WebProject::sources() const {
    return QList<SourceAdapter *>(m_sources.begin(), m_sources.end());
}

QVariantMap WebProject::address(const QString &url, const QString &file) const {
    const auto answer = [](const QString &address, const QString &error) {
        return QVariantMap{{QStringLiteral("url"), address}, {QStringLiteral("error"), error}};
    };
    if (!url.isEmpty()) {
        return answer(url.startsWith(QLatin1Char('/')) ? m_origin + url : url, {});
    }
    const qsizetype end = file.indexOf(QRegularExpression(QStringLiteral("[?#]")));
    const QString name = end < 0 ? file : file.left(end);
    const QString path = QDir::cleanPath(m_round.absoluteFilePath(name));
    // A dev server would send the app's own index.html for a file that is not there.
    if (!QFileInfo(path).isFile()) {
        return answer({}, QStringLiteral("there is no file %1 in the round").arg(name));
    }
    const QString relative = m_root.relativeFilePath(path);
    if (relative.startsWith(QLatin1String("../"))) {
        return answer({}, QStringLiteral("%1 is outside the project, %2 (web.json's \"root\")").arg(path, m_root.absolutePath()));
    }
    return answer(m_origin + QLatin1Char('/') + QString::fromLatin1(QUrl::toPercentEncoding(relative, "/"))
                      + (end < 0 ? QString() : file.mid(end)), {});
}

QVariantMap WebProject::serve(const QString &url) const {
    QString path = QDir::cleanPath(m_root.absolutePath() + QUrl(url).path(QUrl::FullyDecoded));
    if (QFileInfo(path).isDir()) {
        path += QStringLiteral("/index.html");
    }
    const bool inside = path.startsWith(QDir(m_root).absolutePath() + QLatin1Char('/'));
    QFile file(path);
    if (!inside || !QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("status"), 404}, {QStringLiteral("type"), QStringLiteral("text/plain")}, {QStringLiteral("body"), QString()}};
    }
    return {{QStringLiteral("status"), 200},
            {QStringLiteral("type"), typeOf(path)},
            {QStringLiteral("body"), QString::fromLatin1(file.readAll().toBase64())}};
}

QVariantList WebProject::scripts() const {
    QVariantList result;
    for (const QString &path : m_scripts) {
        result << QVariantMap{{QStringLiteral("name"), m_root.relativeFilePath(path)},
                              {QStringLiteral("text"), read(QUrl::fromLocalFile(path))}};
    }
    return result;
}

QString WebProject::read(const QUrl &url) const {
    QFile file(url.scheme() == QLatin1String("qrc") ? QLatin1Char(':') + url.path() : url.toLocalFile());
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning("protoboard: cannot read %s: %s", qPrintable(url.toString()), qPrintable(file.errorString()));
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

QString WebProject::encode(const QString &text) const {
    return QString::fromLatin1(text.toUtf8().toBase64());
}

QObject *WebProject::newProfile() {
    return new QQuickWebEngineProfile(this);
}

}  // namespace protoboard
