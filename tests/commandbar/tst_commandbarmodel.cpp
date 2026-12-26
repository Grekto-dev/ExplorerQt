// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The rule of the command bar against the matrix measured on the Windows 11 VM (tests/commandbar/commandbar-by-folder.json: 16 natures of folder x
// selections, 79 cells; the JSON is the source of truth, a hash pins it). One data row per cell.
#include "explorercommandbarmodel.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTranslator>
#include <QtTest>

using namespace Qt::StringLiterals;
using namespace PCManFM::ExplorerCommandBarModel;

namespace {

// The windows of the first two measurements were sized with their invisible borders, 7 px on each side; the widths of commandbar-wide.json are the visible ones.
constexpr int kInvisibleBorders = 14;
constexpr auto kFixtureSha256 = "72f77dde5ca41e688b07adbe8be6d44a87252f26b26f26794d7c801f6568de5b";

QString fixturePath() { return QStringLiteral(COMMANDBAR_FIXTURE_DIR) + u"/commandbar-by-folder.json"_s; }

QJsonObject loadFixture() {
    QFile f(fixturePath());
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

// nature (JSON key) + selection (JSON key) -> the model's input. The selection is described by what the VM selected (docs/fidelity/commandbar-by-folder.md).
bool contextFor(const QString& nature, const QString& sel, Context* c) {
    *c = Context();
    // natures that are all "a folder" for the bar: the matrix is identical (Imagens/Music/Videos only differ in the Sort menu)
    static const QStringList folders = {u"capturas"_s, u"comum"_s, u"desktop"_s, u"documentos"_s, u"downloads"_s, u"imagens"_s, u"musicas"_s,
                                        u"videos"_s, u"onedrive"_s};
    if(folders.contains(nature)) c->place = Place::Folder;
    else if(nature == u"unidade-C"_s) c->place = Place::DriveRoot;
    else if(nature == u"este-computador"_s) c->place = Place::Computer;
    else if(nature == u"galeria"_s) c->place = Place::Gallery;
    else if(nature == u"inicio"_s) c->place = Place::Home;
    else if(nature == u"rede"_s) c->place = Place::Network;
    else if(nature == u"lixeira-cheia"_s) c->place = Place::Trash;
    else if(nature == u"lixeira-vazia"_s) { c->place = Place::Trash; c->trashEmpty = true; }
    else return false;

    if(sel == u"sem_selecao"_s) return true;
    c->selected = 1;
    if(sel == u"varios"_s) c->selected = 2;
    else if(sel == u"misto"_s) { c->selected = 2; c->hasFolder = true; }
    else if(sel == u"todos"_s) c->selected = 4;
    else if(sel == u"varias-unidades"_s) c->selected = 2;
    if(sel == u"pasta"_s) c->hasFolder = true;
    if(sel == u"imagem"_s) c->allImages = c->rotatable = true;
    if(sel == u"zip"_s) c->allArchives = true;
    if(c->place == Place::Folder && nature == u"capturas"_s && sel == u"varios"_s) c->allImages = c->rotatable = true;   // the two files of Capturas de Tela are images
    if(c->place == Place::Gallery) c->allImages = c->rotatable = true;                                                   // the Gallery holds pictures only
    if(c->place == Place::DriveRoot) { c->hasFolder = true; c->canRename = false; }                       // C:\ holds the protected system folders (INFERRED, see the doc)
    if(c->place == Place::Computer && sel == u"unidade-CD"_s) c->canRename = false;                       // an optical drive has no label to set
    return true;
}

struct Cell { QString nature, sel; QJsonArray buttons; };
QList<Cell> allCells() {
    QList<Cell> cells;
    const QJsonObject root = loadFixture();
    for(auto n = root.begin(); n != root.end(); ++n) {
        const QJsonObject sels = n.value().toObject();
        for(auto s = sels.begin(); s != sels.end(); ++s) cells.append({n.key(), s.key(), s.value().toArray()});
    }
    return cells;
}

bool textIn(const QJsonArray& buttons, const QString& text) { for(const QJsonValue& v : buttons) if(v.toObject()[u"texto"_s].toString() == text) return true; return false; }

QStringList describe(const QList<Button>& bar) {
    QStringList out;
    for(const Button& b : bar) out << b.text + (b.menu ? u"▾"_s : QString()) + (b.enabled ? QString() : u"(desab.)"_s) + (b.dividerAfter ? u"┃"_s : QString());
    return out;
}

bool has(const QList<Button>& list, Id id) { for(const Button& b : list) if(b.id == id) return true; return false; }
const Button* find(const QList<Button>& list, Id id) { for(const Button& b : list) if(b.id == id) return &b; return nullptr; }

// ---- wave 35: Ejetar (tests/commandbar/eject-commandbar.json, measured on the VM: USB, CD with and without a disc, C:, network drive) ----
constexpr auto kEjectSha256 = "287e75effe5bd7e273cbfa4582874d879a513aca48a0ee95eb16b13194f4dfef";

QJsonObject loadEject() {
    QFile f(QStringLiteral(COMMANDBAR_FIXTURE_DIR) + u"/eject-commandbar.json"_s);
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

// situation key of the JSON -> the model's input (what the app computes from the drive entries: explorerejecttarget.h)
bool ejectContext(const QString& key, Context* c) {
    *c = Context();
    const QString nature = key.section(u'/', 0, 0), sel = key.section(u'/', 1);
    if(nature == u"pc"_s || nature == u"cd-empty"_s) {
        c->place = Place::Computer;
        if(sel == u"none"_s) return true;
        c->selected = c->drivesSelected = 1;
        c->canRename = false;
        if(sel == u"usb"_s) { c->ejectable = true; c->removableDisk = true; }
        else if(sel == u"cd"_s) c->ejectable = true;                                  // optical: no Otimizar / Formatar
        else if(sel == u"C"_s || sel == u"rede"_s) c->ejectable = false;               // the system disk; a network drive is never ejectable
        else if(sel == u"usb+C"_s) { c->selected = c->drivesSelected = 2; c->ejectable = false; }
        else if(sel == u"usb+cd"_s) { c->selected = c->drivesSelected = 2; c->ejectable = true; }   // both ejectable, still two
        else return false;
        return true;
    }
    const bool usb = nature == u"usb-root"_s || nature == u"usb-sub"_s, cd = nature == u"cd-root"_s, sys = nature == u"c-root"_s;
    if(!usb && !cd && !sys) return false;
    c->place = sys ? Place::DriveRoot : Place::Folder;
    c->ejectable = !sys;
    c->removableDisk = usb;
    c->atMediaRoot = nature != u"usb-sub"_s;
    if(sel == u"none"_s) return true;
    c->selected = sel == u"arq+pasta"_s ? 2 : 1;
    c->hasFolder = sel != u"arquivo"_s || cd;
    return true;
}

// ---- p21: a window of 1900 px and more ----
constexpr auto kWideSha256 = "5125ba891663d7a5627495200510109ca9bc9762697a1490edc556b20af513b9";
QString widePath() { return QStringLiteral(COMMANDBAR_FIXTURE_DIR) + u"/commandbar-wide.json"_s; }
QJsonObject loadWide() {
    QFile f(widePath());
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
// "jpg", "zip+txt", "3 jpg", "Imagens / mp3", "unidade C:"... -> the model's input: what the app reads from the selection (MainWindow::explorerCommandContext).
bool wideContext(const QString& name, Context* c) {
    *c = Context();
    if(name == u"Este Computador / nada"_s) { c->place = Place::Computer; return true; }
    if(name.startsWith(u"unidade"_s)) {
        c->place = Place::Computer;
        c->selected = c->drivesSelected = 1;
        c->ejectable = name.contains(u"CD"_s);
        c->canRename = !c->ejectable;
        return true;
    }
    if(name.startsWith(u"Lixeira"_s)) { c->place = Place::Trash; c->selected = name.endsWith(u"item"_s) ? 1 : 0; return true; }
    if(name.startsWith(u"Inicio"_s)) { c->place = Place::Home; c->selected = name.endsWith(u"nada"_s) ? 0 : 1; return true; }
    if(name.startsWith(u"Galeria"_s)) { c->place = Place::Gallery; return true; }
    if(name.startsWith(u"Rede"_s)) { c->place = Place::Network; return true; }
    QString items = name.section(u" / "_s, -1);
    if(items == u"nada"_s) return true;
    int count = 1;
    if(items.size() > 2 && items[0].isDigit() && items[1] == u' ') { count = items[0].digitValue(); items = items.mid(2); }
    QStringList types = items.split(u'+');
    c->selected = qMax(count, int(types.size()));
    const auto all = [&](const QStringList& set) { return std::all_of(types.begin(), types.end(), [&](const QString& t) { return set.contains(t); }); };
    const QStringList turned = {u"jpg"_s, u"png"_s, u"bmp"_s, u"tif"_s, u"heic"_s};
    c->hasFolder = types.contains(u"pasta"_s) || types.contains(u"pastas"_s);
    c->allImages = all(turned + QStringList{u"gif"_s, u"webp"_s});
    c->rotatable = c->allImages && std::any_of(types.begin(), types.end(), [&](const QString& t) { return turned.contains(t); });
    c->allArchives = all({u"zip"_s, u"7z"_s, u"rar"_s, u"tar.gz"_s});
    c->diskImage = c->selected == 1 && all({u"iso"_s, u"vhdx"_s});
    static const QStringList plain = {u"svg"_s, u"ico"_s, u"exe"_s, u"msi"_s, u"bat"_s, u"ps1"_s, u"url"_s, u"ttf"_s, u"txt"_s, u"pdf"_s, u"docx"_s, u"xlsx"_s, u"mp3"_s, u"mp4"_s, u"wav"_s,
                                      u"avi"_s, u"lnk"_s, u"pasta"_s, u"pastas"_s};
    return c->allImages || c->allArchives || c->diskImage || std::any_of(types.begin(), types.end(), [](const QString& t) { return plain.contains(t); });
}

QStringList textsOf(const QList<Button>& bar) { QStringList t; for(const Button& b : bar) t << b.text; return t; }

}  // namespace

class TestCommandBarModel : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void fixtureIsTheMeasuredOne() {
        QFile f(fixturePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex()), QString::fromLatin1(kFixtureSha256));
        QCOMPARE(allCells().size(), 79);
    }

    void everyMeasuredCellMatches_data() {
        QTest::addColumn<QString>("nature");
        QTest::addColumn<QString>("sel");
        QTest::addColumn<QJsonArray>("buttons");
        for(const Cell& c : allCells()) QTest::newRow(qPrintable(c.nature + u"/"_s + c.sel)) << c.nature << c.sel << c.buttons;
    }
    void everyMeasuredCellMatches() {
        QFETCH(QString, nature);
        QFETCH(QString, sel);
        QFETCH(QJsonArray, buttons);
        Context ctx;
        QVERIFY2(contextFor(nature, sel, &ctx), qPrintable(nature));
        const Layout lay = layout(ctx);   // unlimited width = the VM window (1440 px)

        // "Girar para a direita" is on the bar of the VM in comum/imagem, right after "Girar para a esquerda" (149 px). The other image cells were read before
        // the VM had put it there (rotateRightWasReadOnTheBarOnce): the button is expected in all of them, in that place.
        QStringList expected;
        QList<int> widths;
        for(int i = 0; i < buttons.size(); ++i) {
            const QJsonObject o = buttons[i].toObject();
            widths << o[u"largura"_s].toInt();
            expected << o[u"texto"_s].toString() + (o[u"menu"_s].toBool() ? u"▾"_s : QString()) + (o[u"habilitado"_s].toBool() ? QString() : u"(desab.)"_s)
                        + (o[u"separador_depois"_s].toBool() ? u"┃"_s : QString());
            if(o[u"texto"_s].toString() == u"Girar para a esquerda"_s && !textIn(buttons, u"Girar para a direita"_s)) { expected << u"Girar para a direita"_s; widths << 149; }
        }
        QCOMPARE(describe(lay.bar), expected);
        QList<int> got;
        for(const Button& b : lay.bar) got << b.width;
        QCOMPARE(got, widths);
        QVERIFY(lay.overflow.isEmpty());   // no width given: nothing is left out
        QVERIFY(lay.measured);
    }
    void rotateRightWasReadOnTheBarOnce() {
        QStringList with, without;
        for(const Cell& c : allCells()) {
            if(!textIn(c.buttons, u"Girar para a esquerda"_s)) continue;
            (textIn(c.buttons, u"Girar para a direita"_s) ? with : without) << c.nature + u'/' + c.sel;
        }
        QCOMPARE(with, QStringList{u"comum/imagem"_s});
        QCOMPARE(without.size(), 8);
    }

    // ---- p21: the bar in a WIDE window, by type (tests/commandbar/commandbar-wide.json, 68 cases, and the width at which each button leaves) ----
    void wideFixtureIsTheMeasuredOne() {
        QFile f(widePath());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex()), QString::fromLatin1(kWideSha256));
        QCOMPARE(loadWide()[u"casos"_s].toArray().size(), 68);
    }
    void everyWideCaseMatches_data() {
        QTest::addColumn<QJsonObject>("cell");
        const QJsonArray cells = loadWide()[u"casos"_s].toArray();
        for(const QJsonValue& v : cells) QTest::newRow(qPrintable(v.toObject()[u"caso"_s].toString())) << v.toObject();
    }
    void everyWideCaseMatches() {
        QFETCH(QJsonObject, cell);
        Context c;
        QVERIFY2(wideContext(cell[u"caso"_s].toString(), &c), "unknown case");
        c.width = 1900;
        const Layout lay = layout(c);
        QStringList want, got;
        const QJsonArray buttons = cell[u"barra"_s].toArray();
        for(const QJsonValue& v : buttons) {
            const QJsonObject o = v.toObject();
            const QString name = o[u"nome"_s].toString();
            if(name == u"Gravar"_s) continue;   // burning a disc: the app has no such command (declared in the doc)
            want << u"%1 %2%3"_s.arg(name).arg(o[u"largura"_s].toInt()).arg(o[u"ligado"_s].toBool() ? QString() : u" off"_s);
        }
        for(const Button& b : lay.bar) {
            if(b.id < Id::Sort || b.id == Id::More || b.id == Id::Details) continue;
            const int width = b.id == Id::Eject ? kEjectMeasuredWidth : b.width;
            got << u"%1 %2%3"_s.arg(b.text).arg(width).arg(b.enabled ? QString() : u" off"_s);
        }
        QCOMPARE(got, want);
        QVERIFY(lay.overflow.isEmpty());
        QStringList on, wantOn;
        for(const Button& b : lay.bar) if(b.id < Id::Sort && b.enabled) on << b.text;
        const QJsonArray fixed = cell[u"fixos_ligados"_s].toArray();
        for(const QJsonValue& v : fixed) wantOn << v.toString();
        if(cell[u"caso"_s].toString() == u"Inicio / pasta fixada"_s) { QCOMPARE(wantOn, QStringList{u"Copiar"_s}); wantOn.clear(); }   // not copied from here (declared in the doc)
        QCOMPARE(on, wantOn);
    }
    void everyButtonLeavesAtItsMeasuredWidth_data() {
        QTest::addColumn<QString>("what"); QTest::addColumn<QString>("button"); QTest::addColumn<int>("width");
        const QJsonObject all = loadWide()[u"largura_minima_para_aparecer"_s].toObject();
        for(auto s = all.begin(); s != all.end(); ++s) {
            const QJsonObject one = s.value().toObject();
            for(auto b = one.begin(); b != one.end(); ++b)
                if(b.key() != u"Gravar"_s) QTest::newRow(qPrintable(s.key() + u" / "_s + b.key())) << s.key() << b.key() << b.value().toInt();
        }
    }
    void everyButtonLeavesAtItsMeasuredWidth() {
        QFETCH(QString, what); QFETCH(QString, button); QFETCH(int, width);
        Context c;
        QVERIFY2(wideContext(what == u"lixeira com item selecionado"_s ? u"Lixeira / item"_s : what, &c), qPrintable(what));
        int first = 0;
        for(int w = 2000; w > 300; --w) { c.width = w; if(!textsOf(layout(c).bar).contains(button)) { first = w + 1; break; } }
        QVERIFY2(qAbs(first - width) <= 3, qPrintable(u"on the bar from %1 px, measured %2"_s.arg(first).arg(width)));
    }

    // ---- the three rules the user named, one by one ----
    void restoreSelectedNeedsASelection() {
        Context c; c.place = Place::Trash;
        QVERIFY(!has(layout(c).bar, Id::RestoreSelected));
        QVERIFY(has(layout(c).bar, Id::RestoreAll));
        c.selected = 1;
        const Layout l = layout(c);
        QVERIFY(has(l.bar, Id::RestoreSelected));
        QVERIFY(find(l.bar, Id::RestoreSelected)->enabled);
    }
    void emptyTrashIsNotThereWhenTheBinIsEmpty() {
        Context c; c.place = Place::Trash; c.trashEmpty = true;
        for(int sel : {0}) {
            c.selected = sel;
            const Layout l = layout(c);
            QVERIFY(!has(l.bar, Id::EmptyTrash) && !has(l.overflow, Id::EmptyTrash));
            QVERIFY(!has(l.bar, Id::RestoreAll) && !has(l.bar, Id::RestoreSelected));
            QVERIFY(!find(l.bar, Id::New)->enabled);
        }
        c.trashEmpty = false;
        for(int sel : {0, 1, 2, 4}) {
            c.selected = sel;
            const Layout l = layout(c);
            QVERIFY(find(l.bar, Id::EmptyTrash)->enabled);       // always enabled, with or without a selection
            QVERIFY(find(l.bar, Id::RestoreAll)->enabled);
            QVERIFY(!find(l.bar, Id::Copy)->enabled);             // items of the bin are not copied
        }
    }
    void theNatureOfTheFolderChangesTheBar() {
        const auto signature = [](Place p, bool empty = false) { Context c; c.place = p; c.trashEmpty = empty; return describe(layout(c).bar).join(u" "_s); };
        QSet<QString> seen;
        for(Place p : {Place::Folder, Place::Home, Place::Gallery, Place::Computer, Place::Trash}) seen.insert(signature(p));
        QCOMPARE(seen.size(), 5);   // five natures, five different bars (Network = This PC without selection; Recycle Bin vazia = a plain dimmed bar)
        QVERIFY(signature(Place::Trash, true) != signature(Place::Trash));
    }

    // ---- not measured: what the model says about it ----
    void networkWithAnItemIsNotMeasured() {
        Context c; c.place = Place::Network;
        QVERIFY(layout(c).measured);
        c.selected = 1;
        QVERIFY(!layout(c).measured);
    }
    void pasteFollowsTheClipboardOnlyWhereTheVmCouldPaste() {
        Context c; c.pasteable = true;
        QVERIFY(find(layout(c).bar, Id::Paste)->enabled);
        for(Place p : {Place::Home, Place::Gallery, Place::Computer, Place::Network, Place::Trash}) {
            c.place = p;
            QVERIFY2(!find(layout(c).bar, Id::Paste)->enabled, qPrintable(QString::number(int(p))));
        }
    }

    // ---- narrow window: the measured order of retreat (nwm-*-900/640/480 of the VM, an image selected in a plain folder) ----
    void narrowWindowRetreatsInTheMeasuredOrder() {
        Context c; c.selected = 1; c.allImages = c.rotatable = true;
        const auto bar = [&](int window) { c.width = window - kInvisibleBorders; return layout(c); };

        Layout l = bar(1440);
        QVERIFY(has(l.bar, Id::SetAsBackground) && has(l.bar, Id::RotateLeft) && has(l.bar, Id::RotateRight));
        QVERIFY(!l.sortAsSubmenu);

        l = bar(900);   // Definir / Girar leave first; the menu lists Definir, Girar esq., Girar dir. in that order
        QVERIFY(!has(l.bar, Id::SetAsBackground) && !has(l.bar, Id::RotateLeft));
        QVERIFY(has(l.bar, Id::Sort) && has(l.bar, Id::View) && has(l.bar, Id::Share) && has(l.bar, Id::Delete));
        QVERIFY(!l.sortAsSubmenu);
        QCOMPARE(l.overflow.size(), 3);
        QCOMPARE(int(l.overflow[0].id), int(Id::SetAsBackground));
        QCOMPARE(int(l.overflow[1].id), int(Id::RotateLeft));
        QCOMPARE(int(l.overflow[2].id), int(Id::RotateRight));

        l = bar(640);   // then Sort / View become submenus; Compartilhar and Delete stay
        QVERIFY(l.sortAsSubmenu && l.viewAsSubmenu);
        QVERIFY(!has(l.bar, Id::Sort) && !has(l.bar, Id::View));
        QVERIFY(has(l.bar, Id::Share) && has(l.bar, Id::Delete));
        QCOMPARE(int(l.overflow[0].id), int(Id::SetAsBackground));

        l = bar(480);   // New, Cut, Copy, Paste, Rename, ···, Details
        QStringList ids;
        for(const Button& b : l.bar) ids << QString::number(int(b.id));
        QCOMPARE(ids, (QStringList{QString::number(int(Id::New)), QString::number(int(Id::Cut)), QString::number(int(Id::Copy)), QString::number(int(Id::Paste)),
                                   QString::number(int(Id::Rename)), QString::number(int(Id::More)), QString::number(int(Id::Details))}));
    }
    void detailsAndMoreNeverLeave() {
        Context c; c.selected = 1; c.allImages = c.rotatable = true;
        for(int w : {1440, 900, 760, 640, 480, 300}) {
            c.width = w;
            const Layout l = layout(c);
            QVERIFY(has(l.bar, Id::More) && has(l.bar, Id::Details));
            QCOMPARE(int(l.bar.last().id), int(Id::Details));
            QVERIFY(find(l.bar, Id::New));
        }
    }
    // Whatever is selected and however wide the bar: what is in "···" is there because the next button in line does not fit, and a wider bar never shows less.
    void nothingIsInTheMoreMenuWhileThereIsRoomForIt_data() {
        QTest::addColumn<QString>("what");
        QTest::addColumn<bool>("appMetrics");
        for(const char* what : {"image", "gif", "zip", "iso", "bin", "bin-selection", "usb", "file", "home", "gallery-image"})
            for(const bool app : {false, true}) QTest::addRow("%s-%s", what, app ? "app" : "vm") << QString::fromLatin1(what) << app;
    }
    void nothingIsInTheMoreMenuWhileThereIsRoomForIt() {
        QFETCH(QString, what);
        QFETCH(bool, appMetrics);
        Context c;
        c.selected = 1;
        if(what == u"image"_s) c.allImages = c.rotatable = true;
        else if(what == u"gif"_s) c.allImages = true;
        else if(what == u"zip"_s) c.allArchives = true;
        else if(what == u"iso"_s) c.diskImage = true;
        else if(what == u"bin"_s) { c.place = Place::Trash; c.selected = 0; }
        else if(what == u"bin-selection"_s) c.place = Place::Trash;
        else if(what == u"usb"_s) { c.place = Place::Computer; c.drivesSelected = 1; c.ejectable = true; }
        else if(what == u"home"_s) c.place = Place::Home;
        else if(what == u"gallery-image"_s) { c.place = Place::Gallery; c.allImages = c.rotatable = true; }
        if(appMetrics) c.metrics = {8, 12, 0, 0, 5, 5, 0};
        const QList<Button> whole = layout(c).bar;
        const auto ids = [](const QList<Button>& l) { QList<int> out; for(const Button& b : l) out << int(b.id); return out; };
        // who leaves, in order: the group of the selection from the right, View, Sort, Delete, Share
        QList<int> line;
        for(int i = int(whole.size()) - 1; i >= 0; --i) if(isContextual(whole[i].id)) line << int(whole[i].id);
        line << int(Id::View) << int(Id::Sort) << int(Id::Delete) << int(Id::Share);
        int before = -1;
        for(int width = 300; width <= 2000; ++width) {
            c.width = width;
            const Layout l = layout(c);
            const QByteArray at = QByteArray::number(width);
            const int out = int(l.overflow.size());
            QVERIFY2(before < 0 || out <= before, at.constData());
            before = out;
            QList<int> gone = ids(l.overflow), expected = line.mid(0, out);
            std::sort(gone.begin(), gone.end()); std::sort(expected.begin(), expected.end());
            QCOMPARE(gone, expected);
            QCOMPARE(l.bar.size() + l.overflow.size(), whole.size());
            if(out < line.size()) QVERIFY2(requiredWidth(l.bar, c.metrics) <= width, at.constData());
            if(!out) continue;
            // one more button would not fit: the bar with the last one to leave put back in its place
            QList<Button> more;
            for(const Button& b : whole) if(has(l.bar, b.id) || int(b.id) == line[out - 1]) more << b;
            for(int i = 0; i + 1 < more.size(); ++i)   // Compartilhar, back without Excluir, is the one before the divider
                if(more[i].id == Id::Share && more[i + 1].id != Id::Delete && more[i + 1].id != Id::More) more[i].dividerAfter = true;
            const int need = requiredWidth(more, c.metrics);
            QVERIFY2(need > width, qPrintable(u"%1 px: %2 fits and is in the menu"_s.arg(width).arg(sourceText(Id(line[out - 1])))));
        }
        QCOMPARE(before, 0);   // everything is on a wide bar
    }
    void theMenuKeepsTheOrderOfTheBar() {
        Context c; c.selected = 1; c.allImages = c.rotatable = true;
        for(int width = 900; width < 1500; ++width) {
            c.width = width;
            const Layout l = layout(c);
            const QStringList all = {u"Definir como fundo de tela"_s, u"Girar para a esquerda"_s, u"Girar para a direita"_s};
            QStringList shown;
            for(const Button& b : l.bar) if(isContextual(b.id)) shown << b.text;
            QCOMPARE(shown + textsOf(l.overflow), all);
        }
    }
    void theIconButtonsGiveUpRoomOnlyWhenTheBarOfThePlaceNeedsIt() {
        Context c; c.selected = 1;
        const int need = requiredWidth(layout(c).bar);
        c.allImages = c.rotatable = true;                                   // what is selected does not count
        c.width = need; QVERIFY(!needsCompactPitch(c));
        c.width = need - 1; QVERIFY(needsCompactPitch(c));
        c.width = 0; QVERIFY(!needsCompactPitch(c));          // no opinion before the first layout
        c = Context(); c.place = Place::Trash; c.selected = 1;
        c.width = need; QVERIFY(!needsCompactPitch(c));
    }
    void aMeasuredWidthBelongsToTheMeasuredLabel() {
        for(Id id : {Id::New, Id::Sort, Id::View, Id::Details, Id::EmptyTrash, Id::RestoreAll, Id::RestoreSelected, Id::SetAsBackground, Id::RotateLeft, Id::RotateRight, Id::ExtractAll, Id::Eject})
            QVERIFY2(showsMeasuredText(id), qPrintable(sourceText(id)));
        struct Other : QTranslator {
            bool isEmpty() const override { return false; }
            QString translate(const char*, const char* s, const char*, int) const override { return qstrcmp(s, "Girar para a direita") ? QString() : u"Rotate right"_s; }
        } other;
        QCoreApplication::installTranslator(&other);
        const bool right = showsMeasuredText(Id::RotateRight), left = showsMeasuredText(Id::RotateLeft);
        QCoreApplication::removeTranslator(&other);
        QVERIFY(!right);
        QVERIFY(left);
    }
    void anUnlimitedWidthNeverOverflows() {
        Context c; c.place = Place::Trash; c.selected = 2;
        const Layout l = layout(c);
        QVERIFY(l.overflow.isEmpty());
    }
    void trashButtonsGoToTheMenuInTheirOwnOrderWhenNarrow() {
        Context c; c.place = Place::Trash; c.selected = 1; c.width = 900;
        const Layout l = layout(c);
        QCOMPARE(l.overflow.size(), 3);
        QCOMPARE(int(l.overflow[0].id), int(Id::EmptyTrash));
        QCOMPARE(int(l.overflow[1].id), int(Id::RestoreAll));
        QCOMPARE(int(l.overflow[2].id), int(Id::RestoreSelected));
    }
    void textsAreTheMeasuredPortugueseOnes() {
        QCOMPARE(sourceText(Id::EmptyTrash), u"Esvaziar Lixeira"_s);
        QCOMPARE(sourceText(Id::RestoreAll), u"Restaurar todos os itens"_s);
        QCOMPARE(sourceText(Id::RestoreSelected), u"Restaurar os itens selecionados"_s);
        QCOMPARE(sourceText(Id::SetAsBackground), u"Definir como fundo de tela"_s);
        QCOMPARE(sourceText(Id::RotateLeft), u"Girar para a esquerda"_s);
        QCOMPARE(sourceText(Id::RotateRight), u"Girar para a direita"_s);
        QCOMPARE(sourceText(Id::ExtractAll), u"Extrair tudo"_s);
        QCOMPARE(sourceText(Id::AddPhonePhotos), u"Adicionar fotos do telefone"_s);
        QCOMPARE(sourceText(Id::Collection), u"Coleção"_s);
        QCOMPARE(sourceText(Id::Filter), u"Filtro"_s);
    }

    // ---- wave 35: Ejetar ----
    void ejectFixtureIsTheMeasuredOne() {
        QFile f(QStringLiteral(COMMANDBAR_FIXTURE_DIR) + u"/eject-commandbar.json"_s);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex()), QString::fromLatin1(kEjectSha256));
        QCOMPARE(loadEject()[u"situacoes"_s].toObject().size(), 21);
    }
    void everyEjectCellMatches_data() {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QJsonObject>("cell");
        const QJsonObject all = loadEject()[u"situacoes"_s].toObject();
        for(auto it = all.begin(); it != all.end(); ++it) QTest::newRow(qPrintable(it.key())) << it.key() << it.value().toObject();
    }
    void everyEjectCellMatches() {
        QFETCH(QString, key);
        QFETCH(QJsonObject, cell);
        Context ctx;
        QVERIFY2(ejectContext(key, &ctx), qPrintable(key));
        const Layout lay = layout(ctx);
        const bool want = cell[u"ejetar"_s].toString().startsWith(u"barra"_s);
        QCOMPARE(has(lay.bar, Id::Eject), want);
        QVERIFY(!has(lay.overflow, Id::Eject));   // 1440 px: nothing leaves the bar
        const QJsonArray buttons = cell[u"botoes"_s].toArray();
        if(buttons.isEmpty()) return;             // (cd-empty/none: measured without the per-button list)
        QStringList texts, dividers; QList<int> widths;
        for(const QJsonValue& v : buttons) {
            const QJsonObject o = v.toObject();
            texts << o[u"texto"_s].toString();
            dividers << (o[u"separador_depois"_s].toBool() ? u"┃"_s : QString());
            widths << o[u"largura"_s].toInt();
        }
        QStringList gotDividers; QList<int> gotWidths;
        for(const Button& b : lay.bar) { gotDividers << (b.dividerAfter ? u"┃"_s : QString()); gotWidths << b.width; }
        QCOMPARE(textsOf(lay.bar), texts);                 // the order, Ejetar between View and ···
        // Ejetar is 79 wide in the VM; the user asked for 14 px more on its left (kEjectPaddingLeftAskedByUser): the ONE difference from the measured JSON, kept out of the fixture.
        for(int i = 0; i < lay.bar.size() && i < widths.size(); ++i) if(lay.bar[i].id == Id::Eject) { QCOMPARE(widths[i], kEjectMeasuredWidth); widths[i] += kEjectPaddingLeftAskedByUser; }
        QCOMPARE(gotWidths, widths);
        if(want) QVERIFY(find(lay.bar, Id::Eject)->enabled);   // always enabled when it exists
        // the dividers: after New, after Delete, after View and after Ejetar (the one before "···" without it is a separate always-there divider)
        for(int i = 0; i < lay.bar.size(); ++i) {
            if(lay.bar[i].id == Id::More) continue;        // the model's flag after "···" is the gap to Details
            // Without Ejetar the VM flags the divider before "···" after View; the model leaves that one to the bar (it is there in EVERY folder, the
            // chrome draws it, and the 79 cells of commandbar-by-folder.json do not flag it): here it must at least be measured as a divider.
            if(lay.bar[i].id == Id::View && !want) { QCOMPARE(dividers[i], u"┃"_s); continue; }
            QCOMPARE(gotDividers[i], dividers[i]);
        }
    }
    void ejectOptimizeAndFormatAreInTheMoreMenuOnlyForARemovableDisk_data() {
        QTest::addColumn<QString>("key");
        QTest::addColumn<bool>("measuredWithOptimizeFormatOnly");
        const QJsonObject all = loadEject()[u"situacoes"_s].toObject();
        for(auto it = all.begin(); it != all.end(); ++it) {
            const QJsonArray groups = it.value().toObject()[u"menu_mais_opcoes_1440"_s].toArray();
            bool optimizeFormat = false;
            for(const QJsonValue& g : groups) if(g.toArray() == QJsonArray{u"Otimizar"_s, u"Formatar"_s}) optimizeFormat = true;
            const QString nature = it.key().section(u'/', 0, 0);
            if(nature == u"c-root"_s || it.key() == u"pc/C"_s || it.key() == u"pc/rede"_s) continue;   // Limpeza / Otimizar for C: and a network drive: not implemented (documented)
            QTest::newRow(qPrintable(it.key())) << it.key() << optimizeFormat;
        }
    }
    void ejectOptimizeAndFormatAreInTheMoreMenuOnlyForARemovableDisk() {
        QFETCH(QString, key);
        QFETCH(bool, measuredWithOptimizeFormatOnly);
        Context ctx;
        QVERIFY(ejectContext(key, &ctx));
        QCOMPARE(layout(ctx).optimizeFormat, measuredWithOptimizeFormatOnly);
    }
    void narrowWindowEjectLeavesFirstBetween925And900() {
        const QJsonObject narrow = loadEject()[u"janela_estreita_barra"_s].toObject();
        const QHash<QString, QString> keys = {{u"pc-usb"_s, u"pc/usb"_s}, {u"usbroot-none"_s, u"usb-root/none"_s}, {u"pc-cd"_s, u"pc/cd"_s}};
        for(auto k = narrow.begin(); k != narrow.end(); ++k) {
            Context ctx;
            QVERIFY(ejectContext(keys.value(k.key()), &ctx));
            const QJsonObject widths = k.value().toObject();
            for(auto w = widths.begin(); w != widths.end(); ++w) {
                ctx.width = w.key().toInt() - kInvisibleBorders;
                const Layout lay = layout(ctx);
                QCOMPARE(has(lay.bar, Id::Eject), w.value().toObject()[u"ejetar_na_barra"_s].toBool());
                QStringList names;
                for(const QJsonValue& v : w.value().toObject()[u"botoes_na_barra"_s].toArray()) names << v.toString();
                QStringList got = textsOf(lay.bar);
                // "Compartilhar" and "Excluir" leave at 560/480 in the VM; this window never gets that narrow (minimum 760 px), the model does it for the tests
                QCOMPARE(got, names);
            }
        }
        Context ctx; QVERIFY(ejectContext(u"pc/usb"_s, &ctx));
        // The VM keeps Ejetar at a 925 px window (911 visible) and drops it at 900 (886). The 14 px of left padding the user asked for move that by 14 px here.
        const auto leavesBelow = [&ctx] { for(int width = 1400; width > 300; --width) { ctx.width = width; if(!has(layout(ctx).bar, Id::Eject)) return width + 1; } return 0; };
        const int ours = leavesBelow();
        ctx.widths[int(Id::Eject)] = kEjectMeasuredWidth;
        const int measured = leavesBelow();
        QVERIFY2(measured > 900 - kInvisibleBorders && measured <= 925 - kInvisibleBorders, qPrintable(QString::number(measured)));
        QCOMPARE(ours, measured + 14);
        ctx.width = 900 - kInvisibleBorders;
        const Layout lay = layout(ctx);
        QCOMPARE(int(lay.overflow.value(0).id), int(Id::Eject));   // the first entry of "···"
        QVERIFY(!lay.sortAsSubmenu);
        ctx.width = 640 - kInvisibleBorders;
        const Layout narrow640 = layout(ctx);
        QVERIFY(narrow640.sortAsSubmenu && narrow640.viewAsSubmenu);                  // 'Sort › · View › · Ejetar'
        QCOMPARE(int(narrow640.overflow.value(0).id), int(Id::Eject));
        QVERIFY(narrow640.optimizeFormat);                                           // Otimizar / Formatar stay in "···" when Ejetar leaves
    }
    // ---- the rule, named ----
    void ejetarNeedsExactlyOneEjectableDriveInEsteComputador() {
        Context c; c.place = Place::Computer; c.ejectable = true; c.selected = c.drivesSelected = 1;
        QVERIFY(has(layout(c).bar, Id::Eject));
        c.selected = c.drivesSelected = 2;
        QVERIFY(!has(layout(c).bar, Id::Eject));
        c.selected = c.drivesSelected = 1; c.ejectable = false;
        QVERIFY(!has(layout(c).bar, Id::Eject));     // the system disk, a network drive
        c.selected = c.drivesSelected = 0; c.ejectable = true;
        QVERIFY(!has(layout(c).bar, Id::Eject));
    }
    void ejetarIsOnlyInTheRootOfTheDriveWithNothingSelected() {
        Context c; c.place = Place::Folder; c.ejectable = true; c.atMediaRoot = true;
        QVERIFY(has(layout(c).bar, Id::Eject));
        c.selected = 1;
        QVERIFY(!has(layout(c).bar, Id::Eject));
        c.selected = 0; c.atMediaRoot = false;       // a sub-folder
        QVERIFY(!has(layout(c).bar, Id::Eject));
        c.atMediaRoot = true; c.ejectable = false;   // the root of the system disk / of a network share
        QVERIFY(!has(layout(c).bar, Id::Eject));
        for(Place p : {Place::Home, Place::Gallery, Place::Network, Place::Trash}) {
            c.place = p; c.ejectable = true; c.atMediaRoot = true;
            QVERIFY2(!has(layout(c).bar, Id::Eject), qPrintable(QString::number(int(p))));
        }
    }
    void ejetarTextAndTooltipSource() {
        QCOMPARE(sourceText(Id::Eject), u"Ejetar"_s);
        QCOMPARE(measuredWidth(Id::Eject), 79 + 14);   // the VM's 79 + the 14 px of left padding the user asked for (not read from the constant: this pins the request)
        QVERIFY(!hasMenu(Id::Eject));                // Invoke only: no arrow
    }
};

QTEST_MAIN(TestCommandBarModel)
#include "tst_commandbarmodel.moc"
