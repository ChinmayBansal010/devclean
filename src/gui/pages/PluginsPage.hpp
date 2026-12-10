#pragma once

#include <QWidget>

class QTableWidget;

class PluginsPage final : public QWidget
{
    Q_OBJECT
public:
    explicit PluginsPage(QWidget* parent = nullptr);
    void refresh();
signals:
    void configurationChanged();
private:
    void importPlugin();
    void setSelectedEnabled(bool enabled);
    QTableWidget* table_ = nullptr;
};
