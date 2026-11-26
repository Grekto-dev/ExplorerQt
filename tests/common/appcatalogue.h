// SPDX-License-Identifier: GPL-2.0-or-later
// Test helper: the app's own catalogue (build/pcmanfm/pcmanfm-qt_<locale>.qm, made from the .ts) installed for the lifetime of the object, so
// that a test can look at the real menus and windows in English as well as in the Portuguese source. An empty locale installs nothing
// (the source language, pt-BR).
#pragma once
#include <QCoreApplication>
#include <QString>
#include <QTranslator>
#include <memory>

class AppCatalogue {
public:
    explicit AppCatalogue(const QString& locale) : wanted_(!locale.isEmpty()) {
        if(!wanted_) return;
        auto t = std::make_unique<QTranslator>();
        if(t->load(QStringLiteral("pcmanfm-qt_") + locale, QStringLiteral(APP_QM_DIR))) {
            QCoreApplication::installTranslator(t.get());
            t_ = std::move(t);
        }
    }
    ~AppCatalogue() { if(t_) QCoreApplication::removeTranslator(t_.get()); }
    AppCatalogue(const AppCatalogue&) = delete;
    AppCatalogue& operator=(const AppCatalogue&) = delete;
    bool ok() const { return !wanted_ || t_; }
private:
    bool wanted_;
    std::unique_ptr<QTranslator> t_;
};
