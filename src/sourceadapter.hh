#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>
#include <QVariantMap>

namespace protoboard {

// One place the host's components read data from (a singleton's property, a model, a
// history series) that a round fills with fake data by name. The host writes one adapter
// per source, once, and hands them all to protoboard::open(). From then on a scenario's
// `sources` in round.json feed each one plain data, and no round deals with the format
// the app itself takes in.
//
// Adapters live on the GUI thread, outlive the review, and use the same singleton and
// model instances the host's QML sees (QQmlEngine::singletonInstance()).
class SourceAdapter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(Kind kind READ kind CONSTANT)
    Q_PROPERTY(bool pulled READ pulled CONSTANT)

public:
    // The shape of the plain data apply() gets:
    //   Series  QVariantList of channels, each QVariantMap {label: QString,
    //           points: QVariantList of QVariantList [qint64 ms since the epoch, double]}
    //   Record  QVariantMap of fields
    //   List    QVariantList of QVariantMap rows
    enum class Kind { Series, Record, List };
    Q_ENUM(Kind)

    // `name` is what round.json calls the source: lower-case letters, digits and dashes,
    // starting with a letter. A `pulled` source is one the component asks for (its history
    // as it is shown, a refresh): the adapter emits requested() then, and protoboard
    // answers it with apply().
    SourceAdapter(const QString &name, Kind kind, bool pulled, QObject *parent = nullptr);

    QString name() const { return m_name; }
    Kind kind() const { return m_kind; }
    bool pulled() const { return m_pulled; }

    // "series", "record" or "list".
    static QString kindName(Kind kind);

    // Replaces what the app has for this source with `value`, the way a reply from its
    // backend would, change notifications and all. Returns "" when the value was taken,
    // else one line saying why not. Called on every switch to a scenario that feeds the
    // source, and again with the same value whenever a pulled source is requested.
    virtual QString apply(const QVariant &value) = 0;

    // Puts the source back in its empty state, what the app shows before any data came.
    // Called for every source on every switch of scenario, before the new one's data.
    virtual void reset() = 0;

signals:
    // The component asked for this source's data. protoboard answers with apply() on the
    // next pass of the event loop, as a backend would.
    void requested();

private:
    QString m_name;
    Kind m_kind;
    bool m_pulled;
};

// A `record` source written straight into an object's properties: each field sets the
// property of the same name on `target` (typically a singleton), and reset() puts back
// what those properties held before protoboard first set them. A record with a field the
// target has no writable property for, or cannot take, changes nothing. For a host object
// whose properties are writable, this is the whole adapter. `target` lives on the GUI
// thread; open() refuses one that is null or lives elsewhere.
class PropertySource : public SourceAdapter {
    Q_OBJECT

public:
    PropertySource(const QString &name, QObject *target, QObject *parent = nullptr);

    QObject *target() const { return m_target; }

    QString apply(const QVariant &value) override;
    void reset() override;

private:
    QPointer<QObject> m_target;
    QVariantMap m_original;
};

}  // namespace protoboard
