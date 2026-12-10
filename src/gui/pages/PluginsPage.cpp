#include "gui/pages/PluginsPage.hpp"

#include "core/Config.hpp"
#include "scanner/PluginLoader.hpp"

#include <QFileDialog>
#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <filesystem>
#include <fstream>
#include <cstdlib>

PluginsPage::PluginsPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this); layout->addWidget(new QLabel("Import declarative JSON plugins, inspect their capabilities, and enable or disable them. Plugins cannot delete files directly.")); table_ = new QTableWidget(0, 6, this); table_->setHorizontalHeaderLabels({"ID", "Version", "Safety", "Capabilities", "Caches", "State"}); table_->setSelectionBehavior(QAbstractItemView::SelectRows); table_->setEditTriggers(QAbstractItemView::NoEditTriggers); table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch); layout->addWidget(table_, 1);
    auto* actions = new QHBoxLayout(); auto* add = new QPushButton("Import and validate JSON…", this); auto* enable = new QPushButton("Enable", this); auto* disable = new QPushButton("Disable", this); auto* refreshButton = new QPushButton("Refresh", this); connect(add, &QPushButton::clicked, this, &PluginsPage::importPlugin); connect(enable, &QPushButton::clicked, this, [this] { setSelectedEnabled(true); }); connect(disable, &QPushButton::clicked, this, [this] { setSelectedEnabled(false); }); connect(refreshButton, &QPushButton::clicked, this, &PluginsPage::refresh); actions->addWidget(add); actions->addWidget(enable); actions->addWidget(disable); actions->addWidget(refreshButton); actions->addStretch(); layout->addLayout(actions); refresh();
}

void PluginsPage::refresh()
{
    table_->setRowCount(0); for (const auto& plugin : PluginLoader::getInstance().listPlugins()) { const int row = table_->rowCount(); table_->insertRow(row); table_->setItem(row, 0, new QTableWidgetItem(QString::fromStdString(plugin.id))); table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(plugin.version))); table_->setItem(row, 2, new QTableWidgetItem(QString::fromStdString(plugin.safetyClassification))); QStringList capabilities; for (const auto& value : plugin.capabilities) capabilities << QString::fromStdString(value); table_->setItem(row, 3, new QTableWidgetItem(capabilities.join(", "))); table_->setItem(row, 4, new QTableWidgetItem(QString::number(plugin.cacheCount))); table_->setItem(row, 5, new QTableWidgetItem(plugin.enabled ? "Enabled" : "Disabled")); }
}

void PluginsPage::importPlugin()
{
    const auto source = QFileDialog::getOpenFileName(this, "Import plugin", QString(), "JSON plugin (*.json)"); if (source.isEmpty()) return;
    const auto validation = PluginLoader::getInstance().validatePluginFile(source.toStdString()); if (!validation.valid) { QStringList errors; for (const auto& error : validation.errors) errors << QString::fromStdString(error); QMessageBox::critical(this, "Invalid plugin", errors.join("\n")); return; }
    std::filesystem::path pluginRoot;
#ifdef _WIN32
    if (const char* appData = std::getenv("APPDATA")) pluginRoot = std::filesystem::path(appData) / "devclean" / "plugins";
#else
    if (const char* home = std::getenv("HOME")) pluginRoot = std::filesystem::path(home) / ".config" / "devclean" / "plugins";
#endif
    if (pluginRoot.empty()) { QMessageBox::critical(this, "Plugin import", "The platform plugin directory is unavailable."); return; }
    const auto destination = pluginRoot / std::filesystem::path(source.toStdString()).filename(); std::error_code ec; std::filesystem::create_directories(destination.parent_path(), ec);
    if (std::filesystem::exists(destination, ec) && !ec && QMessageBox::question(this, "Replace plugin?", "A plugin with this filename already exists. Replace it?") != QMessageBox::Yes) return;
    std::filesystem::copy_file(source.toStdString(), destination, std::filesystem::copy_options::overwrite_existing, ec); if (ec) { QMessageBox::critical(this, "Plugin import", QString::fromStdString(ec.message())); return; } QMessageBox::information(this, "Plugin imported", "The plugin was validated and installed. It remains subject to core safety policy."); refresh(); emit configurationChanged();
}

void PluginsPage::setSelectedEnabled(bool enabled)
{
    const int row = table_->currentRow(); if (row < 0) return; std::string error; if (!PluginLoader::getInstance().setPluginEnabled(table_->item(row, 0)->text().toStdString(), enabled, error)) QMessageBox::warning(this, "Plugin", QString::fromStdString(error)); else { refresh(); emit configurationChanged(); }
}
