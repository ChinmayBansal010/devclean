#include "gui/DashboardWindow.hpp"

#include "cleaner/CleanEngine.hpp"
#include "core/DeveloperProfiles.hpp"
#include "engine/CleanupManifest.hpp"
#include "gui/GuiFormat.hpp"
#include "gui/GrowthChart.hpp"
#include "gui/GuiPreferences.hpp"
#include "gui/pages/AboutPage.hpp"
#include "gui/pages/CleanupPage.hpp"
#include "gui/pages/HistoryPage.hpp"
#include "gui/pages/PluginsPage.hpp"
#include "gui/pages/PoliciesPage.hpp"
#include "gui/pages/SettingsPage.hpp"
#include "gui/pages/StorageExplorerPage.hpp"
#include "gui/pages/DuplicatesPage.hpp"
#include "platform/Filesystem.hpp"
#include "scanner/PluginLoader.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QColor>
#include <QFrame>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QKeySequence>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QCheckBox>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <numeric>

namespace {
QString bytes(uint64_t value) { return DevCleanGui::formatBytes(value); }
QPushButton* button(const QString& text, QWidget* parent) { auto* value = new QPushButton(text, parent); value->setAutoDefault(false); return value; }

class LegacyGrowthChart final : public QWidget
{
public:
    explicit LegacyGrowthChart(QWidget* parent = nullptr) : QWidget(parent) { setMinimumHeight(190); setAccessibleName("Storage growth chart"); }
    void setHistory(const std::vector<CacheTrendPoint>* history) { history_ = history; update(); }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this); painter.fillRect(rect(), palette().base()); painter.setPen(palette().text().color());
        painter.drawText(12, 20, "Measured storage history");
        if (history_ == nullptr || history_->empty()) { painter.drawText(12, 52, "No historical scans yet."); return; }
        const auto maxValue = std::max_element(history_->begin(), history_->end(), [](const auto& lhs, const auto& rhs) { return lhs.totalBytes < rhs.totalBytes; })->totalBytes;
        const int left = 18, top = 35, bottom = height() - 30, width = std::max(1, this->width() - 36);
        QPolygon points;
        for (std::size_t i = 0; i < history_->size(); ++i) {
            const auto& point = (*history_)[history_->size() - i - 1];
            const double xRatio = static_cast<double>(i) / static_cast<double>(std::max<std::size_t>(1, history_->size() - 1));
            const double yRatio = static_cast<double>(point.totalBytes) / static_cast<double>(std::max<uint64_t>(1, maxValue));
            points << QPoint(left + static_cast<int>(xRatio * width), bottom - static_cast<int>(yRatio * (bottom - top)));
        }
        painter.setPen(QPen(QColor("#2d7ff9"), 3)); painter.drawPolyline(points);
        painter.setPen(palette().text().color()); painter.drawText(left, height() - 8, QString::fromStdString(history_->front().label));
        painter.drawText(std::max(left, width - 100), height() - 8, QString::fromStdString(history_->back().label));
    }
private: const std::vector<CacheTrendPoint>* history_ = nullptr;
};

QString summaryText(const CacheInsights& insights)
{
    QString text = "Priority recommendations\n";
    if (insights.recommendations.empty()) text += "  None currently measured.\n";
    for (const auto& item : insights.recommendations)
        text += QString("  • %1 — %2 (%3)\n    %4\n    Policy: %5\n").arg(QString::fromStdString(item.name), QString::fromStdString(item.reason), bytes(item.bytes), QString::fromStdString(item.action), QString::fromStdString(item.policyRule));
    text += "\nStorage anomalies\n";
    if (insights.anomalies.empty()) text += "  None currently measured.\n";
    for (const auto& item : insights.anomalies) text += QString("  • %1 — %2 (%3 severity)\n").arg(QString::fromStdString(item.name), QString::fromStdString(item.reason), QString::fromStdString(item.severity));
    return text;
}
}

