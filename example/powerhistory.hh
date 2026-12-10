#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// The house's power draw per grid phase over the last hour, as the app gets it from its
// backend: a component asks for it with request(), and the backend's reply arrives later
// as one binary packet (receive()). The kind of data a round cannot feed through a
// prototype's properties; see PowerHistorySource for how protoboard feeds it.
class PowerHistory : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Each phase: {label: "L1", points: [[ms since the epoch, watts], …]}.
    Q_PROPERTY(QVariantList phases READ phases NOTIFY phasesChanged)
    // Between a request() and its reply.
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    // Where the meter is, and the main fuse's limit per phase in watts (0: unknown).
    Q_PROPERTY(QString site READ site WRITE setSite NOTIFY siteChanged)
    Q_PROPERTY(double fuseLimit READ fuseLimit WRITE setFuseLimit NOTIFY fuseLimitChanged)

public:
    explicit PowerHistory(QObject *parent = nullptr) : QObject(parent) {}

    QVariantList phases() const { return m_phases; }
    bool loading() const { return m_loading; }
    QString site() const { return m_site; }
    void setSite(const QString &site);
    double fuseLimit() const { return m_fuseLimit; }
    void setFuseLimit(double limit);

    // Asks the backend for the history; what was shown is dropped until the reply.
    Q_INVOKABLE void request();

    // A reply from the backend, big-endian: a u8 phase count, then for each phase a
    // u8-length UTF-8 label, a u32 point count and that many (i64 ms since the epoch,
    // f64 watts) pairs. Replaces the history; false for a packet it cannot read.
    bool receive(const QByteArray &packet);

    // Back to no history and no request outstanding.
    void clear();

signals:
    // The backend should send the history.
    void historyRequested();
    void phasesChanged();
    void loadingChanged();
    void siteChanged();
    void fuseLimitChanged();

private:
    void setLoading(bool loading);

    QVariantList m_phases;
    bool m_loading = false;
    QString m_site;
    double m_fuseLimit = 0;
};
