#include "sourceadapter.hh"

#include <QMetaProperty>

namespace protoboard {

SourceAdapter::SourceAdapter(const QString &name, Kind kind, bool pulled, QObject *parent)
    : QObject(parent), m_name(name), m_kind(kind), m_pulled(pulled) {}

QString SourceAdapter::kindName(Kind kind) {
    switch (kind) {
    case Kind::Series:
        return QStringLiteral("series");
    case Kind::Record:
        return QStringLiteral("record");
    case Kind::List:
        return QStringLiteral("list");
    }
    return {};
}

PropertySource::PropertySource(const QString &name, QObject *target, QObject *parent)
    : SourceAdapter(name, Kind::Record, false, parent), m_target(target) {}

QString PropertySource::apply(const QVariant &value) {
    if (!m_target) {
        return QStringLiteral("the target object is gone");
    }
    const QMetaObject *meta = m_target->metaObject();
    const QVariantMap fields = value.toMap();
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        const int index = meta->indexOfProperty(it.key().toUtf8().constData());
        if (index < 0) {
            return QStringLiteral("%1 has no property \"%2\"").arg(QString::fromUtf8(meta->className()), it.key());
        }
        const QMetaProperty property = meta->property(index);
        if (!m_original.contains(it.key())) {
            m_original.insert(it.key(), property.read(m_target));
        }
        if (!property.write(m_target, it.value())) {
            return QStringLiteral("cannot set %1.%2 to %3")
                .arg(QString::fromUtf8(meta->className()), it.key(), it.value().toString());
        }
    }
    return {};
}

void PropertySource::reset() {
    if (m_target) {
        for (auto it = m_original.cbegin(); it != m_original.cend(); ++it) {
            m_target->setProperty(it.key().toUtf8().constData(), it.value());
        }
    }
    m_original.clear();
}

}  // namespace protoboard