DashboardWindow::DashboardWindow(QWidget* parent) : QMainWindow(parent), config_(ConfigLoader::load())
{
    setWindowTitle("DevClean Dashboard"); setMinimumSize(1080, 700); resize(1280, 820);
    buildShell(); applyPreferences();
    taskController_ = new ScanTaskController(this);
    connect(taskController_, &ScanTaskController::started, this, [this] { activityLabel_->setText("Activity: scanning…"); if (scanProgress_ != nullptr) scanProgress_->setVisible(true); });
    connect(taskController_, &ScanTaskController::completed, this, [this](const ScanTaskController::Result& result, ScanMode mode) { acceptScan(result, mode); if (scanProgress_ != nullptr) scanProgress_->setVisible(false); });
    connect(taskController_, &ScanTaskController::failed, this, [this](const QString& message) { activityLabel_->setText("Activity: scan failed — " + message); if (scanProgress_ != nullptr) scanProgress_->setVisible(false); });
    startScan(ScanMode::incremental);
}

DashboardWindow::~DashboardWindow()
{
    DevCleanGui::saveWindow(this);
}

void DashboardWindow::buildShell()
{
    auto* central = new QWidget(this); auto* root = new QVBoxLayout(central); root->setContentsMargins(0, 0, 0, 0);
    auto* toolbar = new QToolBar(central); toolbar->setMovable(false); toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    auto* paletteButton = button("Command palette (Ctrl+K)", central); connect(paletteButton, &QPushButton::clicked, this, &DashboardWindow::showCommandPalette); toolbar->addWidget(paletteButton);
    auto* scanNow = button("Scan now", central); connect(scanNow, &QPushButton::clicked, this, [this] { startScan(ScanMode::incremental); }); toolbar->addWidget(scanNow);
    auto* cleanNow = button("Clean", central); connect(cleanNow, &QPushButton::clicked, this, [this] { sidebar_->setCurrentRow(2); }); toolbar->addWidget(cleanNow);
    auto* historyNow = button("History", central); connect(historyNow, &QPushButton::clicked, this, [this] { sidebar_->setCurrentRow(4); }); toolbar->addWidget(historyNow);
    globalSearch_ = new QLineEdit(central); globalSearch_->setPlaceholderText("Search cache locations, pages, or actions…"); globalSearch_->setClearButtonEnabled(true); toolbar->addWidget(globalSearch_);
    auto* about = button("About", central); connect(about, &QPushButton::clicked, this, &DashboardWindow::showAbout); toolbar->addWidget(about); root->addWidget(toolbar);
    auto* body = new QHBoxLayout(); body->setContentsMargins(0, 0, 0, 0); sidebar_ = new QListWidget(central); sidebar_->setObjectName("sidebar"); sidebar_->setMaximumWidth(215);
    const QStringList names = {"Overview", "Storage Explorer", "Cleanup", "Analytics", "History", "Profiles", "Policies", "Plugins", "Settings", "Duplicates"}; sidebar_->addItems(names);
    pages_ = new QStackedWidget(central); const std::vector<QWidget*(DashboardWindow::*)()> builders = {&DashboardWindow::buildOverviewPage, &DashboardWindow::buildExplorerPage, &DashboardWindow::buildCleanupPage, &DashboardWindow::buildAnalyticsPage, &DashboardWindow::buildHistoryPage, &DashboardWindow::buildProfilesPage, &DashboardWindow::buildPoliciesPage, &DashboardWindow::buildPluginsPage, &DashboardWindow::buildSettingsPage, &DashboardWindow::buildDuplicatesPage};
    for (const auto builder : builders) pages_->addWidget((this->*builder)());
    connect(sidebar_, &QListWidget::currentRowChanged, this, &DashboardWindow::navigateTo); sidebar_->setCurrentRow(0); body->addWidget(sidebar_); body->addWidget(pages_, 1); root->addLayout(body, 1); setCentralWidget(central);
    auto* refreshShortcut = new QShortcut(QKeySequence("Ctrl+K"), this); connect(refreshShortcut, &QShortcut::activated, this, &DashboardWindow::showCommandPalette);
    connect(globalSearch_, &QLineEdit::returnPressed, this, [this] { sidebar_->setCurrentRow(2); });
}

