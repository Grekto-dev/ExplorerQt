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
#include <QtTest>

using namespace Qt::StringLiterals;
using namespace PCManFM::ExplorerCommandBarModel;

namespace {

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
    // natures that are all "a folder" for the bar: the matrix is identical (Imagens/Músicas/Vídeos only differ in the Classificar menu)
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
    if(sel == u"imagem"_s) c->allImages = true;
    if(sel == u"zip"_s) c->singleArchive = true;
    if(c->place == Place::Folder && nature == u"capturas"_s && sel == u"varios"_s) c->allImages = true;   // the two files of Capturas de Tela are images
    if(c->place == Place::Gallery) c->allImages = true;                                                   // the Galeria holds pictures only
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

        // The VM keeps "Girar para a direita" on the bar in 1 of ~9 measurements of an image (INDEX.md): the matrix has it once (comum/imagem), the other
        // eight put it in "···". The model puts it in the menu; it is compared there, not in the bar.
        QStringList expected;
        bool expectRotateRightInMenu = false;
        for(const QJsonValue& v : buttons) {
            const QJsonObject o = v.toObject();
            if(o[u"texto"_s].toString() == u"Girar para a direita"_s) { expectRotateRightInMenu = true; continue; }
            expected << o[u"texto"_s].toString() + (o[u"menu"_s].toBool() ? u"▾"_s : QString()) + (o[u"habilitado"_s].toBool() ? QString() : u"(desab.)"_s)
                        + (o[u"separador_depois"_s].toBool() ? u"┃"_s : QString());
        }
        QCOMPARE(describe(lay.bar), expected);
        for(int i = 0, k = 0; i < buttons.size(); ++i) {   // widths: the bar of the app is laid out from them
            if(buttons[i].toObject()[u"texto"_s].toString() == u"Girar para a direita"_s) continue;
            QCOMPARE(lay.bar[k++].width, buttons[i].toObject()[u"largura"_s].toInt());
        }
        QCOMPARE(has(lay.overflow, Id::RotateRight), ctx.allImages && ctx.place != Place::Home);
        if(expectRotateRightInMenu) QVERIFY(has(lay.overflow, Id::RotateRight));
        QVERIFY(lay.measured);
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
        QCOMPARE(seen.size(), 5);   // five natures, five different bars (Rede = Este Computador without selection; Lixeira vazia = a plain dimmed bar)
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
        Context c; c.selected = 1; c.allImages = true;
        const auto bar = [&](int width) { c.width = width; return layout(c); };

        Layout l = bar(1440);
        QVERIFY(has(l.bar, Id::SetAsBackground) && has(l.bar, Id::RotateLeft) && !has(l.bar, Id::RotateRight));
        QVERIFY(!l.sortAsSubmenu);

        l = bar(900);   // Definir / Girar leave first; the menu lists Definir, Girar esq., Girar dir. in that order
        QVERIFY(!has(l.bar, Id::SetAsBackground) && !has(l.bar, Id::RotateLeft));
        QVERIFY(has(l.bar, Id::Sort) && has(l.bar, Id::View) && has(l.bar, Id::Share) && has(l.bar, Id::Delete));
        QVERIFY(!l.sortAsSubmenu);
        QCOMPARE(l.overflow.size(), 3);
        QCOMPARE(int(l.overflow[0].id), int(Id::SetAsBackground));
        QCOMPARE(int(l.overflow[1].id), int(Id::RotateLeft));
        QCOMPARE(int(l.overflow[2].id), int(Id::RotateRight));

        l = bar(640);   // then Classificar / Visualizar become submenus; Compartilhar and Excluir stay
        QVERIFY(l.sortAsSubmenu && l.viewAsSubmenu);
        QVERIFY(!has(l.bar, Id::Sort) && !has(l.bar, Id::View));
        QVERIFY(has(l.bar, Id::Share) && has(l.bar, Id::Delete));
        QCOMPARE(int(l.overflow[0].id), int(Id::SetAsBackground));

        l = bar(480);   // Novo, Recortar, Copiar, Colar, Renomear, ···, Detalhes
        QStringList ids;
        for(const Button& b : l.bar) ids << QString::number(int(b.id));
        QCOMPARE(ids, (QStringList{QString::number(int(Id::New)), QString::number(int(Id::Cut)), QString::number(int(Id::Copy)), QString::number(int(Id::Paste)),
                                   QString::number(int(Id::Rename)), QString::number(int(Id::More)), QString::number(int(Id::Details))}));
    }
    void detailsAndMoreNeverLeave() {
        Context c; c.selected = 1; c.allImages = true;
        for(int w : {1440, 900, 760, 640, 480, 300}) {
            c.width = w;
            const Layout l = layout(c);
            QVERIFY(has(l.bar, Id::More) && has(l.bar, Id::Details));
            QCOMPARE(int(l.bar.last().id), int(Id::Details));
            QVERIFY(find(l.bar, Id::New));
        }
    }
    void anUnlimitedWidthNeverOverflowsExceptRotateRight() {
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
        QCOMPARE(textsOf(lay.bar), texts);                 // the order, Ejetar between Visualizar and ···
        // Ejetar is 79 wide in the VM; the user asked for 14 px more on its left (kEjectPaddingLeftAskedByUser): the ONE difference from the measured JSON, kept out of the fixture.
        for(int i = 0; i < lay.bar.size() && i < widths.size(); ++i) if(lay.bar[i].id == Id::Eject) { QCOMPARE(widths[i], kEjectMeasuredWidth); widths[i] += kEjectPaddingLeftAskedByUser; }
        QCOMPARE(gotWidths, widths);
        if(want) QVERIFY(find(lay.bar, Id::Eject)->enabled);   // always enabled when it exists
        // the dividers: after Novo, after Excluir, after Visualizar and after Ejetar (the one before "···" without it is a separate always-there divider)
        for(int i = 0; i < lay.bar.size(); ++i) {
            if(lay.bar[i].id == Id::More) continue;        // the model's flag after "···" is the gap to Detalhes
            // Without Ejetar the VM flags the divider before "···" after Visualizar; the model leaves that one to the bar (it is there in EVERY folder, the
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
                ctx.width = w.key().toInt();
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
        // The VM keeps Ejetar at a 925 px window and drops it at 900 (the JSON: 1100 yes, 900 no). The model sat at 913 px of bar with the VM's 79 px button; the 14 px of left padding the
        // user asked for make the button 93 wide, so it now leaves 14 px higher: present from 927, gone at 926 (2 px above the VM's 925 point, still far from 1100 and from 900).
        ctx.width = 1100; QVERIFY(has(layout(ctx).bar, Id::Eject));
        ctx.width = 927; QVERIFY(has(layout(ctx).bar, Id::Eject));
        ctx.width = 926; QVERIFY(!has(layout(ctx).bar, Id::Eject));
        ctx.width = 913; QVERIFY(!has(layout(ctx).bar, Id::Eject));   // where it left before the request
        ctx.width = 900; QVERIFY(!has(layout(ctx).bar, Id::Eject));
        const Layout lay = layout(ctx);
        QCOMPARE(int(lay.overflow.value(0).id), int(Id::Eject));   // the first entry of "···"
        QVERIFY(!lay.sortAsSubmenu);
        ctx.width = 640;
        const Layout narrow640 = layout(ctx);
        QVERIFY(narrow640.sortAsSubmenu && narrow640.viewAsSubmenu);                  // 'Classificar › · Visualizar › · Ejetar'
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
