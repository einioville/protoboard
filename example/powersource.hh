#pragma once

#include "powerhistory.hh"

#include <sourceadapter.hh>

#include <QPointer>

// protoboard's way into PowerHistory, written once for the app: a round's scenarios feed
// "grid-phases" plain time-value series, and this turns them into the packet the
// backend would send. The graph asks for its history itself, so the source is pulled:
// each request() of the graph reaches protoboard, which answers with apply().
class PowerHistorySource : public protoboard::SourceAdapter {
    Q_OBJECT

public:
    explicit PowerHistorySource(PowerHistory *history, QObject *parent = nullptr);

    QString apply(const QVariant &value) override;
    void reset() override;

private:
    QPointer<PowerHistory> m_history;
};