QWidget* DashboardWindow::buildOverviewPage()
{
    auto* page = new QWidget(); auto* layout = new QVBoxLayout(page); auto* title = new QLabel("Overview"); title->setStyleSheet("font-size: 24px; font-weight: 700;"); layout->addWidget(title); auto* subtitle = new QLabel("Understand what changed, decide what matters, and act without hunting through screens."); subtitle->setStyleSheet("color: #6b7280;"); layout->addWidget(subtitle); auto* cards = new QHBoxLayout();
    healthLabel_ = new QLabel("Health: —"); usageLabel_ = new QLabel("Usage: —"); reclaimLabel_ = new QLabel("Reclaimable: —"); activityLabel_ = new QLabel("Activity: waiting");
    for (auto* label : {healthLabel_, usageLabel_, reclaimLabel_, activityLabel_}) { label->setFrameStyle(QFrame::StyledPanel | QFrame::Raised); label->setMargin(12); cards->addWidget(label); } layout->addLayout(cards);
    auto* quickActions = new QHBoxLayout(); auto* full = button("Full scan", page); auto* incremental = button("Incremental scan", page); auto* noCache = button("No-cache scan", page); auto* clean = button("Review cleanup", page); auto* explorer = button("Explore storage", page); connect(full, &QPushButton::clicked, this, [this] { startScan(ScanMode::full); }); connect(incremental, &QPushButton::clicked, this, [this] { startScan(ScanMode::incremental); }); connect(noCache, &QPushButton::clicked, this, [this] { startScan(ScanMode::noCache); }); connect(clean, &QPushButton::clicked, this, [this] { sidebar_->setCurrentRow(2); }); connect(explorer, &QPushButton::clicked, this, [this] { sidebar_->setCurrentRow(1); }); quickActions->addWidget(full); quickActions->addWidget(incremental); quickActions->addWidget(noCache); quickActions->addWidget(clean); quickActions->addWidget(explorer); quickActions->addStretch(); layout->addLayout(quickActions);
    scanProgress_ = new QProgressBar(page); scanProgress_->setRange(0, 0); scanProgress_->setVisible(false); layout->addWidget(scanProgress_);
    overviewTable_ = new QTableWidget(0, 5); overviewTable_->setHorizontalHeaderLabels({"Largest contributor", "Ecosystem", "Usage", "Growth", "Why it matters"}); overviewTable_->setEditTriggers(QAbstractItemView::NoEditTriggers); overviewTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch); layout->addWidget(overviewTable_, 2);
    insightsText_ = new QTextEdit(); insightsText_->setReadOnly(true); layout->addWidget(insightsText_, 1); return page;
}

QWidget* DashboardWindow::buildScanPage()
{
    auto* page = new QWidget(); auto* layout = new QVBoxLayout(page); layout->addWidget(new QLabel("Choose a scan mode. Scans run in a worker thread and can be cancelled without blocking the interface."));
    auto* actions = new QHBoxLayout(); auto* full = button("Full scan", page); auto* incremental = button("Incremental scan", page); auto* noCache = button("No-cache scan", page); auto* custom = button("Choose directory…", page);
    connect(full, &QPushButton::clicked, this, [this] { startScan(ScanMode::full); }); connect(incremental, &QPushButton::clicked, this, [this] { startScan(ScanMode::incremental); }); connect(noCache, &QPushButton::clicked, this, [this] { startScan(ScanMode::noCache); }); connect(custom, &QPushButton::clicked, this, &DashboardWindow::chooseCustomScanRoot); for (auto* item : {full, incremental, noCache, custom}) actions->addWidget(item); actions->addStretch(); layout->addLayout(actions);
    scanProgress_ = new QProgressBar(page); scanProgress_->setRange(0, 0); scanProgress_->setVisible(false); layout->addWidget(scanProgress_); auto* note = new QLabel("Presets: Full Developer Environment, Incremental Developer Environment, No-cache diagnostic. Results and metrics are shared with the other views.", page); note->setWordWrap(true); layout->addWidget(note); layout->addStretch(); return page;
}

