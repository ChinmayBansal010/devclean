#include "gui/pages/DuplicatesPage.hpp"

#include "gui/GuiFormat.hpp"

#include <QAbstractItemView>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

DuplicatesPage::DuplicatesPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this); layout->addWidget(new QLabel("Duplicate detection is read-only. Candidates are grouped using the core streaming detector and are never deleted automatically.")); auto* scanButton = new QPushButton("Find duplicate candidates", this); connect(scanButton, &QPushButton::clicked, this, &DuplicatesPage::scan); layout->addWidget(scanButton); table_ = new QTableWidget(0, 5, this); table_->setHorizontalHeaderLabels({"Size", "Files", "Reclaimable", "Hash", "Paths"}); table_->setEditTriggers(QAbstractItemView::NoEditTriggers); table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch); layout->addWidget(table_);
}

void DuplicatesPage::setResults(const std::vector<ScanResult>& results) { results_ = results; }

void DuplicatesPage::scan()
{
    std::vector<std::filesystem::path> roots; for (const auto& result : results_) if (result.found) roots.push_back(result.location); const auto report = findDuplicateCandidates(roots, DuplicateScanOptions{}); table_->setRowCount(0); for (const auto& group : report.groups) { const int row = table_->rowCount(); table_->insertRow(row); table_->setItem(row, 0, new QTableWidgetItem(DevCleanGui::formatBytes(group.size))); table_->setItem(row, 1, new QTableWidgetItem(QString::number(group.files.size()))); table_->setItem(row, 2, new QTableWidgetItem(DevCleanGui::formatBytes(group.reclaimableBytes))); table_->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(group.hash))); QStringList paths; for (const auto& path : group.files) paths << QString::fromStdString(path.string()); table_->setItem(row, 4, new QTableWidgetItem(paths.join("\n"))); }
}
