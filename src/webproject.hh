#pragma once

#include "sourceadapter.hh"

#include <QDir>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

namespace protoboard {

// A data source of a web project: the plain data itself, which the pages get as
// `protoboard.sources.<name>` and as the answer to the requests its `url` matches.
class WebSource : public SourceAdapter {
    Q_OBJECT

public:
    WebSource(const QString &name, Kind kind, const QString &url, QObject *parent = nullptr);

    QString url() const { return m_url; }
    // Invalid while the scenario on show does not feed it.
    QVariant value() const { return m_value; }

    QString apply(const QVariant &value) override;
    void reset() override;

signals:
    void changed();

private:
    QString m_url;
    QVariant m_value;
};

// The web project a round is of, as its .protoboard/web.json says (the nearest in a folder
// above the round; formats: skills/protoboard/formats.md), and what WebPage.qml needs of the
// host to show its pages. The review window reaches it as `session.web`.
class WebProject : public QObject {
    Q_OBJECT
    // Why web.json cannot be used, one line per problem; empty when it can, or there is none.
    Q_PROPERTY(QString error READ error CONSTANT)
    // Where each page's DevTools listen, on this machine only.
    Q_PROPERTY(int devToolsPort READ devToolsPort CONSTANT)
    // The origin files of the project are at: the dev server's, or, with none, one that only
    // exists in the pages, whose requests serve() answers (`served`).
    Q_PROPERTY(QString origin READ origin CONSTANT)
    Q_PROPERTY(bool served READ served CONSTANT)
    // The sources that answer requests, each {name, url}.
    Q_PROPERTY(QVariantList answering READ answering CONSTANT)
    // What the scenario on show feeds, by source.
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)

public:
    WebProject(const QString &roundDir, int devToolsPort, QObject *parent = nullptr);

    QString error() const { return m_error; }
    int devToolsPort() const { return m_devToolsPort; }
    QString origin() const { return m_origin; }
    bool served() const { return m_served; }
    QVariantList answering() const;
    QVariantMap data() const;
    QList<SourceAdapter *> sources() const;

    // Where a page is: a prototype's `url`, or its `file` (relative to the round, with a
    // query or a fragment if it has one). {url, error}, one of them "".
    Q_INVOKABLE QVariantMap address(const QString &url, const QString &file) const;
    // The project's file at `url` of the origin, when it is `served`: {status, type, body},
    // `body` in base64.
    Q_INVOKABLE QVariantMap serve(const QString &url) const;
    // The project's `scripts`, each {name, text}, read anew at every call.
    Q_INVOKABLE QVariantList scripts() const;
    // A text file; "" when it cannot be read.
    Q_INVOKABLE QString read(const QUrl &file) const;
    // `text` as UTF-8, in base64.
    Q_INVOKABLE QString encode(const QString &text) const;
    // A profile of its own for one page, kept in memory only: two prototypes on one origin
    // share no storage, and nothing outlives the review.
    Q_INVOKABLE QObject *newProfile();

signals:
    void dataChanged();

private:
    void load(const QString &path);

    QDir m_round;
    QDir m_root;
    int m_devToolsPort;
    QString m_origin;
    bool m_served = true;
    QStringList m_scripts;  // absolute paths
    QList<WebSource *> m_sources;
    QString m_error;
};

}  // namespace protoboard