QWidget* DashboardWindow::buildExplorerPage()
{
    explorerPage_ = new StorageExplorerPage(); return explorerPage_;
}

QWidget* DashboardWindow::buildCleanupPage()
{
    auto* page = new CleanupPage(); cleanupTable_ = page->table(); connect(page, &CleanupPage::dryRunRequested, this, &DashboardWindow::showDryRun); connect(page, &CleanupPage::executeRequested, this, &DashboardWindow::cleanSelected); connect(page, &CleanupPage::restoreRequested, this, &DashboardWindow::restoreLatest); return page;
}

QWidget* DashboardWindow::buildAnalyticsPage() { auto* page = new QWidget(); auto* layout = new QVBoxLayout(page); growthChart_ = new GrowthChart(page); layout->addWidget(growthChart_); auto* text = new QTextEdit(page); text->setReadOnly(true); text->setPlainText("Analytics use measured scan history. Forecasts and anomalies are labeled by the core engine when data is insufficient or estimated."); layout->addWidget(text); diagnosticsText_ = new QTextEdit(page); diagnosticsText_->setReadOnly(true); diagnosticsText_->setPlaceholderText("Scan diagnostics will appear after the first scan."); layout->addWidget(diagnosticsText_); return page; }
QWidget* DashboardWindow::buildHistoryPage() { auto* page = new HistoryPage(); connect(page, &HistoryPage::restoreRequested, this, &DashboardWindow::restoreOperation); return page; }

QWidget* DashboardWindow::buildProfilesPage()
{
    auto* page = new QWidget(); auto* layout = new QVBoxLayout(page); auto* combo = new QComboBox(page); for (const auto& profile : builtInDeveloperProfiles()) combo->addItem(QString::fromStdString(profile.name), QString::fromStdString(profile.description)); selectedProfileIndex_ = combo->findText(QString::fromStdString(config_.activeProfile)); layout->addWidget(new QLabel("Built-in profiles are conservative and applying one only changes configuration.")); layout->addWidget(combo);
    auto* description = new QLabel(page); description->setWordWrap(true); layout->addWidget(description); auto update = [combo, description] { description->setText(combo->currentData().toString()); }; connect(combo, &QComboBox::currentIndexChanged, this, [update] { update(); }); update();
    auto* actions = new QHBoxLayout(); auto* apply = button("Apply profile", page); auto* reset = button("Reset profile", page); connect(apply, &QPushButton::clicked, this, [this, combo] { selectedProfileIndex_ = combo->currentIndex(); applySelectedProfile(); }); connect(reset, &QPushButton::clicked, this, &DashboardWindow::resetProfile); actions->addWidget(apply); actions->addWidget(reset); actions->addStretch(); layout->addLayout(actions); layout->addStretch(); return page;
}

QWidget* DashboardWindow::buildPoliciesPage() { auto* page = new PoliciesPage(); connect(page, &PoliciesPage::saved, this, [this, page] { config_ = page->applyTo(config_); ConfigLoader::save(config_); QMessageBox::information(this, "Policy", "Policy saved. No files were deleted."); startScan(ScanMode::incremental); }); page->setConfig(config_); return page; }

QWidget* DashboardWindow::buildPluginsPage()
{
    auto* page = new PluginsPage(); connect(page, &PluginsPage::configurationChanged, this, [this] { config_ = ConfigLoader::load(); startScan(ScanMode::incremental); }); return page;
}

QWidget* DashboardWindow::buildSettingsPage()
{
    auto* page = new SettingsPage(); connect(page, &SettingsPage::preferencesChanged, this, [this] { applyPreferences(); }); return page;
}

QWidget* DashboardWindow::buildDiagnosticsPage() { auto* page = new QWidget(); auto* layout = new QVBoxLayout(page); diagnosticsText_ = new QTextEdit(page); diagnosticsText_->setReadOnly(true); layout->addWidget(diagnosticsText_); return page; }
QWidget* DashboardWindow::buildAboutPage() { return new AboutPage(); }
QWidget* DashboardWindow::buildDuplicatesPage() { duplicatesPage_ = new DuplicatesPage(); return duplicatesPage_; }

