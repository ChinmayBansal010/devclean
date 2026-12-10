#pragma once

#include "scanner/ScanResult.hpp"

#include <QWidget>
#include <vector>

class QComboBox;
class QLineEdit;
class QTableWidget;

class StorageExplorerPage final : public QWidget
{
    Q_OBJECT
public:
    explicit StorageExplorerPage(QWidget* parent = nullptr);
    void setResults(const std::vector<ScanResult>& results);
private:
    void inspectSelected();
    void filterFiles(const QString& query);
    QComboBox* caches_ = nullptr;
    QLineEdit* search_ = nullptr;
    QTableWidget* locations_ = nullptr;
    QTableWidget* files_ = nullptr;
    std::vector<ScanResult> results_;
};
