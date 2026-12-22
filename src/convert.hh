#pragma once

#include <QVariant>

#include <optional>

namespace protoboard {

// `value`, as a round's JSON gives it, as a value of `type`, the type of the property it goes
// into; none when it cannot be one. A `var` takes any value as it is. An array goes into a
// list<int> and its like an entry at a time, which QVariant::convert() refuses.
std::optional<QVariant> convertTo(const QVariant &value, QMetaType type);

// What the entries of a list type (list<int>, QList<QColor>) are; invalid for any other type.
QMetaType entryTypeOf(QMetaType type);
// A list of type `type` with `entries`, each of its entries' type.
QVariant listOf(QMetaType type, const QVariantList &entries);

// `value` as JSON text on one line, for a message.
QString toText(const QVariant &value);

}  // namespace protoboard
