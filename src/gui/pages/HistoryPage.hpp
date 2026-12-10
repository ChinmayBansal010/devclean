#pragma once

#include <QWidget>

class QTableWidget;

class HistoryPage final : public QWidget
{
    Q_OBJECT
public:
    explicit HistoryPage(QWidget* parent = nullptr);
    void refresh();
signals:
    void restoreRequested(const QString& operationId);
private:
    QTableWidget* table_ = nullptr;
};
