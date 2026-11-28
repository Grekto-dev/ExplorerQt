// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Every list, tooltip, prompt and dialog shows its dates in the format of the language the app runs in (Windows short date + time):
// pt-BR "26/11/2026 19:45", en-US "11/26/2026 7:45 PM", en-GB "26/11/2026 19:45". The Details column, the infotip, the details pane
// and the conflict dialog must agree (they used to print the pt-BR one under every language).
#include "explorerconflictdialog.h"
#include "explorercontent.h"
#include "explorerdatetime.h"
#include "explorerdetailspane.h"

#include <QtTest>

using namespace PCManFM;

namespace {
struct RestoreLocale {
    QLocale before;
    ~RestoreLocale() { QLocale::setDefault(before); }
};
}  // namespace

class TstCosmDates : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void columnTooltipPaneAndConflictDialogAgree_data() {
        QTest::addColumn<QLocale>("locale");
        QTest::addColumn<QDateTime>("when");
        QTest::addColumn<QString>("text");
        const QDateTime evening(QDate(2026, 11, 26), QTime(19, 45, 49));
        const QDateTime morning(QDate(2026, 1, 5), QTime(7, 3, 9));
        const QDateTime midnight(QDate(2026, 3, 8), QTime(0, 5, 0));
        QTest::newRow("pt_BR evening") << QLocale(QLocale::Portuguese, QLocale::Brazil) << evening << QStringLiteral("26/11/2026 19:45");
        QTest::newRow("pt_BR morning") << QLocale(QLocale::Portuguese, QLocale::Brazil) << morning << QStringLiteral("05/01/2026 07:03");
        QTest::newRow("en_US evening") << QLocale(QLocale::English, QLocale::UnitedStates) << evening << QStringLiteral("11/26/2026 7:45 PM");
        QTest::newRow("en_US morning") << QLocale(QLocale::English, QLocale::UnitedStates) << morning << QStringLiteral("1/5/2026 7:03 AM");
        QTest::newRow("en_US midnight") << QLocale(QLocale::English, QLocale::UnitedStates) << midnight << QStringLiteral("3/8/2026 12:05 AM");
        QTest::newRow("en_GB evening") << QLocale(QLocale::English, QLocale::UnitedKingdom) << evening << QStringLiteral("26/11/2026 19:45");
        QTest::newRow("en_GB morning") << QLocale(QLocale::English, QLocale::UnitedKingdom) << morning << QStringLiteral("05/01/2026 07:03");
        QTest::newRow("de_DE evening") << QLocale(QLocale::German, QLocale::Germany) << evening << QStringLiteral("26.11.2026 19:45");
        // no language chosen (C/POSIX): the source language, pt-BR
        QTest::newRow("C evening") << QLocale::c() << evening << QStringLiteral("26/11/2026 19:45");
    }
    void columnTooltipPaneAndConflictDialogAgree() {
        QFETCH(QLocale, locale);
        QFETCH(QDateTime, when);
        QFETCH(QString, text);
        RestoreLocale restore{QLocale()};
        QLocale::setDefault(locale);
        QCOMPARE(explorerShortDateTime(when), text);                                  // the shared helper
        QCOMPARE(explorerDateText(when.toSecsSinceEpoch()), text);                    // Data de modificação column + prompts
        QCOMPARE(ExplorerDetails::formatDate(when, explorerAppLocale()), text);       // details pane
        QCOMPARE(ExplorerConflictListDialog::dateText(when), text);                   // conflict dialog
        const QString tip = explorerInfoTipText(QStringLiteral("notas.txt"), false, 602, when.toSecsSinceEpoch(), when.toSecsSinceEpoch(), QString());
        QVERIFY2(tip.contains(QLatin1String(": ") + text), qPrintable(tip));          // tooltip: no foreign format
    }
    void invalidDateIsEmpty() { QVERIFY(explorerShortDateTime(QDateTime()).isEmpty()); }
};

QTEST_MAIN(TstCosmDates)
#include "tst_cosmdates.moc"
