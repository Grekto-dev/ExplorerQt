// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Propriedades > Geral: every caption of the left column ("Tamanho em disco:", "Modificado em:", "Acessado em:", ...) sits on ONE line, whatever the
// language, the DPR (QT_SCALE_FACTOR) and the font scale (TEXTFIT_FONT_SCALE 1 / 1.2 / 1.5): the column is as wide as the widest caption, the
// window grows with it, and the values keep their room. Geometry is read from the real dialog.
#include "application.h"
#include "explorerproperties.h"

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>

#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>
#include <gio/gio.h>

using namespace PCManFM;

namespace {
std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}

struct Language {
    QLocale locale;
    QString catalogue;   // "" = the source language (pt-BR): no translator
};
}  // namespace

class TstCosmProps : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QTranslator* translator_ = nullptr;
    QLocale before_;

    void useLanguage(const Language& l) {
        if(translator_) { QCoreApplication::removeTranslator(translator_); delete translator_; translator_ = nullptr; }
        QLocale::setDefault(l.locale);
        if(l.catalogue.isEmpty()) return;
        translator_ = new QTranslator(this);
        QVERIFY2(translator_->load(QStringLiteral("pcmanfm-qt_") + l.catalogue, QStringLiteral(EXPLORER_QM_DIR)), qPrintable(l.catalogue));
        QCoreApplication::installTranslator(translator_);
    }
    // Every caption of the General tab of `path` is one line, inside its column, left of the values.
    void checkCaptions(const QString& path, const QString& what) {
        Fm::FileInfoList list;
        list.push_back(infoFor(path));
        QDialog* d = showExplorerProperties(list, nullptr);
        QVERIFY(d);
        const auto close = qScopeGuard([&] { d->close(); delete d; });
        QTRY_VERIFY(d->isVisible());
        QLabel* type = d->findChild<QLabel*>(QStringLiteral("propsType"));
        QVERIFY(type);
        QStringList seen, bad;
        for(QLabel* l : d->findChildren<QLabel*>()) {
            if(!l->isVisibleTo(d) || !l->text().endsWith(QLatin1Char(':')) || l->objectName().startsWith(QLatin1String("props"))) continue;
            seen << l->text();
            const QFontMetricsF fm(l->font(), l);
            const bool oneLine = l->height() < fm.lineSpacing() * 1.5;
            const bool fits = fm.horizontalAdvance(l->text()) <= l->width();
            const bool leftOfValues = l->geometry().right() < type->x();
            if(!oneLine || !fits || !leftOfValues)
                bad << QStringLiteral("%1 (h %2 of line %3, text %4 of width %5, right %6 of values at %7)")
                           .arg(l->text()).arg(l->height()).arg(fm.lineSpacing()).arg(fm.horizontalAdvance(l->text())).arg(l->width()).arg(l->geometry().right()).arg(type->x());
        }
        QVERIFY2(seen.size() >= 5, qPrintable(what + QStringLiteral(": only found ") + seen.join(QLatin1Char('|'))));
        QVERIFY2(bad.isEmpty(), qPrintable(what + QStringLiteral(": ") + bad.join(QStringLiteral("; "))));
        // the values keep at least the reference room (245 px at 100 %; fonts and DPR scale with the window)
        const double k = qMax(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0);   // the dialog scales every measure by this
        QVERIFY2(type->width() >= qFloor(240 * k), qPrintable(QStringLiteral("%1: value column %2 px at scale %3").arg(what).arg(type->width()).arg(k)));
    }
private Q_SLOTS:
    void initTestCase() {
        before_ = QLocale();
        QVERIFY(dir_.isValid());
        QFile f(dir_.filePath(QStringLiteral("a.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); f.close();
        QVERIFY(QDir(dir_.path()).mkdir(QStringLiteral("pasta")));
    }
    void cleanupTestCase() { if(translator_) QCoreApplication::removeTranslator(translator_); QLocale::setDefault(before_); }

    void captionsAreOneLine_data() {
        QTest::addColumn<QLocale>("locale");
        QTest::addColumn<QString>("catalogue");
        QTest::newRow("pt_BR") << QLocale(QLocale::Portuguese, QLocale::Brazil) << QString();
        QTest::newRow("en_US") << QLocale(QLocale::English, QLocale::UnitedStates) << QStringLiteral("en");
        QTest::newRow("en_GB") << QLocale(QLocale::English, QLocale::UnitedKingdom) << QStringLiteral("en_GB");
    }
    void captionsAreOneLine() {
        QFETCH(QLocale, locale);
        QFETCH(QString, catalogue);
        useLanguage({locale, catalogue});
        checkCaptions(dir_.filePath(QStringLiteral("a.txt")), locale.name() + QStringLiteral(" file"));
        checkCaptions(dir_.filePath(QStringLiteral("pasta")), locale.name() + QStringLiteral(" folder"));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(auto [k, v] : {std::pair{"HOME", "home"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_DATA_HOME", "data"}, {"XDG_CACHE_HOME", "cache"},
                       {"XDG_STATE_HOME", "state"}, {"XDG_RUNTIME_DIR", "runtime"}}) {
        const auto d = isolated.filePath(QString::fromLatin1(v));
        if(!QDir().mkpath(d)) return 2;
        qputenv(k, d.toUtf8());
    }
    QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    qputenv("EXPLORER_PROPS_SCREEN", "3000x2000");   // the dialog is capped to the usable screen: measure the full-size window
    qunsetenv("EXPLORER_ICON_SET");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    bool okScale = false;
    const double scale = qEnvironmentVariable("TEXTFIT_FONT_SCALE", QStringLiteral("1")).toDouble(&okScale);
    if(okScale && scale != 1.0) {
        QFont f = QApplication::font();
        if(f.pixelSize() > 0) f.setPixelSize(qRound(f.pixelSize() * scale)); else f.setPointSizeF(f.pointSizeF() * scale);
        QApplication::setFont(f);
    }
    TstCosmProps test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_cosmprops.moc"