void DashboardWindow::applyPreferences()
{
    DevCleanGui::restoreWindow(this);
    DevCleanGui::applyTheme(qApp);
}

void DashboardWindow::navigateTo(int index) { if (pages_ != nullptr && index >= 0) pages_->setCurrentIndex(index); }

void DashboardWindow::startScan(ScanMode mode, const std::vector<std::string>& filters)
{
    activeScanMode_ = mode; activeFilters_ = filters; config_ = ConfigLoader::load();
    taskController_->start(config_, mode, filters, static_cast<std::size_t>(DevCleanGui::workerCount()));
}

void DashboardWindow::acceptScan(ScanTaskController::Result result, ScanMode mode)
{
    results_ = std::move(result.results); metrics_ = result.metrics; ScanHistory::getInstance().recordScan(results_); insights_ = buildCacheInsights(results_, ScanHistory::getInstance().getHistory(6), config_); plan_ = buildCleanupPlan(results_, 0, false, config_); activityLabel_->setText(QString("Activity: %1 scan complete in %2 ms").arg(mode == ScanMode::full ? "Full" : mode == ScanMode::incremental ? "Incremental" : "No-cache").arg(metrics_.durationMilliseconds)); updateAllViews();
}

void DashboardWindow::updateCacheTable(QTableWidget* table, bool selectable)
{
    if (table == nullptr)
        return;
    table->setSortingEnabled(false); table->setRowCount(0); auto ordered = results_; std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.bytes != b.bytes ? a.bytes > b.bytes : a.name < b.name; }); const auto query = globalSearch_ == nullptr ? QString{} : globalSearch_->text().trimmed();
    for (const auto& result : ordered) { if (!result.found || (!query.isEmpty() && !QString::fromStdString(result.name + " " + result.location.string()).contains(query, Qt::CaseInsensitive))) continue; const int row = table->rowCount(); table->insertRow(row); if (selectable) { auto* tableItem = new QTableWidgetItem(); tableItem->setCheckState(Qt::Unchecked); tableItem->setData(Qt::UserRole, QString::fromStdString(result.name)); tableItem->setData(Qt::UserRole + 1, QString::fromStdString(result.location.string())); table->setItem(row, 0, tableItem); table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(result.name))); table->setItem(row, 2, new QTableWidgetItem(bytes(result.bytes))); table->setItem(row, 3, new QTableWidgetItem(QString::fromStdString(result.error.empty() ? "selected cache target" : result.error))); const auto policy = std::find_if(plan_.items.begin(), plan_.items.end(), [&](const auto& policyItem) { return policyItem.name == result.name && policyItem.originalPath == result.location; }); table->setItem(row, 4, new QTableWidgetItem(policy == plan_.items.end() ? "Excluded" : (policy->safe ? "Safe" : "Review required"))); } else { table->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(result.name))); table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(result.category))); table->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(result.location.string()))); table->setItem(row, 3, new QTableWidgetItem(bytes(result.bytes))); table->setItem(row, 4, new QTableWidgetItem(QString::number(result.files))); table->setItem(row, 5, new QTableWidgetItem(QString::fromStdString(result.modified == std::filesystem::file_time_type{} ? "unknown" : "measured"))); table->setItem(row, 6, new QTableWidgetItem(Filesystem::isProtectedPath(result.location) ? "Protected" : "Review policy")); } }
}

