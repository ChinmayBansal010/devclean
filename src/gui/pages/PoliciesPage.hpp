#pragma once

#include "core/Config.hpp"

#include <QWidget>

class QComboBox;
class QLineEdit;
class QSpinBox;

class PoliciesPage final : public QWidget
{
    Q_OBJECT
public:
    explicit PoliciesPage(QWidget* parent = nullptr);
    void setConfig(const AppConfig& config);
    AppConfig applyTo(AppConfig config) const;
signals:
    void saved();
private:
    QComboBox* safety_ = nullptr;
    QSpinBox* minimumAge_ = nullptr;
    QSpinBox* retention_ = nullptr;
    QLineEdit* includes_ = nullptr;
    QLineEdit* excludes_ = nullptr;
};
