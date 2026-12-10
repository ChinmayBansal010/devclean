#include "gui/ScanTaskController.hpp"

#include <QTimer>
#include <chrono>

ScanTaskController::ScanTaskController(QObject* parent) : QObject(parent)
{
    timer_ = new QTimer(this);
    timer_->setInterval(100);
    connect(timer_, &QTimer::timeout, this, &ScanTaskController::poll);
}

ScanTaskController::~ScanTaskController()
{
    if (task_.valid()) task_.wait();
}

bool ScanTaskController::running() const
{
    return task_.valid() && task_.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
}

bool ScanTaskController::start(const AppConfig& config, ScanMode mode, std::vector<std::string> filters, std::size_t workerCount)
{
    if (running()) return false;
    mode_ = mode;
    task_ = std::async(std::launch::async, [config, mode, filters = std::move(filters), workerCount] {
        ScannerEngine scanner;
        auto results = scanner.scan(filters, config, ScanOptions{mode, workerCount});
        return Result{std::move(results), scanner.lastMetrics()};
    });
    emit started();
    timer_->start();
    return true;
}

void ScanTaskController::poll()
{
    if (!task_.valid() || task_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    timer_->stop();
    try { emit completed(task_.get(), mode_); }
    catch (const std::exception& error) { emit failed(QString::fromUtf8(error.what())); }
}
