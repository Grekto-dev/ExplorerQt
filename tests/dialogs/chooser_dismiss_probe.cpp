// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Probe for tests/test_chooser_dismiss_xephyr.py: the REAL ExplorerChooser::choose() (the call every site of the app makes) over a window chain
// owner -> "Propriedades" (kind=props, the window that opens Alterar...) and a second window of the same application. Prints the global geometry
// of what the driver must click ("GEOM <name> x y w h") and "RESULT <app name or none> <remembered>" when choose() returns. Not part of the product.
#include "explorerchooser.h"
#include "explorerframeddialog.h"

#include <QApplication>
#include <QDialog>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <cstdio>
#include <cstring>

static void geom(const char* name, QWidget* w, QWidget* local = nullptr) {
    const QPoint p = (local ? local : w)->mapToGlobal(QPoint(0, 0));
    const QSize s = (local ? local : w)->size();
    std::printf("GEOM %s %d %d %d %d\n", name, p.x(), p.y(), s.width(), s.height());
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QString kind = QStringLiteral("owner");
    for(int i = 1; i < argc; ++i)
        if(!std::strncmp(argv[i], "--kind=", 7)) kind = QString::fromLocal8Bit(argv[i] + 7);
    if(kind == QLatin1String("other")) {   // another application's window
        QWidget other;
        other.setWindowTitle(QStringLiteral("Outro"));
        other.setGeometry(740, 380, 360, 240);
        other.show();
        return app.exec();
    }
    struct Spy : QObject {
        bool eventFilter(QObject* o, QEvent* e) override {
            switch(e->type()) {
            case QEvent::MouseButtonPress: case QEvent::WindowActivate: case QEvent::WindowDeactivate: case QEvent::WindowBlocked: case QEvent::WindowUnblocked:
            case QEvent::ActivationChange: case QEvent::FocusIn: case QEvent::FocusOut:
                std::fprintf(stderr, "SPY %d %s '%s'\n", int(e->type()), o->metaObject()->className(), qPrintable(o->objectName())); break;
            default: break;
            }
            return false;
        }
    } spy;
    if(qEnvironmentVariableIsSet("CHD_SPY")) app.installEventFilter(&spy);
    QWidget owner;
    owner.setWindowTitle(QStringLiteral("Dono"));
    owner.setGeometry(40, 40, 700, 560);
    QWidget second;
    second.setWindowTitle(QStringLiteral("Segunda"));
    second.setGeometry(720, 80, 300, 200);
    owner.show();
    second.show();
    QDialog props(&owner);
    props.setWindowTitle(QStringLiteral("Propriedades"));
    props.setGeometry(100, 100, 560, 480);
    const bool fromProps = kind == QLatin1String("props");
    if(fromProps) props.show();
    QTimer::singleShot(600, [&] {
        QTimer::singleShot(900, [&] {
            geom("owner", &owner);
            geom("second", &second);
            if(fromProps) geom("props", &props);
            for(QWidget* w : QApplication::topLevelWidgets()) {
                if(w->objectName() != QLatin1String("explorerAppChooser") || !w->isVisible()) continue;
                auto* c = static_cast<ExplorerAppChooser*>(w);
                geom("chooser", c);
                std::printf("MARGIN %d\n", c->chrome()->margin());
                if(auto* b = c->findChild<QWidget*>(QStringLiteral("chooserBrowse"))) geom("browse", c, b);
                if(auto* m = c->findChild<QWidget*>(QStringLiteral("chooserMore"))) geom("more", c, m);
                if(auto* l = c->findChild<QWidget*>(QStringLiteral("chooserList"))) geom("list", c, l);
            }
            std::fflush(stdout);
        });
        const auto mode = fromProps ? ExplorerAppChooser::Mode::SetDefault : ExplorerAppChooser::Mode::AlwaysOrOnce;
        const ExplorerChooser::Result r = ExplorerChooser::choose(fromProps ? static_cast<QWidget*>(&props) : static_cast<QWidget*>(&owner),
                                                                  QStringLiteral("text/plain"), QStringLiteral("txt"), mode);
        std::printf("RESULT %s %d\n", r.app ? "app" : "none", r.remembered ? 1 : 0);
        std::fflush(stdout);
        // the owner chain must still be alive and usable after the chooser closed
        QTimer::singleShot(300, &app, [&] { std::printf("ALIVE\n"); std::fflush(stdout); app.quit(); });
    });
    return app.exec();
}