void DashboardWindow::updateOverviewTable()
{
    overviewTable_->setRowCount(0);
    auto ordered = results_;
    std::stable_sort(ordered.begin(), ordered.end(), [](const auto& lhs, const auto& rhs) { return lhs.bytes != rhs.bytes ? lhs.bytes > rhs.bytes : lhs.name < rhs.name; });
    const auto limit = std::min<std::size_t>(ordered.size(), 8);
    for (std::size_t index = 0; index < limit; ++index) {
        const auto& result = ordered[index]; if (!result.found) continue;
        const int row = overviewTable_->rowCount(); overviewTable_->insertRow(row);
        overviewTable_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(result.name)));
        overviewTable_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(result.category)));
        overviewTable_->setItem(row, 2, new QTableWidgetItem(bytes(result.bytes)));
        const auto growth = result.growthBytes >= 0 ? "+" + bytes(static_cast<uint64_t>(result.growthBytes)) : "-" + bytes(static_cast<uint64_t>(-result.growthBytes));
        overviewTable_->setItem(row, 3, new QTableWidgetItem(growth));
        const auto recommendation = std::find_if(insights_.recommendations.begin(), insights_.recommendations.end(), [&](const auto& item) { return item.name == result.name; });
        overviewTable_->setItem(row, 4, new QTableWidgetItem(recommendation == insights_.recommendations.end() ? "Measured contributor" : QString::fromStdString(recommendation->action + ": " + recommendation->reason)));
    }
}

void DashboardWindow::updateAllViews()
{
    healthLabel_->setText(QString("Health: %1/100 (%2)").arg(insights_.health.score).arg(QString::fromStdString(insights_.health.label))); usageLabel_->setText("Usage: " + bytes(insights_.totalBytes)); reclaimLabel_->setText("Reclaimable: " + bytes(plan_.plannedBytes)); updateOverviewTable(); if (explorerPage_ != nullptr) explorerPage_->setResults(results_); if (duplicatesPage_ != nullptr) duplicatesPage_->setResults(results_); if (auto* cleanupPage = findChild<CleanupPage*>()) cleanupPage->setPlan(plan_); insightsText_->setPlainText(summaryText(insights_)); static_cast<GrowthChart*>(growthChart_)->setHistory(&insights_.history);
    diagnosticsText_->setPlainText(QString("Last scan metrics\n\nDuration: %1 ms\nFiles visited: %2\nDirectories visited: %3\nBytes inspected: %4\nFilesystem errors: %5\nWorkers: %6\nMetadata hits/misses: %7/%8\nAdded/modified/deleted/renamed: %9/%10/%11/%12").arg(metrics_.durationMilliseconds).arg(metrics_.filesVisited).arg(metrics_.directoriesVisited).arg(bytes(metrics_.bytesInspected)).arg(metrics_.filesystemErrors).arg(metrics_.workerCount).arg(metrics_.metadataHits).arg(metrics_.metadataMisses).arg(metrics_.addedEntries).arg(metrics_.modifiedEntries).arg(metrics_.deletedEntries).arg(metrics_.renamedEntries));
    if (auto* policyDetails = findChild<QTextEdit*>("policyDetails"))
        policyDetails->setPlainText(QString("Active profile: %1\nGlobal cache exclusions: %2\nPolicy candidates: %3\nDefault safety: %4\n\nAll decisions are evaluated by the shared policy engine and final filesystem safety checks.")
            .arg(config_.activeProfile.empty() ? "none" : QString::fromStdString(config_.activeProfile))
            .arg(config_.ignoredCaches.size()).arg(plan_.items.size()).arg(QString::fromStdString(config_.policy.global.safetyLevel)));
}

void DashboardWindow::showDryRun() { QMessageBox::information(this, "Dry-run cleanup preview", QString("%1 candidate(s)\nEstimated reclaimable storage: %2\n\nNo filesystem contents were changed.").arg(plan_.items.size()).arg(bytes(plan_.plannedBytes))); }

