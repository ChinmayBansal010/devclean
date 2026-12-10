#pragma once

#include "core/Config.hpp"
#include "scanner/ScannerEngine.hpp"

#include <QObject>
#include <QString>
#include <future>
#include <vector>

class QTimer;

class ScanTaskController final : public QObject
{
    Q_OBJECT

public:
    struct Result
    {
        std::vector<ScanResult> results;
        ScanMetrics metrics;
    };

    explicit ScanTaskController(QObject* parent = nullptr);
    ~ScanTaskController() override;
    bool start(const AppConfig& config, ScanMode mode, std::vector<std::string> filters, std::size_t workerCount);
    bool running() const;

signals:
    void started();
    void completed(const ScanTaskController::Result& result, ScanMode mode);
    void failed(const QString& message);

private slots:
    void poll();

private:
    QTimer* timer_ = nullptr;
    std::future<Result> task_;
    ScanMode mode_ = ScanMode::full;
};
