// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// w17 integration: the hover lot builds the infotip ("Data de modificação: ...", folder contents) and the cosm lot made the date follow the
// language of the app. Both must hold together: the infotip, the Details column text and explorerShortDateTime print the SAME date.
#include "explorercontent.h"
#include "explorerdatetime.h"

#include <QtTest>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
struct RestoreLocale {
    QLocale before;
    ~RestoreLocale() { QLocale::setDefault(before); }
};
}  // namespace

class TstW17Int : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void infotipDateIsTheDateOfTheLanguageAndTheColumn_data() {
        QTest::addColumn<QLocale>("locale");
        QTest::addColumn<QString>("date");
        QTest::newRow("pt_BR") << QLocale(QLocale::Portuguese, QLocale::Brazil) << u"26/11/2026 19:45"_s;
        QTest::newRow("en_US") << QLocale(QLocale::English, QLocale::UnitedStates) << u"11/26/2026 7:45 PM"_s;
        QTest::newRow("en_GB") << QLocale(QLocale::English, QLocale::UnitedKingdom) << u"26/11/2026 19:45"_s;
    }
    void infotipDateIsTheDateOfTheLanguageAndTheColumn() {
        QFETCH(QLocale, locale);
        QFETCH(QString, date);
        RestoreLocale restore{QLocale()};
        QLocale::setDefault(locale);
        const QDateTime when(QDate(2026, 11, 26), QTime(19, 45, 49));
        const qint64 secs = when.toSecsSinceEpoch();
        QCOMPARE(explorerShortDateTime(when), date);
        QCOMPARE(explorerDateText(secs), date);
        // a text file (documents print the modification date): the last line of the infotip ends with the very same text
        const QString tip = explorerInfoTipText(u"a.txt"_s, false, 602, secs, secs, QString());
        QVERIFY2(tip.endsWith(date), qPrintable(tip));
        // a folder prints the creation date (and, with contents, Pastas/Arquivos after it: the date line comes first)
        const QString dirTip = explorerInfoTipText(u"pasta"_s, true, 0, secs, secs, QString());
        QVERIFY2(dirTip.contains(date), qPrintable(dirTip));
    }

    void folderInfotipListsFoldersAndFilesAndKeepsTheLocalDate() {
        RestoreLocale restore{QLocale()};
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkdir(u"sub"_s));
        QFile f(dir.filePath(u"arq.txt"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();
        const qint64 secs = QFileInfo(dir.path()).birthTime().isValid() ? QFileInfo(dir.path()).birthTime().toSecsSinceEpoch()
                                                                       : QFileInfo(dir.path()).lastModified().toSecsSinceEpoch();
        const QString tip = explorerInfoTipText(u"pasta"_s, true, 0, secs, secs, dir.path());
        QVERIFY2(tip.contains(u"Pastas: sub"_s), qPrintable(tip));
        QVERIFY2(tip.contains(u"Arquivos: arq.txt"_s), qPrintable(tip));
        QVERIFY2(tip.contains(explorerShortDateTime(QDateTime::fromSecsSinceEpoch(secs))), qPrintable(tip));
    }
};

QTEST_MAIN(TstW17Int)
#include "tst_w17int.moc"