void DashboardWindow::cleanSelected()
{
    std::vector<CleanupPlanItem> selected; for (int row = 0; row < cleanupTable_->rowCount(); ++row) if (cleanupTable_->item(row, 0)->checkState() == Qt::Checked) { const auto name = cleanupTable_->item(row, 0)->data(Qt::UserRole).toString().toStdString(); const auto path = cleanupTable_->item(row, 0)->data(Qt::UserRole + 1).toString().toStdString(); const auto it = std::find_if(plan_.items.begin(), plan_.items.end(), [&](const auto& item) { return item.name == name && item.originalPath.string() == path; }); if (it != plan_.items.end()) selected.push_back(*it); }
    if (selected.empty()) { QMessageBox::information(this, "Cleanup", "Select one or more eligible caches first."); return; }
    const auto total = std::accumulate(selected.begin(), selected.end(), uint64_t{0}, [](uint64_t sum, const auto& item) { return sum + item.bytes; }); if (QMessageBox::question(this, "Confirm quarantine", QString("Move %1 cache(s) to quarantine and reclaim about %2?").arg(selected.size()).arg(bytes(total))) != QMessageBox::Yes) return;
    CleanupManifest manifest; manifest.operationId = createCleanupOperationId(); manifest.createdAt = cleanupTimestamp(); manifest.status = CleanupOperationStatus::planned; for (const auto& item : selected) { CleanupManifestEntry entry; entry.cache = item.name; entry.originalPath = item.originalPath.string(); entry.bytes = item.bytes; entry.files = item.files; entry.reason = item.reason; entry.safetyPolicy = item.safetyPolicy; entry.warnings = item.warnings; entry.executionEligible = item.executionEligible; entry.confirmationRequired = true; manifest.entries.push_back(std::move(entry)); }
    std::string error; if (!saveCleanupManifest(manifest, &error)) { QMessageBox::critical(this, "Cleanup", QString::fromStdString(error)); return; } manifest.status = CleanupOperationStatus::inProgress; saveCleanupManifest(manifest, nullptr); CleanEngine cleaner; uint64_t reclaimed = 0; for (const auto& item : selected) { const auto value = cleaner.quarantineDirectory(item.originalPath, item.name, manifest); reclaimed += value.bytesRemoved; if (!value.success) manifest.error = value.error; saveCleanupManifest(manifest, nullptr); }
    manifest.status = manifest.error.empty() ? CleanupOperationStatus::completed : CleanupOperationStatus::partiallyCompleted; manifest.recoverable = std::any_of(manifest.entries.begin(), manifest.entries.end(), [](const auto& item) { return item.recoverable; }); saveCleanupManifest(manifest, nullptr); QMessageBox::information(this, "Cleanup complete", QString("Operation %1\nReclaimed %2\nStatus: %3").arg(QString::fromStdString(manifest.operationId), bytes(reclaimed), QString::fromStdString(cleanupOperationStatusName(manifest.status)))); startScan(ScanMode::incremental);
}

