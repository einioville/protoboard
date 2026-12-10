#include "powerhistory.hh"

#include <QDataStream>

void PowerHistory::setSite(const QString &site) {
    if (m_site != site) {
        m_site = site;
        emit siteChanged();
    }
}

void PowerHistory::setFuseLimit(double limit) {
    if (m_fuseLimit != limit) {
        m_fuseLimit = limit;
        emit fuseLimitChanged();
    }
}

void PowerHistory::request() {
    if (!m_phases.isEmpty()) {
        m_phases.clear();
        emit phasesChanged();
    }
    setLoading(true);
    emit historyRequested();
}

bool PowerHistory::receive(const QByteArray &packet) {
    QDataStream in(packet);
    quint8 phaseCount = 0;
    in >> phaseCount;
    QVariantList phases;
    for (int i = 0; i < phaseCount; ++i) {
        quint8 labelLength = 0;
        in >> labelLength;
        QByteArray label(labelLength, Qt::Uninitialized);
        if (in.readRawData(label.data(), labelLength) != labelLength) {
            return false;
        }
        quint32 count = 0;
        in >> count;
        QVariantList points;
        for (quint32 k = 0; k < count && in.status() == QDataStream::Ok; ++k) {
            qint64 t = 0;
            double watts = 0;
            in >> t >> watts;
            points << QVariant(QVariantList{t, watts});
        }
        phases << QVariantMap{{QStringLiteral("label"), QString::fromUtf8(label)}, {QStringLiteral("points"), points}};
    }
    if (in.status() != QDataStream::Ok) {
        return false;
    }
    m_phases = phases;
    emit phasesChanged();
    setLoading(false);
    return true;
}

void PowerHistory::clear() {
    m_phases.clear();
    emit phasesChanged();
    setLoading(false);
}

void PowerHistory::setLoading(bool loading) {
    if (m_loading != loading) {
        m_loading = loading;
        emit loadingChanged();
    }
}
