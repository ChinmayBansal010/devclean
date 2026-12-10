#pragma once

#include "engine/DuplicateDetector.hpp"
#include "scanner/ScanResult.hpp"

#include <QWidget>
#include <vector>

class QTableWidget;

class DuplicatesPage final : public QWidget
{
    Q_OBJECT
public:
    explicit DuplicatesPage(QWidget* parent = nullptr);
    void setResults(const std::vector<ScanResult>& results);
private:
    void scan();
    std::vector<ScanResult> results_;
    QTableWidget* table_ = nullptr;
};
