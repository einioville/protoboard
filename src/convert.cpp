#include "convert.hh"

#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaSequence>
#include <QSequentialIterable>

namespace protoboard {

namespace {

#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
using ListView = QMetaSequence::Iterable;
#else
using ListView = QSequentialIterable;
#endif

// A value from QML may still be the engine's own.
QVariant plain(const QVariant &value) {
    return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
}

}  // namespace

QMetaType entryTypeOf(QMetaType type) {
    QVariant list(type, nullptr);
    return type.isValid() && list.canView<ListView>() ? list.view<ListView>().metaContainer().valueMetaType() : QMetaType();
}

QVariant listOf(QMetaType type, const QVariantList &entries) {
    QVariant list(type, nullptr);
    auto view = list.view<ListView>();
    for (const QVariant &entry : entries) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
        view.append(entry);
#else
        view.addValue(entry, ListView::AtEnd);
#endif
    }
    return list;
}

std::optional<QVariant> convertTo(const QVariant &value, QMetaType type) {
    if (type == QMetaType::fromType<QVariant>() || type == QMetaType::fromType<QJSValue>() || value.metaType() == type) {
        return value;
    }
    const QVariant given = plain(value);
    if (QVariant converted = given; converted.metaType() == type || converted.convert(type)) {
        return converted;
    }
    const QMetaType entryType = given.typeId() == QMetaType::QVariantList ? entryTypeOf(type) : QMetaType();
    if (!entryType.isValid()) {
        return {};
    }
    QVariantList entries;
    for (const QVariant &entry : given.toList()) {
        const std::optional<QVariant> converted = convertTo(entry, entryType);
        if (!converted) {
            return {};
        }
        entries << *converted;
    }
    return listOf(type, entries);
}

QString toText(const QVariant &value) {
    // As the one entry of an array, since a document takes no bare value; without its brackets.
    return QString::fromUtf8(QJsonDocument(QJsonArray{QJsonValue::fromVariant(plain(value))}).toJson(QJsonDocument::Compact).chopped(1).mid(1));
}

}  // namespace protoboard
