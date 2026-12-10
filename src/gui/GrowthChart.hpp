#pragma once

#include "core/CacheInsights.hpp"

#include <QWidget>

class QPaintEvent;

class GrowthChart final : public QWidget
{
public:
    explicit GrowthChart(QWidget* parent = nullptr);
    void setHistory(const std::vector<CacheTrendPoint>* history);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    const std::vector<CacheTrendPoint>* history_ = nullptr;
};
