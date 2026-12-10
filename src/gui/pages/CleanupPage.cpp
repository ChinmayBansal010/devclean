#include "gui/pages/CleanupPage.hpp"

#include "gui/GuiFormat.hpp"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
QPushButton* action(const QString& title, QWidget* parent) { auto* value = new QPushButton(title, parent); value->setAutoDefault(false); return value; }
}

CleanupPage::CleanupPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Select cleanup targets directly. Every row shows the exact path, estimated reclaimable space, policy reason, warnings, and safety state."));
    table_ = new QTableWidget(0, 6, this);
    table_->setObjectName("cleanupTargets");
    table_->setHorizontalHeaderLabels({"Select", "Cache", "Path", "Size", "Decision", "Reason"});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    layout->addWidget(table_, 1);
    auto* actions = new QHBoxLayout();
    auto* dryRun = action("Preview selected", this);
    auto* execute = action("Quarantine selected", this);
    auto* restore = action("Restore latest operation", this);
    connect(dryRun, &QPushButton::clicked, this, &CleanupPage::dryRunRequested);
    connect(execute, &QPushButton::clicked, this, &CleanupPage::executeRequested);
    connect(restore, &QPushButton::clicked, this, &CleanupPage::restoreRequested);
    actions->addWidget(dryRun); actions->addWidget(execute); actions->addWidget(restore); actions->addStretch();
    layout->addLayout(actions);
}

QTableWidget* CleanupPage::table() const { return table_; }

void CleanupPage::setPlan(const CleanupPlan& plan)
{
    table_->setRowCount(0);
    for (const auto& item : plan.items) {
        const int row = table_->rowCount(); table_->insertRow(row);
        auto* select = new QTableWidgetItem(); select->setCheckState(Qt::Unchecked);
        select->setData(Qt::UserRole, QString::fromStdString(item.name));
        select->setData(Qt::UserRole + 1, QString::fromStdString(item.originalPath.string()));
        table_->setItem(row, 0, select);
        table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(item.name)));
        table_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(item.originalPath.string())));
        table_->setItem(row, 3, new QTableWidgetItem(DevCleanGui::formatBytes(item.bytes)));
        table_->setItem(row, 4, new QTableWidgetItem(item.safe ? "Eligible" : "Review required"));
        table_->setItem(row, 5, new QTableWidgetItem(QString::fromStdString(item.reason + (item.warnings.empty() ? "" : " — " + item.warnings.front()))));
    }
}
