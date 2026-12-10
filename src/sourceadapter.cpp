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
    const QString className = QString::fromUtf8(meta->className());
    const QVariantMap fields = value.toMap();
    // Every field is found and converted to its property's type before any is written, so
    // a refused record changes nothing and no setter runs for it.
    QList<std::pair<QMetaProperty, QVariant>> writes;
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        const int index = meta->indexOfProperty(it.key().toUtf8().constData());
        if (index < 0) {
            return QStringLiteral("%1 has no property \"%2\"").arg(className, it.key());
        }
        const QMetaProperty property = meta->property(index);
        if (!property.isWritable()) {
            return QStringLiteral("%1.%2 is read-only").arg(className, it.key());
        }
        QVariant converted = it.value();
        const QMetaType type = property.metaType();
        // A QVariant property (a QML `var`) takes any value as it is.
        if (type != QMetaType::fromType<QVariant>() && converted.metaType() != type && !converted.convert(type)) {
            return QStringLiteral("cannot set %1.%2 (%3) to %4")
                .arg(className, it.key(), QString::fromLatin1(type.name()), it.value().toString());
        }
        writes.append({property, converted});
    }
    QVariantMap before;
    for (const auto &[property, converted] : std::as_const(writes)) {
        const QString name = QString::fromLatin1(property.name());
        const QVariant old = property.read(m_target);
        if (!property.write(m_target, converted)) {
            // A setter that refused a value of its own type: what this call set goes back.
            for (auto undo = before.cbegin(); undo != before.cend(); ++undo) {
                m_target->setProperty(undo.key().toUtf8().constData(), undo.value());
            }
            return QStringLiteral("cannot set %1.%2 to %3").arg(className, name, converted.toString());
        }
        before.insert(name, old);
    }
    // Only now, with the whole record taken, does reset() learn what to put back.
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (!m_original.contains(it.key())) {
            m_original.insert(it.key(), it.value());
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
