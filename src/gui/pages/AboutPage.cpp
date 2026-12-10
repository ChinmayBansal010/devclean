#include "gui/pages/AboutPage.hpp"

#include <QLabel>
#include <QVBoxLayout>

AboutPage::AboutPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this); auto* title = new QLabel("DevClean"); title->setStyleSheet("font-size: 28px; font-weight: 700;"); layout->addWidget(title); auto* text = new QLabel("Developer storage intelligence and safe cleanup.\n\nDevClean is open-source software distributed under the MIT License.\n\nSafety promise: opening this application never deletes files. Cleanup requires explicit target selection and confirmation. Quarantine and manifests provide recovery for supported operations.\n\nTerms of use\nUse DevClean only on systems and data you are authorized to manage. Cache deletion can affect active development tools; review every safety warning before confirming cleanup. No warranty is provided for data loss caused by user-authorized operations.", this); text->setWordWrap(true); layout->addWidget(text); layout->addStretch();
}
