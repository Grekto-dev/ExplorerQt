// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// What the Type combo of the file dialog SHOWS for a filter, through the two real ways a filter reaches it:
//  - the portal (GTK apps and browsers send a case-insensitive glob such as `*.[sS][vV][gG]`, often under the name `*.svg`):
//    portal options -> PortalConvert (labels, argv) -> the in-process `--file-dialog` CLI with the REAL dialog -> JSON answer -> current_filter;
//  - the plain CLI / QFileDialog API (`--filter`, `--hide-filter-details`).
// The combo shows `*.svg`, never `*.svg (*.[sS][vV][gG])`; the label the caller gave (and gets back) and the matching do not change.
#include "explorerfdcli.h"
#include "explorerfdcore.h"
#include "explorerfdfooter.h"
#include "explorerfdparts.h"
#include "explorerfiledialog.h"
#include "portalconvert.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace Qt::StringLiterals;

namespace {

PortalConvert::Filter globFilter(const QString& name, const QStringList& globs) {
    PortalConvert::Filter f;
    f.name = name;
    for(const QString& g : globs) f.specs << PortalConvert::FilterSpec{0, g};
    return f;
}

void touchFile(const QString& path) {
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) f.write("x");
}

// What the poller saw in the REAL dialog while `runFileDialogCli` had it open (exec()).
struct Seen {
    bool found = false;
    QString current;          // the Type combo's current text
    QStringList items;        // every entry of the combo
    QStringList names;        // file names listed with the current filter
    QString problem;
};

// Runs the CLI in this process with the real dialog; a timer reads the dialog, then types `pick` in the name field and submits (or cancels).
int runCliWithRealDialog(const QStringList& args, const QStringList& waitFor, const QString& pick, Seen* seen, QByteArray* out) {
    QTimer poll;
    int ticks = 0;
    QObject::connect(&poll, &QTimer::timeout, [&] {
        ++ticks;
        auto* dlg = qobject_cast<ExplorerFileDialog*>(QApplication::activeModalWidget());
        if(!dlg) {
            if(ticks > 300) { seen->problem = u"no dialog"_s; poll.stop(); }
            return;
        }
        QStringList names;
        for(const QString& n : dlg->parts()->visibleNames()) if(n.contains(u'.')) names << n;
        names.sort();
        if(names != waitFor && ticks < 300) return;   // the folder is still loading
        seen->found = true;
        seen->names = names;
        if(auto* type = dlg->findChild<QComboBox*>(u"explorerFdType"_s)) {
            seen->current = type->currentText();
            for(int i = 0; i < type->count(); ++i) seen->items << type->itemText(i);
        }
        poll.stop();
        if(pick.isEmpty()) {
            dlg->reject();
        }
        else {
            dlg->footer()->nameCombo()->lineEdit()->setText(pick);
            dlg->footer()->submit();
        }
    });
    poll.start(30);
    QByteArray err;
    const int code = ExplorerFdCli::runFileDialogCli(args, out, &err);
    if(!err.isEmpty()) seen->problem += QString::fromUtf8(err);
    return code;
}

}  // namespace

