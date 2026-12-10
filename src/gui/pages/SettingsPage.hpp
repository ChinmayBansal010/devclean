#pragma once

#include <QWidget>

class QComboBox;
class QSpinBox;

class SettingsPage final : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsPage(QWidget* parent = nullptr);
signals:
    void preferencesChanged();
    void configurationRequested();
private:
    QComboBox* theme_ = nullptr;
    QSpinBox* workers_ = nullptr;
};
