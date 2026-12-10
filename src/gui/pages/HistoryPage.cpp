#include "gui/pages/HistoryPage.hpp"

#include "engine/CleanupManifest.hpp"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

HistoryPage::HistoryPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    table_ = new QTableWidget(0, 5, this); table_->setHorizontalHeaderLabels({"Operation", "Created", "Status", "Targets", "Recoverable"});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows); table_->setEditTriggers(QAbstractItemView::NoEditTriggers); table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); layout->addWidget(table_, 1);
    auto* actions = new QHBoxLayout(); auto* refreshButton = new QPushButton("Refresh history", this); auto* restoreButton = new QPushButton("Restore selected", this); actions->addWidget(refreshButton); actions->addWidget(restoreButton); actions->addStretch(); layout->addLayout(actions);
    connect(refreshButton, &QPushButton::clicked, this, &HistoryPage::refresh);
    connect(restoreButton, &QPushButton::clicked, this, [this] { const int row = table_->currentRow(); if (row >= 0) emit restoreRequested(table_->item(row, 0)->text()); });
    refresh();
}

void HistoryPage::refresh()
{
    std::string error; const auto entries = listCleanupManifests(&error); table_->setRowCount(0);
    for (const auto& entry : entries) { const int row = table_->rowCount(); table_->insertRow(row); table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(entry.operationId))); table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(entry.createdAt))); table_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(cleanupOperationStatusName(entry.status)))); table_->setItem(row, 3, new QTableWidgetItem(QString::number(entry.entries.size()))); table_->setItem(row, 4, new QTableWidgetItem(entry.recoverable ? "Yes" : "No")); }
    if (!error.empty() && table_->rowCount() == 0) QMessageBox::warning(this, "History", QString::fromStdString(error));
}
