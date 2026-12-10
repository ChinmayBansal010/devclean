#pragma once

#include "core/CleanupPlanner.hpp"

#include <QWidget>

class QTableWidget;

class CleanupPage final : public QWidget
{
    Q_OBJECT
public:
    explicit CleanupPage(QWidget* parent = nullptr);
    QTableWidget* table() const;
    void setPlan(const CleanupPlan& plan);

signals:
    void dryRunRequested();
    void executeRequested();
    void restoreRequested();

private:
    QTableWidget* table_ = nullptr;
};
