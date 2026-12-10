#include "gui/GrowthChart.hpp"

#include <QColor>
#include <QPainter>
#include <QPen>
#include <QPolygon>
#include <algorithm>

GrowthChart::GrowthChart(QWidget* parent) : QWidget(parent)
{
    setMinimumHeight(190);
    setAccessibleName("Storage growth chart");
}

void GrowthChart::setHistory(const std::vector<CacheTrendPoint>* history)
{
    history_ = history;
    update();
}

void GrowthChart::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().base());
    painter.setPen(palette().text().color());
    painter.drawText(12, 20, "Measured storage history");
    if (history_ == nullptr || history_->empty()) {
        painter.drawText(12, 52, "No historical scans yet.");
        return;
    }

    const auto maxValue = std::max_element(history_->begin(), history_->end(),
        [](const auto& lhs, const auto& rhs) { return lhs.totalBytes < rhs.totalBytes; })->totalBytes;
    const int left = 18;
    const int top = 35;
    const int bottom = height() - 30;
    const int width = std::max(1, this->width() - 36);
    const double sampleDenominator = static_cast<double>(std::max<std::size_t>(1, history_->size() - 1));
    const double valueDenominator = static_cast<double>(std::max<uint64_t>(1, maxValue));
    QPolygon points;
    for (std::size_t index = 0; index < history_->size(); ++index) {
        const auto& point = (*history_)[history_->size() - index - 1];
        const double xRatio = static_cast<double>(index) / sampleDenominator;
        const double yRatio = static_cast<double>(point.totalBytes) / valueDenominator;
        points << QPoint(left + static_cast<int>(xRatio * width), bottom - static_cast<int>(yRatio * (bottom - top)));
    }
    painter.setPen(QPen(QColor("#2d7ff9"), 3));
    painter.drawPolyline(points);
    painter.setPen(palette().text().color());
    painter.drawText(left, height() - 8, QString::fromStdString(history_->front().label));
    painter.drawText(std::max(left, width - 100), height() - 8, QString::fromStdString(history_->back().label));
}
