#include "powersource.hh"

#include <QDataStream>
#include <QIODevice>

PowerHistorySource::PowerHistorySource(PowerHistory *history, QObject *parent)
    : SourceAdapter(QStringLiteral("grid-phases"), Kind::Series, true, parent), m_history(history) {
    connect(history, &PowerHistory::historyRequested, this, &SourceAdapter::requested);
}

QString PowerHistorySource::apply(const QVariant &value) {
    const QVariantList phases = value.toList();
    if (phases.size() > 255) {
        return QStringLiteral("a packet holds at most 255 phases");
    }
    QByteArray packet;
    QDataStream out(&packet, QIODevice::WriteOnly);
    out << quint8(phases.size());
    for (const QVariant &p : phases) {
        const QVariantMap phase = p.toMap();
        const QByteArray label = phase.value(QStringLiteral("label")).toString().toUtf8();
        if (label.size() > 255) {
            return QStringLiteral("label \"%1\" is longer than 255 bytes").arg(QString::fromUtf8(label));
        }
        const QVariantList points = phase.value(QStringLiteral("points")).toList();
        out << quint8(label.size());
        out.writeRawData(label.constData(), int(label.size()));
        out << quint32(points.size());
        for (const QVariant &point : points) {
            const QVariantList pair = point.toList();
            out << pair.value(0).toLongLong() << pair.value(1).toDouble();
        }
    }
    if (!m_history || !m_history->receive(packet)) {
        return QStringLiteral("PowerHistory did not take the packet");
    }
    return {};
}

void PowerHistorySource::reset() {
    if (m_history) {
        m_history->clear();
    }
}