void DashboardWindow::showHistoryDetails() { std::string error; const auto history = listCleanupManifests(&error); QString text = error.empty() ? "Cleanup operations\n\n" : QString::fromStdString(error); for (const auto& item : history) text += QString::fromStdString(item.operationId + " — " + cleanupOperationStatusName(item.status) + (item.recoverable ? " (recoverable)" : "") + "\n"); historyText_->setPlainText(text); }
void DashboardWindow::restoreLatest() { std::string error; const auto history = listCleanupManifests(&error); const auto it = std::find_if(history.begin(), history.end(), [](const auto& item) { return item.recoverable; }); if (it == history.end()) { QMessageBox::information(this, "Restore", "No recoverable cleanup operation is available."); return; } restoreOperation(QString::fromStdString(it->operationId)); }
void DashboardWindow::restoreOperation(const QString& operationId) { CleanupManifest manifest; std::string error; if (!loadCleanupManifest(operationId.toStdString(), manifest, &error)) { QMessageBox::warning(this, "Restore", QString::fromStdString(error)); return; } if (QMessageBox::question(this, "Confirm restore", QString("Restore operation %1? Existing data will not be overwritten.").arg(operationId)) != QMessageBox::Yes) return; if (!restoreCleanupManifest(manifest, false, &error)) QMessageBox::warning(this, "Restore", QString::fromStdString(error.empty() ? "Restore was incomplete." : error)); else QMessageBox::information(this, "Restore", "Cleanup operation restored."); startScan(ScanMode::incremental); }
void DashboardWindow::applySelectedProfile() { if (selectedProfileIndex_ < 0 || selectedProfileIndex_ >= static_cast<int>(builtInDeveloperProfiles().size())) return; config_.activeProfile = builtInDeveloperProfiles()[static_cast<std::size_t>(selectedProfileIndex_)].name; ConfigLoader::save(config_); QMessageBox::information(this, "Profile", "Profile applied. No files were deleted."); startScan(ScanMode::incremental); }
void DashboardWindow::resetProfile() { config_.activeProfile.clear(); ConfigLoader::save(config_); QMessageBox::information(this, "Profile", "Profile reset. No files were deleted."); startScan(ScanMode::incremental); }
void DashboardWindow::refreshPlugins() { auto* table = findChild<QTableWidget*>("pluginTable"); if (table == nullptr) return; table->setRowCount(0); for (const auto& plugin : PluginLoader::getInstance().listPlugins()) { const int row = table->rowCount(); table->insertRow(row); table->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(plugin.id))); table->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(plugin.version))); table->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(plugin.safetyClassification))); table->setItem(row, 3, new QTableWidgetItem(QString::number(plugin.cacheCount))); table->setItem(row, 4, new QTableWidgetItem(QString::fromStdString(plugin.filePath.string()))); } }
void DashboardWindow::toggleSelectedPlugin(bool enabled) { auto* table = findChild<QTableWidget*>("pluginTable"); if (table == nullptr || table->currentRow() < 0) return; const auto id = table->item(table->currentRow(), 0)->text().toStdString(); std::string error; if (!PluginLoader::getInstance().setPluginEnabled(id, enabled, error)) QMessageBox::warning(this, "Plugin", QString::fromStdString(error)); else { QMessageBox::information(this, "Plugin", enabled ? "Plugin enabled." : "Plugin disabled."); refreshPlugins(); startScan(ScanMode::incremental); } }
void DashboardWindow::chooseCustomScanRoot() { const auto directory = QFileDialog::getExistingDirectory(this, "Choose scan directory"); if (directory.isEmpty()) return; CacheDefinition cache; cache.name = "gui-custom"; cache.category = "custom"; cache.description = "User-selected GUI scan root"; cache.enabled = true; cache.linuxPath = directory.toStdString(); cache.windowsPath = directory.toStdString(); cache.cachePaths = {directory.toStdString()}; config_.customCaches.erase(std::remove_if(config_.customCaches.begin(), config_.customCaches.end(), [](const auto& value) { return value.name == "gui-custom"; }), config_.customCaches.end()); config_.customCaches.push_back(std::move(cache)); startScan(ScanMode::full, {"gui-custom"}); }
void DashboardWindow::exportCsv() { const auto path = QFileDialog::getSaveFileName(this, "Export scan report", QString(), "CSV files (*.csv)"); if (path.isEmpty()) return; std::ofstream output(path.toStdString()); output << "name,category,path,bytes,files,found\n"; for (const auto& item : results_) output << '"' << item.name << "\",\"" << item.category << "\",\"" << item.location.string() << "\"," << item.bytes << ',' << item.files << ',' << (item.found ? "true" : "false") << '\n'; }
void DashboardWindow::showCommandPalette() { const QStringList commands = {"Overview", "Storage Explorer", "Cleanup", "Analytics", "History", "Profiles", "Policies", "Plugins", "Settings", "Duplicates", "Full scan", "Incremental scan", "No-cache scan", "Dry-run cleanup", "About & Legal"}; bool ok = false; const auto selected = QInputDialog::getItem(this, "Command palette", "Command", commands, 0, false, &ok); if (!ok) return; const int page = sidebar_->findItems(selected, Qt::MatchExactly).empty() ? -1 : sidebar_->row(sidebar_->findItems(selected, Qt::MatchExactly).front()); if (page >= 0) sidebar_->setCurrentRow(page); else if (selected == "Full scan") startScan(ScanMode::full); else if (selected == "Incremental scan") startScan(ScanMode::incremental); else if (selected == "No-cache scan") startScan(ScanMode::noCache); else if (selected == "Dry-run cleanup") showDryRun(); else if (selected == "About & Legal") showAbout(); }
void DashboardWindow::showAbout() { QMessageBox::about(this, "About DevClean", "DevClean Dashboard\n\nA Qt frontend for the shared DevClean scanning, analysis, policy and recovery engine. The CLI remains fully independent."); }
