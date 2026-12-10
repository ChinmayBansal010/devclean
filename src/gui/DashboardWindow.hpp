#pragma once

#include "core/CacheInsights.hpp"
#include "core/CleanupPlanner.hpp"
#include "core/Config.hpp"
#include "scanner/ScannerEngine.hpp"
#include "gui/ScanTaskController.hpp"

#include <QMainWindow>
#include <string>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QStackedWidget;
class QTableWidget;
class QTextEdit;
class QWidget;
class StorageExplorerPage;
class DuplicatesPage;

class DashboardWindow final : public QMainWindow
{
public:
    explicit DashboardWindow(QWidget* parent = nullptr);
    ~DashboardWindow() override;

private:
    void buildShell();
    QWidget* buildOverviewPage(); QWidget* buildScanPage(); QWidget* buildExplorerPage();
    QWidget* buildCleanupPage(); QWidget* buildAnalyticsPage(); QWidget* buildHistoryPage();
    QWidget* buildProfilesPage(); QWidget* buildPoliciesPage(); QWidget* buildPluginsPage();
    QWidget* buildSettingsPage(); QWidget* buildDiagnosticsPage(); QWidget* buildAboutPage();
    QWidget* buildDuplicatesPage();
    void applyPreferences(); void navigateTo(int index); void startScan(ScanMode mode, const std::vector<std::string>& filters = {});
    void acceptScan(ScanTaskController::Result result, ScanMode mode); void updateAllViews(); void updateOverviewTable();
    void updateCacheTable(QTableWidget* table, bool selectable); void showDryRun(); void cleanSelected();
    void showHistoryDetails(); void restoreLatest(); void restoreOperation(const QString& operationId); void applySelectedProfile(); void resetProfile();
    void refreshPlugins(); void toggleSelectedPlugin(bool enabled); void chooseCustomScanRoot(); void exportCsv();
    void showCommandPalette(); void showAbout();

    AppConfig config_; std::vector<ScanResult> results_; CacheInsights insights_; CleanupPlan plan_; ScanMetrics metrics_;
    ScanTaskController* taskController_ = nullptr; ScanMode activeScanMode_ = ScanMode::full; std::vector<std::string> activeFilters_;
    int selectedProfileIndex_ = -1;
    QListWidget* sidebar_ = nullptr; QStackedWidget* pages_ = nullptr; QLineEdit* globalSearch_ = nullptr;
    QLabel* healthLabel_ = nullptr; QLabel* usageLabel_ = nullptr; QLabel* reclaimLabel_ = nullptr; QLabel* activityLabel_ = nullptr;
    QProgressBar* scanProgress_ = nullptr; QTableWidget* overviewTable_ = nullptr; QTableWidget* explorerTable_ = nullptr;
    QTableWidget* cleanupTable_ = nullptr; QTextEdit* insightsText_ = nullptr; QTextEdit* historyText_ = nullptr;
    QTextEdit* diagnosticsText_ = nullptr; QWidget* growthChart_ = nullptr;
    StorageExplorerPage* explorerPage_ = nullptr; DuplicatesPage* duplicatesPage_ = nullptr;
};
