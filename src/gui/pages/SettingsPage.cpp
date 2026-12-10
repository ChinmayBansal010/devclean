#include "gui/pages/SettingsPage.hpp"

#include "gui/GuiPreferences.hpp"
#include "engine/CleanupManifest.hpp"

#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QSettings>
#include <QVBoxLayout>

SettingsPage::SettingsPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this); layout->addWidget(new QLabel("Application preferences are separate from DevClean cleanup configuration. Changes are applied immediately and never delete data.")); auto* form = new QFormLayout(); theme_ = new QComboBox(this); theme_->addItems({"System", "Light", "Dark"}); theme_->setCurrentText(DevCleanGui::themeName()); workers_ = new QSpinBox(this); workers_->setRange(1, 8); workers_->setValue(std::clamp(DevCleanGui::workerCount(), 1, 8)); form->addRow("Appearance", theme_); form->addRow("Scan workers", workers_); layout->addLayout(form);
    auto* dataPath = new QLabel(QString::fromStdString(cleanupDataDirectory().string()), this); dataPath->setTextInteractionFlags(Qt::TextSelectableByMouse); form->addRow("Data directory", dataPath);
    auto* actions = new QHBoxLayout(); auto* save = new QPushButton("Apply preferences", this); auto* reset = new QPushButton("Reset GUI preferences", this); connect(save, &QPushButton::clicked, this, [this] { DevCleanGui::setThemeName(theme_->currentText()); DevCleanGui::setWorkerCount(workers_->value()); emit preferencesChanged(); }); connect(reset, &QPushButton::clicked, this, [this] { QSettings values("DevClean", "DevClean"); values.clear(); theme_->setCurrentText("System"); workers_->setValue(4); emit preferencesChanged(); }); actions->addWidget(save); actions->addWidget(reset); actions->addStretch(); layout->addLayout(actions); layout->addStretch();
}
