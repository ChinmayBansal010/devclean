#include "gui/pages/StorageExplorerPage.hpp"

#include "gui/GuiFormat.hpp"
#include "platform/Filesystem.hpp"

#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QUrl>
#include <algorithm>

StorageExplorerPage::StorageExplorerPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this); layout->addWidget(new QLabel("Inspect the real contents of a cache. Overview answers what needs attention; this view answers exactly where the storage is."));
    auto* controls = new QHBoxLayout(); caches_ = new QComboBox(this); search_ = new QLineEdit(this); search_->setPlaceholderText("Filter files and directories…"); auto* inspect = new QPushButton("Inspect selected", this); controls->addWidget(caches_, 1); controls->addWidget(search_, 2); controls->addWidget(inspect); layout->addLayout(controls);
    locations_ = new QTableWidget(0, 4, this); locations_->setHorizontalHeaderLabels({"Cache", "Path", "Bytes", "Files"}); locations_->setSelectionBehavior(QAbstractItemView::SelectRows); locations_->setEditTriggers(QAbstractItemView::NoEditTriggers); locations_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch); layout->addWidget(locations_);
    files_ = new QTableWidget(0, 4, this); files_->setHorizontalHeaderLabels({"Relative path", "Type", "Bytes", "Modified"}); files_->setEditTriggers(QAbstractItemView::NoEditTriggers); files_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch); layout->addWidget(files_, 2);
    auto* actions = new QHBoxLayout(); auto* open = new QPushButton("Open cache location", this); auto* copy = new QPushButton("Copy path", this); actions->addWidget(open); actions->addWidget(copy); actions->addStretch(); layout->addLayout(actions);
    connect(inspect, &QPushButton::clicked, this, &StorageExplorerPage::inspectSelected); connect(caches_, &QComboBox::currentIndexChanged, this, &StorageExplorerPage::inspectSelected); connect(search_, &QLineEdit::textChanged, this, &StorageExplorerPage::filterFiles);
    connect(open, &QPushButton::clicked, this, [this] { const int row = locations_->currentRow(); if (row >= 0) QDesktopServices::openUrl(QUrl::fromLocalFile(locations_->item(row, 1)->text())); }); connect(copy, &QPushButton::clicked, this, [this] { const int row = locations_->currentRow(); if (row >= 0) QApplication::clipboard()->setText(locations_->item(row, 1)->text()); });
}

void StorageExplorerPage::setResults(const std::vector<ScanResult>& results)
{
    results_ = results; caches_->clear(); locations_->setRowCount(0);
    for (const auto& result : results_) if (result.found) { caches_->addItem(QString::fromStdString(result.name)); const int row = locations_->rowCount(); locations_->insertRow(row); locations_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(result.name))); locations_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(result.location.string()))); locations_->setItem(row, 2, new QTableWidgetItem(DevCleanGui::formatBytes(result.bytes))); locations_->setItem(row, 3, new QTableWidgetItem(QString::number(result.files))); }
    if (caches_->count() > 0) inspectSelected();
}

void StorageExplorerPage::inspectSelected()
{
    const int index = caches_->currentIndex(); if (index < 0 || index >= static_cast<int>(results_.size())) return; const auto name = caches_->currentText().toStdString(); const auto it = std::find_if(results_.begin(), results_.end(), [&](const auto& item) { return item.name == name; }); if (it == results_.end()) return;
    const auto summary = Filesystem::inspectDirectory(it->location); files_->setRowCount(0); for (const auto& entry : summary.entries) { const int row = files_->rowCount(); files_->insertRow(row); files_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(entry.relativePath))); files_->setItem(row, 1, new QTableWidgetItem(entry.directory ? "Directory" : "File")); files_->setItem(row, 2, new QTableWidgetItem(DevCleanGui::formatBytes(entry.bytes))); files_->setItem(row, 3, new QTableWidgetItem(QString::number(entry.modifiedTicks))); } filterFiles(search_->text());
}

void StorageExplorerPage::filterFiles(const QString& query)
{
    for (int row = 0; row < files_->rowCount(); ++row) files_->setRowHidden(row, !query.isEmpty() && !files_->item(row, 0)->text().contains(query, Qt::CaseInsensitive));
}
