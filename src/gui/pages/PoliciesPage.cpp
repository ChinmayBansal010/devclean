#include "gui/pages/PoliciesPage.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>

namespace {
QString join(const std::vector<std::string>& values) { QStringList result; for (const auto& value : values) result << QString::fromStdString(value); return result.join(", "); }
std::vector<std::string> split(const QString& value) { std::vector<std::string> result; for (const auto& item : value.split(',', Qt::SkipEmptyParts)) result.push_back(item.trimmed().toStdString()); return result; }
}

PoliciesPage::PoliciesPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this); layout->addWidget(new QLabel("These are persisted global policy defaults. They influence recommendations and cleanup planning; saving them never deletes data."));
    auto* form = new QFormLayout(); safety_ = new QComboBox(this); safety_->addItems({"normal", "safe", "review"}); minimumAge_ = new QSpinBox(this); minimumAge_->setRange(0, 3650); minimumAge_->setSuffix(" days"); retention_ = new QSpinBox(this); retention_->setRange(0, 3650); retention_->setSuffix(" days"); includes_ = new QLineEdit(this); includes_->setPlaceholderText("cpp, python, build"); excludes_ = new QLineEdit(this); excludes_->setPlaceholderText("active-cache, important-cache"); form->addRow("Safety level", safety_); form->addRow("Minimum age", minimumAge_); form->addRow("Retention", retention_); form->addRow("Included categories", includes_); form->addRow("Excluded categories", excludes_); layout->addLayout(form);
    auto* save = new QPushButton("Save policy", this); connect(save, &QPushButton::clicked, this, &PoliciesPage::saved); layout->addWidget(save); layout->addStretch();
}

void PoliciesPage::setConfig(const AppConfig& config)
{
    const auto& policy = config.policy.global; safety_->setCurrentText(QString::fromStdString(policy.safetyLevel)); minimumAge_->setValue(static_cast<int>(policy.minimumAgeSeconds / 86400)); retention_->setValue(static_cast<int>(policy.retentionSeconds / 86400)); includes_->setText(join(policy.includes)); excludes_->setText(join(policy.excludes));
}

AppConfig PoliciesPage::applyTo(AppConfig config) const
{
    auto& policy = config.policy.global; policy.safetyLevel = safety_->currentText().toStdString(); policy.minimumAgeSeconds = static_cast<uint64_t>(minimumAge_->value()) * 86400ULL; policy.retentionSeconds = static_cast<uint64_t>(retention_->value()) * 86400ULL; policy.includes = split(includes_->text()); policy.excludes = split(excludes_->text()); return config;
}