class TstFdFilterLabel : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { PortalConvert::registerDBusTypes(); }

    // ---- the core: label (what the caller gave and gets back), display (what the combo shows), patterns (what matches) ----------------
    void displayIsReadable_data() {
        QTest::addColumn<QString>("label");
        QTest::addColumn<bool>("hide");
        QTest::addColumn<QString>("display");
        QTest::newRow("name is the pattern") << u"*.svg (*.[sS][vV][gG])"_s << false << u"*.svg"_s;
        QTest::newRow("name is the pattern, hidden") << u"*.svg (*.[sS][vV][gG])"_s << true << u"*.svg"_s;
        QTest::newRow("descriptive name") << u"Imagens SVG (*.[sS][vV][gG])"_s << false << u"Imagens SVG (*.svg)"_s;
        QTest::newRow("descriptive name, hidden") << u"Imagens SVG (*.[sS][vV][gG])"_s << true << u"Imagens SVG"_s;
        QTest::newRow("several patterns") << u"Imagens (*.[pP][nN][gG] *.[jJ][pP][eE][gG])"_s << false << u"Imagens (*.png *.jpeg)"_s;
        QTest::newRow("name lists the patterns") << u"*.png *.jpg (*.[pP][nN][gG] *.[jJ][pP][gG])"_s << false << u"*.png *.jpg"_s;
        QTest::newRow("name lists some of them") << u"*.svg (*.[sS][vV][gG] *.[sS][vV][gG][zZ])"_s << false << u"*.svg (*.svg *.svgz)"_s;
        QTest::newRow("repeated details") << u"*.svg (*.svg)"_s << false << u"*.svg"_s;
        QTest::newRow("not a case variant") << u"C (*.[ch])"_s << false << u"C (*.[ch])"_s;
        QTest::newRow("mixed classes") << u"Fontes (*.[cC] *.[ch])"_s << false << u"Fontes (*.c *.[ch])"_s;
        QTest::newRow("upper first") << u"X (*.[Ss][Vv][Gg])"_s << false << u"X (*.svg)"_s;
        QTest::newRow("bare pattern") << u"*.[sS][vV][gG]"_s << false << u"*.svg"_s;
        QTest::newRow("unchanged plain") << u"Texto (*.txt *.md)"_s << false << u"Texto (*.txt *.md)"_s;
        QTest::newRow("unchanged star-dot-star") << u"Todos os arquivos (*.*)"_s << false << u"Todos os arquivos (*.*)"_s;
        QTest::newRow("unchanged hidden") << u"Texto (*.txt *.md)"_s << true << u"Texto"_s;
    }
    void displayIsReadable() {
        QFETCH(QString, label);
        QFETCH(bool, hide);
        QFETCH(QString, display);
        const auto f = ExplorerFd::parseNameFilters({label}, hide);
        QCOMPARE(f.size(), 1);
        QCOMPARE(f[0].display, display);
        QCOMPARE(f[0].label, label);   // what selectedNameFilter() returns: the caller's own text
    }
    void matchingIsUnchanged() {
        const auto f = ExplorerFd::parseNameFilters({u"*.svg (*.[sS][vV][gG])"_s, u"C (*.[ch])"_s}, false);
        QCOMPARE(f[0].patterns, QStringList{u"*.[sS][vV][gG]"_s});
        QCOMPARE(f[1].patterns, QStringList{u"*.[ch]"_s});
        for(const QString& n : {u"foto.svg"_s, u"FOTO.SVG"_s, u"Foto.Svg"_s}) QVERIFY2(ExplorerFd::matches(f[0], n), qPrintable(n));
        QVERIFY(!ExplorerFd::matches(f[0], u"foto.svgz"_s));
        QVERIFY(ExplorerFd::matches(f[1], u"a.c"_s) && ExplorerFd::matches(f[1], u"a.h"_s) && !ExplorerFd::matches(f[1], u"a.x"_s));
    }

    // ---- the portal, end to end through the real dialog -----------------------------------------------------------------------------
    void portalSvgFilterShowsOnlyThePatternAndReturnsTheCallersFilter() {
        QTemporaryDir dir(QDir::tempPath() + u"/ffl-XXXXXX"_s);
        QVERIFY(dir.isValid());
        for(const QString& n : {u"FOTO.SVG"_s, u"foto.svg"_s, u"x.png"_s}) touchFile(dir.path() + u'/' + n);

        const PortalConvert::Filter svg = globFilter(u"*.svg"_s, {u"*.[sS][vV][gG]"_s});
        const PortalConvert::Filter named = globFilter(u"Imagens SVG"_s, {u"*.[sS][vV][gG]"_s});
        QVariantMap options;
        options.insert(u"filters"_s, QVariant::fromValue(QList<PortalConvert::Filter>{named, svg}));
        options.insert(u"current_filter"_s, QVariant::fromValue(svg));
        options.insert(u"current_folder"_s, QByteArray(QFile::encodeName(dir.path()) + '\0'));
        const PortalConvert::Options o = PortalConvert::parseOptions(PortalConvert::Kind::Open, QString(), u"Abrir"_s, options);
        const QList<PortalConvert::CliFilter> cli = PortalConvert::toCliFilters(o.filters);
        QCOMPARE(cli.size(), 2);
        QCOMPARE(cli[1].label, u"*.svg (*.[sS][vV][gG])"_s);   // the CLI label (the key of the answer) keeps the caller's patterns
        const QStringList args = PortalConvert::buildArguments(o, cli, false);
        QVERIFY(args.contains(u"--selected-filter"_s));

        Seen seen;
        QByteArray out;
        const int code = runCliWithRealDialog(args, {u"FOTO.SVG"_s, u"foto.svg"_s}, u"FOTO.SVG"_s, &seen, &out);
        QVERIFY2(seen.found, qPrintable(seen.problem));
        QCOMPARE(seen.names, (QStringList{u"FOTO.SVG"_s, u"foto.svg"_s}));   // both cases listed, the .png is not
        QCOMPARE(seen.current, u"*.svg"_s);
        QCOMPARE(seen.items, (QStringList{u"Imagens SVG (*.svg)"_s, u"*.svg"_s}));
        QCOMPARE(code, int(ExplorerFdCli::Accepted));

        const PortalConvert::CliResult r = PortalConvert::parseCliOutput(out, false);
        QVERIFY2(r.ok && r.accepted, qPrintable(r.error + u' ' + QString::fromUtf8(out)));
        QCOMPARE(r.filter, u"*.svg (*.[sS][vV][gG])"_s);
        PortalConvert::Filter back;
        QVERIFY(PortalConvert::matchFilter(cli, r.filter, &back));
        QVERIFY(back == svg);   // current_filter of the answer = exactly what the app sent
        QCOMPARE(r.files, QStringList{dir.path() + u"/FOTO.SVG"_s});
    }

    // ---- the plain CLI ---------------------------------------------------------------------------------------------------------------
    void cliFilterShowsReadableLabels_data() {
        QTest::addColumn<bool>("hide");
        QTest::addColumn<QStringList>("items");
        QTest::newRow("details") << false << QStringList{u"*.svg"_s, u"Imagens SVG (*.svg)"_s, u"C (*.[ch])"_s};
        QTest::newRow("hide-filter-details") << true << QStringList{u"*.svg"_s, u"Imagens SVG"_s, u"C"_s};
    }
    void cliFilterShowsReadableLabels() {
        QFETCH(bool, hide);
        QFETCH(QStringList, items);
        QTemporaryDir dir(QDir::tempPath() + u"/ffl-XXXXXX"_s);
        QVERIFY(dir.isValid());
        for(const QString& n : {u"FOTO.SVG"_s, u"foto.svg"_s, u"a.c"_s}) touchFile(dir.path() + u'/' + n);
        QStringList args{u"--file-dialog"_s, u"open"_s, u"--dir"_s, dir.path(),
                         u"--filter"_s, u"*.svg (*.[sS][vV][gG]);;Imagens SVG (*.[sS][vV][gG]);;C (*.[ch])"_s,
                         u"--selected-filter"_s, u"Imagens SVG (*.[sS][vV][gG])"_s, u"--json"_s};
        if(hide) args << u"--hide-filter-details"_s;
        Seen seen;
        QByteArray out;
        const int code = runCliWithRealDialog(args, {u"FOTO.SVG"_s, u"foto.svg"_s}, u"foto.svg"_s, &seen, &out);
        QVERIFY2(seen.found, qPrintable(seen.problem));
        QCOMPARE(seen.items, items);
        QCOMPARE(seen.current, items.at(1));
        QCOMPARE(code, int(ExplorerFdCli::Accepted));
        const QJsonObject j = QJsonDocument::fromJson(out).object();
        QCOMPARE(j.value(u"filter"_s).toString(), u"Imagens SVG (*.[sS][vV][gG])"_s);   // the label the caller gave, not the shown one
    }
};

QTEST_MAIN(TstFdFilterLabel)
#include "tst_fdfilterlabel.moc"
