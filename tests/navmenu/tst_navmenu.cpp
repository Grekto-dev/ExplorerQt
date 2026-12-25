// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 8 item 5: the navigation-pane context menu tables. The scenes below are typed from .state/p8/ref/REPORT.md §3.2/§3.3 (rows,
// order, separators, heights, access keys), independently of the tables in explorernavmenu.cpp.
#include "appcatalogue.h"
#include "explorercontextmenu.h"
#include "explorernavmenu.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include <QAction>
#include <algorithm>
#include <QApplication>
#include <QDir>
#include <QFont>
#include <QMenu>
#include <QToolButton>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace PCManFM;
namespace NM = PCManFM::ExplorerNavMenu;
using K = NM::Kind;
using C = NM::Cmd;

namespace {
QStringList rowsOf(const char* text) {       // "a, b | c" -> {"a","b","-","c"}
    QStringList out;
    for(const QString& group : QString::fromUtf8(text).split(QLatin1Char('|'))) {
        if(!out.isEmpty()) out << QStringLiteral("-");
        for(const QString& r : group.split(QStringLiteral(", "))) if(!r.trimmed().isEmpty()) out << r.trimmed();
    }
    return out;
}
QStringList withoutDefender(QStringList l) {   // the Windows menu shows it only now and then; collapse the separators it leaves
    l.removeAll(QStringLiteral("Verificar com o Microsoft Defender..."));
    QStringList out;
    for(const QString& s : std::as_const(l)) { if(s == QLatin1String("-") && (out.isEmpty() || out.last() == QLatin1String("-"))) continue; out << s; }
    while(!out.isEmpty() && out.last() == QLatin1String("-")) out.removeLast();
    return out;
}
QStringList windowsTexts(const NM::Context& ctx) {
    QStringList out;
    for(C c : NM::windowsRows(ctx)) out << (c == C::Sep ? QStringLiteral("-") : NM::plain(NM::windowsText(c, ctx)));
    return out;
}
QStringList appTexts(const NM::Context& ctx) {
    QStringList out;
    for(const NM::Entry& e : NM::entries(ctx)) out << (e.isSeparator() ? QStringLiteral("-") : NM::plain(e.text));
    return out;
}
NM::Context ctxOf(K kind, bool shift = false) { NM::Context c; c.kind = kind; c.shift = shift; return c; }
// Everything this app can do for a mounted local folder in the tree
NM::Context fullFolder(K kind, bool shift = false) {
    NM::Context c = ctxOf(kind, shift);
    c.native = c.pinnable = c.currentFolderPinnable = c.terminalConfigured = true;
    return c;
}
}  // namespace

class NavMenuTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // ---- the Windows tables, row for row (REPORT §3.3) ----
    void windowsTablesAreTheMeasuredOnes_data() {
        QTest::addColumn<int>("kind"); QTest::addColumn<bool>("shift"); QTest::addColumn<bool>("children"); QTest::addColumn<QString>("rows");
        QTest::addColumn<int>("height");   // REPORT §3.2 (a +24 means the intermittent Defender row was open in that capture)
        const auto add = [](const char* n, K k, bool sh, bool ch, const char* rows, int h) { QTest::newRow(n) << int(k) << sh << ch << QString::fromUtf8(rows) << h; };
        add("inicio", K::Home, false, false, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar pasta atual em Acesso rápido, Fixar em Iniciar", 137);
        add("inicio-shift", K::Home, true, false, "Expandir | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Fixar pasta atual em Acesso rápido, Fixar em Iniciar", 161);
        add("galeria", K::Gallery, false, false, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Fixar em Iniciar | Conceder acesso a", 168);
        add("galeria-shift", K::Gallery, true, false, "Expandir | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Fixar em Iniciar | Conceder acesso a", 192);
        add("downloads", K::PinnedFolder, false, false, "Expandir | Desafixar do Acesso rápido, Abrir em nova guia, Abrir em nova janela, Abrir no Terminal | Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Copiar | Novo | Propriedades", 388);
        add("downloads-shift", K::PinnedFolder, true, false, "Expandir | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Abrir no Terminal, Abrir janela do PowerShell aqui, Verificar com o Microsoft Defender... | Desafixar do Acesso rápido, Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Copiar | Novo | Propriedades", 460);
        add("capturas", K::FrequentFolder, false, false, "Expandir | Remover do Acesso rápido, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Abrir no Terminal | Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Copiar | Novo | Propriedades", 412);
        add("capturas-shift", K::FrequentFolder, true, false, "Expandir | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Abrir no Terminal, Abrir janela do PowerShell aqui | Remover do Acesso rápido, Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Copiar | Novo | Propriedades", 460);
        add("tree-usuarios", K::TreeFolder, false, true, "Expandir | Abrir no Terminal, Verificar com o Microsoft Defender... | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Recortar, Copiar | Excluir | Novo | Propriedades", 467);
        add("tree-oem", K::TreeFolder, false, false, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Abrir no Terminal | Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Recortar, Copiar | Excluir, Renomear | Novo | Propriedades", 467);
        add("userfolder", K::UserFolder, false, false, "Expandir | Abrir no Terminal, Verificar com o Microsoft Defender... | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Conceder acesso a, Restaurar versões anteriores, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho | Enviar para | Copiar | Excluir | Novo", 412);
        add("este-computador", K::Computer, false, true, "Expandir | Gerenciar, Fixar em Iniciar, Mapear unidade de rede..., Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Desconectar unidade de rede... | Adicionar um local de rede | Excluir, Renomear | Propriedades", 326);
        add("este-computador-shift", K::Computer, true, true, "Expandir | Gerenciar, Fixar em Iniciar, Mapear unidade de rede..., Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Desconectar unidade de rede... | Adicionar um local de rede | Excluir, Renomear | Propriedades", 350);
        add("c", K::LocalDrive, false, true, "Expandir | Ligar BitLocker, Fixar no Acesso rápido, Verificar com o Microsoft Defender... | Abrir em nova guia, Abrir em nova janela, Conceder acesso a, Restaurar versões anteriores, Fixar em Iniciar, Formatar... | Abrir no Terminal | Copiar | Renomear | Novo | Propriedades", 419);
        add("c-shift", K::LocalDrive, true, true, "Expandir | Ligar BitLocker, Fixar no Acesso rápido, Abrir janela do PowerShell aqui, Verificar com o Microsoft Defender... | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Conceder acesso a, Restaurar versões anteriores, Fixar em Iniciar, Formatar... | Abrir no Terminal | Copiar | Renomear | Novo | Propriedades", 467);
        add("cd", K::OpticalDrive, false, true, "Expandir | Fixar no Acesso rápido, Verificar com o Microsoft Defender... | Abrir em nova guia, Abrir em nova janela, Conceder acesso a, Fixar em Iniciar, Ejetar | Abrir no Terminal | Copiar | Propriedades", 309);
        add("cd-shift", K::OpticalDrive, true, true, "Expandir | Fixar no Acesso rápido, Abrir janela do PowerShell aqui | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Conceder acesso a, Fixar em Iniciar, Ejetar | Abrir no Terminal | Copiar | Propriedades", 357);
        add("unidade-de-rede", K::NetworkDrive, false, true, "Expandir | Fixar no Acesso rápido, Restaurar versões anteriores, Abrir em nova guia, Abrir em nova janela, Fixar em Iniciar, Desconectar-se | Abrir no Terminal | Copiar | Renomear | Novo | Propriedades", 364);
        add("unidade-de-rede-shift", K::NetworkDrive, true, true, "Expandir | Fixar no Acesso rápido, Abrir janela do PowerShell aqui, Verificar com o Microsoft Defender..., Restaurar versões anteriores, Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Fixar em Iniciar, Desconectar-se | Abrir no Terminal | Copiar | Renomear | Novo | Propriedades", 412);
        add("rede", K::Network, false, true, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Fixar em Iniciar, Mapear unidade de rede..., Desconectar unidade de rede... | Excluir | Propriedades", 247);
        add("rede-shift", K::Network, true, true, "Expandir | Abrir em novo processo, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Fixar em Iniciar, Mapear unidade de rede..., Desconectar unidade de rede... | Excluir | Propriedades", 271);
        add("lixeira", K::Trash, false, false, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Esvaziar Lixeira, Fixar em Iniciar | Renomear | Propriedades", 223);
        add("bibliotecas", K::LibraryRoot, false, true, "Expandir | Restaurar bibliotecas padrão | Fixar em Iniciar | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido | Copiar | Novo", 237);
        add("biblioteca", K::Library, false, true, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido | Conceder acesso a, Não mostrar no painel de navegação, Fixar em Iniciar | Enviar para | Copiar | Excluir, Renomear | Novo | Propriedades", 371);
        add("fundo", K::Background, false, false, "Mostrar bibliotecas, Expandir todas as pastas, Expandir para pasta atual", 82);
    }
    void windowsTablesAreTheMeasuredOnes() {
        QFETCH(int, kind); QFETCH(bool, shift); QFETCH(bool, children); QFETCH(QString, rows); QFETCH(int, height);
        NM::Context ctx = ctxOf(K(kind), shift); ctx.hasChildren = children; ctx.pinned = K(kind) == K::PinnedFolder;   // a pinned folder is pinned: Desafixar
        const QStringList want = rowsOf(rows.toUtf8().constData());
        // the table as measured; the Defender row is intermittent on Windows, so it is compared after removing it on both sides
        QCOMPARE(withoutDefender(windowsTexts(ctx)), withoutDefender(want));
        // the heights of the captures (24 px rows, 7 px separators, +10) reconcile with the rows, give or take the intermittent row
        const int mine = NM::windowsHeight(NM::windowsRows(ctx));
        QVERIFY2(mine == height || mine + 24 == height || mine == height + 24, qPrintable(QStringLiteral("height %1 vs capture %2").arg(mine).arg(height)));
    }
    void shiftWithoutACaptureKeepsThePlainTable() {
        for(K k : {K::TreeFolder, K::UserFolder, K::Trash, K::Library, K::LibraryRoot, K::Background}) {
            NM::Context a = ctxOf(k), b = ctxOf(k, true); a.hasChildren = b.hasChildren = true;
            QCOMPARE(NM::windowsRows(a), NM::windowsRows(b));
        }
    }
    // W7R-09: the rows the app SHOWS (after the omissions) have one access key each in a menu, in pt-BR and in English, for every node type, Shift or
    // not and every state flag. The measured Windows tables (windowsText) keep Windows' own keys, which repeat some letters: Alt+key cycles there.
    static QChar keyOf(const QString& text) {
        for(int i = 0; i + 1 < text.size(); ++i) {
            if(text.at(i) != QLatin1Char('&')) continue;
            if(text.at(i + 1) == QLatin1Char('&')) { ++i; continue; }
            return QString(text.at(i + 1)).normalized(QString::NormalizationForm_D).at(0).toLower();
        }
        return QChar();
    }
    void accessKeysAreUniqueInEveryMenuTheAppShows() {
        QStringList report;
        for(const QString& locale : {QString(), QStringLiteral("en")}) {
            AppCatalogue catalogue(locale);
            QVERIFY2(catalogue.ok(), qPrintable(locale));
            QSet<QString> seen; int menus = 0;
            for(int kind = int(K::Home); kind <= int(K::Background); ++kind)
                for(int shift = 0; shift < 2; ++shift)
                    for(int bits = 0; bits < (1 << 12); ++bits) {
                        NM::Context c = ctxOf(K(kind), shift);
                        c.hasChildren = bits & 1; c.expanded = bits & 2; c.pinned = bits & 4; c.openable = bits & 8; c.native = bits & 16; c.pinnable = bits & 32;
                        c.currentFolderPinnable = bits & 64; c.terminalConfigured = bits & 128; c.unmounted = bits & 256; c.removable = bits & 512;
                        c.canEject = bits & 1024; c.canDisconnect = bits & 2048;
                        QStringList texts;
                        for(const NM::Entry& e : NM::entries(c)) if(!e.isSeparator()) texts << e.text;
                        const QString signature = texts.join(QLatin1Char('|'));
                        if(seen.contains(signature)) continue;
                        seen.insert(signature); ++menus;
                        QHash<QChar, QString> byKey;
                        for(const QString& t : std::as_const(texts)) {
                            const QChar k = keyOf(t);
                            if(k.isNull()) continue;
                            if(byKey.contains(k)) { report << QStringLiteral("%1 kind %2%3: '%4' in \"%5\" and \"%6\"").arg(locale.isEmpty() ? QStringLiteral("pt_BR") : locale).arg(kind).arg(shift ? QStringLiteral(" +Shift") : QString()).arg(k).arg(byKey.value(k), t); break; }
                            byKey.insert(k, t);
                        }
                    }
            QVERIFY2(menus > 40, qPrintable(QString::number(menus)));
        }
        report.removeDuplicates();
        QVERIFY2(report.isEmpty(), qPrintable(QString::number(report.size()) + QStringLiteral(" menus with a repeated access key, e.g.\n") + report.mid(0, 12).join(QLatin1Char('\n'))));
    }
    void accessKeysAreTheWindowsOnes() {
        const QList<QPair<C, QChar>> keys{{C::NewProcess, QLatin1Char('p')}, {C::NewTab, QLatin1Char('g')}, {C::NewWindow, QLatin1Char('e')}, {C::Pin, QLatin1Char('a')},
            {C::RemoveFrequent, QLatin1Char('v')}, {C::Terminal, QLatin1Char('t')}, {C::PowerShell, QLatin1Char('s')}, {C::BitLocker, QLatin1Char('k')}, {C::Grant, QLatin1Char('c')},
            {C::RestoreVersions, QLatin1Char('u')}, {C::IncludeLibrary, QLatin1Char('i')}, {C::PinToStart, QLatin1Char('f')}, {C::CopyPath, QLatin1Char('i')}, {C::SendTo, QLatin1Char('n')},
            {C::Cut, QLatin1Char('o')}, {C::Copy, QLatin1Char('c')}, {C::Delete, QLatin1Char('x')}, {C::Rename, QLatin1Char('r')}, {C::New, QLatin1Char('v')}, {C::Properties, QLatin1Char('p')},
            {C::Format, QLatin1Char('t')}, {C::Eject, QLatin1Char('e')}, {C::Disconnect, QLatin1Char('d')}, {C::Manage, QLatin1Char('g')}, {C::MapDrive, QLatin1Char('n')},
            {C::DisconnectDrive, QLatin1Char('c')}, {C::AddNetworkPlace, QLatin1Char('m')}, {C::EmptyTrash, QLatin1Char('s')}, {C::RestoreLibraries, QLatin1Char('r')},
            {C::ShowLibraries, QLatin1Char('b')}, {C::ExpandAll, QLatin1Char('a')}, {C::ExpandToCurrent, QLatin1Char('u')}};
        const auto key = [](const QString& t) { const int i = t.indexOf(QLatin1Char('&')); return i >= 0 && i + 1 < t.size() ? t.at(i + 1).toLower() : QChar(); };
        for(const auto& [cmd, k] : keys) QVERIFY2(key(NM::windowsText(cmd, ctxOf(K::TreeFolder))) == k, qPrintable(QString::number(int(cmd))));
        NM::Context open = ctxOf(K::Computer); open.expanded = false;
        QCOMPARE(key(NM::windowsText(C::Expand, open)), QLatin1Char('d'));
        open.expanded = true;
        QCOMPARE(key(NM::windowsText(C::Expand, open)), QLatin1Char('h'));
        NM::Context pinned = ctxOf(K::PinnedFolder); pinned.pinned = true;
        QCOMPARE(NM::plain(NM::windowsText(C::Pin, pinned)), QStringLiteral("Desafixar do Acesso rápido"));
        QCOMPARE(key(NM::windowsText(C::Pin, pinned)), QLatin1Char('a'));
    }

    // The access key of EVERY row of every captured scene, per node type (REPORT §3.3 "[x]"; "-" = the row has none, e.g. "Fixar no Acesso
    // rápido" on C:, on a CD and on a network drive, and "Fixar pasta atual em Acesso rápido" on Início). One char per row, Defender and the
    // separators left out (the first row is Expandir "d"/Recolher "h": the context is the collapsed one). Typed from the REPORT scenes.
    void accessKeysOfEveryCapturedSceneAreTheReportOnes_data() {
        QTest::addColumn<int>("kind"); QTest::addColumn<bool>("shift"); QTest::addColumn<QString>("keys");
        const auto add = [](const char* n, K k, bool sh, const char* keys) { QTest::newRow(n) << int(k) << sh << QString::fromLatin1(keys); };
        add("inicio", K::Home, false, "dge-f");
        add("inicio-shift", K::Home, true, "dpge-f");
        add("galeria", K::Gallery, false, "dgeafc");
        add("galeria-shift", K::Gallery, true, "dpgeafc");
        add("downloads", K::PinnedFolder, false, "dagetcuifincvp");
        add("downloads-shift", K::PinnedFolder, true, "dpgetsacuifincvp");
        add("capturas", K::FrequentFolder, false, "dvgeatcuifincvp");
        add("capturas-shift", K::FrequentFolder, true, "dpgeatsvcuifincvp");
        add("tree-usuarios", K::TreeFolder, false, "dtgeacuifinocxvp");
        add("userfolder", K::UserFolder, false, "dtgeacuifincxv");
        add("este-computador", K::Computer, false, "dgfngeacmxrp");
        add("este-computador-shift", K::Computer, true, "dgfnpgeacmxrp");
        add("c", K::LocalDrive, false, "dk-gecufttcrvp");
        add("c-shift", K::LocalDrive, true, "dk-spgecufttcrvp");
        add("cd", K::OpticalDrive, false, "d-gecfetcp");
        add("cd-shift", K::OpticalDrive, true, "d-spgecfetcp");
        add("unidade-de-rede", K::NetworkDrive, false, "d-ugefdtcrvp");
        add("unidade-de-rede-shift", K::NetworkDrive, true, "d-supgefdtcrvp");
        add("rede", K::Network, false, "dgeafncxp");
        add("rede-shift", K::Network, true, "dpgeafncxp");
        add("lixeira", K::Trash, false, "dgeasfrp");
        add("bibliotecas", K::LibraryRoot, false, "drfgeacv");
        add("biblioteca", K::Library, false, "dgeac-fncxrvp");
    }
    void accessKeysOfEveryCapturedSceneAreTheReportOnes() {
        QFETCH(int, kind); QFETCH(bool, shift); QFETCH(QString, keys);
        NM::Context ctx = ctxOf(K(kind), shift); ctx.hasChildren = true;
        QString got;
        for(C c : NM::windowsRows(ctx)) {
            if(c == C::Sep || c == C::Defender) continue;
            const QString t = NM::windowsText(c, ctx);
            const int i = t.indexOf(QLatin1Char('&'));
            got += i >= 0 && i + 1 < t.size() ? t.at(i + 1).toLower() : QLatin1Char('-');
        }
        QCOMPARE(got, keys);
    }
    void aPinnedDriveOfEveryKindKeepsDesafixarWithItsKey() {
        // the key-less spelling is only for "Fixar no Acesso rápido" of the three drive kinds; "Desafixar" (never captured on a drive) keeps &A
        for(K k : {K::LocalDrive, K::OpticalDrive, K::NetworkDrive}) {
            NM::Context c = ctxOf(k); c.pinned = false;
            QVERIFY(!NM::windowsText(C::Pin, c).contains(QLatin1Char('&')));
            QCOMPARE(NM::plain(NM::windowsText(C::Pin, c)), QStringLiteral("Fixar no Acesso rápido"));
            c.pinned = true;
            QVERIFY(NM::windowsText(C::Pin, c).contains(QStringLiteral("&Acesso")));
        }
    }

    // ---- what the app shows: only what it can really do, nothing invented ----
    void everyWindowsRowIsShownOrOmittedWithAReason_data() {
        QTest::addColumn<int>("kind"); QTest::addColumn<bool>("shift");
        for(int k = 0; k <= int(K::Background); ++k) for(bool sh : {false, true}) QTest::newRow(qPrintable(QStringLiteral("%1%2").arg(k).arg(sh ? QStringLiteral("s") : QString()))) << k << sh;
    }
    void everyWindowsRowIsShownOrOmittedWithAReason() {
        QFETCH(int, kind); QFETCH(bool, shift);
        NM::Context ctx = fullFolder(K(kind), shift); ctx.hasChildren = true; ctx.canEject = ctx.canDisconnect = true;
        const QList<C> rows = NM::windowsRows(ctx);
        int named = 0; for(C c : rows) if(c != C::Sep) ++named;
        const QList<NM::Entry> shown = NM::entries(ctx);
        int shownRows = 0; for(const NM::Entry& e : shown) if(!e.isSeparator()) ++shownRows;
        QCOMPARE(shownRows + int(NM::omitted(ctx).size()), named);      // every row of the Windows table is shown or listed as omitted
        for(const NM::Omitted& o : NM::omitted(ctx)) { QVERIFY(!o.reason.isEmpty()); QVERIFY(!o.label.isEmpty()); }
    }
    void windowsOnlyFeaturesAreOmittedNeverFaked() {
        NM::Context ctx = fullFolder(K::PinnedFolder, true); ctx.pinned = true;
        const QStringList shown = appTexts(ctx);
        for(const char* gone : {"Fixar em Iniciar", "Conceder acesso a", "Restaurar versões anteriores", "Incluir na biblioteca", "Verificar com o Microsoft Defender...",
                                "Abrir em novo processo", "Abrir janela do PowerShell aqui", "Gerenciar", "Mapear unidade de rede...", "Ligar BitLocker", "Formatar..."})
            QVERIFY2(!shown.contains(QString::fromUtf8(gone)), gone);
        QStringList whyLabels; for(const NM::Omitted& o : NM::omitted(ctx)) whyLabels << o.label;
        QVERIFY(whyLabels.contains(QStringLiteral("Fixar em Iniciar")) && whyLabels.contains(QStringLiteral("Abrir em novo processo")));
        for(K k : {K::Computer, K::LocalDrive, K::Network}) {
            NM::Context c = fullFolder(k); QStringList om; for(const NM::Omitted& o : NM::omitted(c)) om << o.label;
            QVERIFY(om.contains(QStringLiteral("Fixar em Iniciar")));
            QVERIFY(!appTexts(c).contains(QStringLiteral("Fixar em Iniciar")));
        }
        QStringList om; for(const NM::Omitted& o : NM::omitted(fullFolder(K::Computer))) om << o.label;
        for(const char* l : {"Gerenciar", "Mapear unidade de rede...", "Desconectar unidade de rede..."}) QVERIFY2(om.contains(QString::fromUtf8(l)), l);
        om.clear(); for(const NM::Omitted& o : NM::omitted(fullFolder(K::LocalDrive))) om << o.label;
        for(const char* l : {"Ligar BitLocker", "Formatar...", "Verificar com o Microsoft Defender..."}) QVERIFY2(om.contains(QString::fromUtf8(l)), l);
    }
    void appTablesPerNodeType() {
        const auto check = [](const char* name, NM::Context c, const char* want) { QCOMPARE(appTexts(c), rowsOf(want)); Q_UNUSED(name); };
        NM::Context home = fullFolder(K::Home);
        check("home", home, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar pasta atual em Acesso rápido");
        NM::Context homeNoCurrent = home; homeNoCurrent.currentFolderPinnable = false;
        check("home sem pasta atual local", homeNoCurrent, "Expandir | Abrir em nova guia, Abrir em nova janela");
        NM::Context gallery = ctxOf(K::Gallery);
        check("galeria", gallery, "Expandir | Abrir em nova guia, Abrir em nova janela");
        NM::Context pinned = fullFolder(K::PinnedFolder); pinned.pinned = true;
        check("fixada", pinned, "Expandir | Desafixar do Acesso rápido, Abrir em nova guia, Abrir em nova janela, Abrir no Terminal | Copiar como caminho | Enviar para | Copiar | Novo | Propriedades");
        NM::Context pinnedShift = pinned; pinnedShift.shift = true;
        check("fixada shift", pinnedShift, "Expandir | Abrir em nova guia, Abrir em nova janela, Abrir no Terminal | Desafixar do Acesso rápido, Copiar como caminho | Enviar para | Copiar | Novo | Propriedades");
        NM::Context frequent = fullFolder(K::FrequentFolder);
        check("frequente", frequent, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Abrir no Terminal | Copiar como caminho | Enviar para | Copiar | Novo | Propriedades");
        NM::Context tree = fullFolder(K::TreeFolder); tree.hasChildren = true;
        check("árvore com subpastas", tree, "Expandir | Abrir no Terminal | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Copiar como caminho | Enviar para | Recortar, Copiar | Excluir | Novo | Propriedades");
    }
    void appTablesPerNodeType2() {
        const auto check = [](NM::Context c, const char* want) { QCOMPARE(appTexts(c), rowsOf(want)); };
        NM::Context leaf = fullFolder(K::TreeFolder);
        check(leaf, "Expandir | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Abrir no Terminal | Copiar como caminho | Enviar para | Recortar, Copiar | Excluir, Renomear | Novo | Propriedades");
        check(fullFolder(K::UserFolder), "Expandir | Abrir no Terminal | Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Copiar como caminho | Enviar para | Copiar | Novo");
        NM::Context pc = ctxOf(K::Computer); pc.hasChildren = true;
        check(pc, "Expandir | Abrir em nova guia, Abrir em nova janela | Adicionar um local de rede");
        pc.expanded = true;
        check(pc, "Recolher | Abrir em nova guia, Abrir em nova janela | Adicionar um local de rede");
        NM::Context c = fullFolder(K::LocalDrive); c.hasChildren = false;
        check(c, "Expandir | Fixar no Acesso rápido | Abrir em nova guia, Abrir em nova janela | Abrir no Terminal | Copiar | Novo | Propriedades");
        c.removable = true; c.canEject = true;
        check(c, "Expandir | Fixar no Acesso rápido | Abrir em nova guia, Abrir em nova janela, Ejetar | Abrir no Terminal | Copiar | Novo | Propriedades");
        NM::Context cd = fullFolder(K::OpticalDrive); cd.canEject = true;
        check(cd, "Expandir | Fixar no Acesso rápido | Abrir em nova guia, Abrir em nova janela, Ejetar | Abrir no Terminal | Copiar | Propriedades");
        NM::Context net = fullFolder(K::NetworkDrive); net.canDisconnect = true;
        check(net, "Expandir | Fixar no Acesso rápido, Abrir em nova guia, Abrir em nova janela, Desconectar-se | Abrir no Terminal | Copiar | Novo | Propriedades");
        NM::Context rede = ctxOf(K::Network);
        check(rede, "Expandir | Abrir em nova guia, Abrir em nova janela");
        NM::Context trash = ctxOf(K::Trash);
        check(trash, "Expandir | Abrir em nova guia, Abrir em nova janela, Esvaziar Lixeira");
        QVERIFY(!NM::entries(trash).last().enabled);          // greyed: the bin is empty (Windows greys it too)
        trash.trashEmpty = false;
        QVERIFY(NM::entries(trash).last().enabled);
        check(ctxOf(K::LibraryRoot), "Expandir | Abrir em nova guia, Abrir em nova janela");
        check(ctxOf(K::Background), "Expandir todas as pastas, Expandir para pasta atual");
    }
    void expandIsBoldOnlyWhenItCanBeUsedAndGreyOtherwise() {
        NM::Context c = ctxOf(K::Computer);
        QVERIFY(!NM::entries(c).first().enabled && !NM::entries(c).first().bold);
        c.hasChildren = true;
        QVERIFY(NM::entries(c).first().enabled && NM::entries(c).first().bold);
        for(const NM::Entry& e : NM::entries(c)) if(!e.isSeparator() && e.cmd != C::Expand) QVERIFY(!e.bold);
    }
    // the drive rows that have a real action: Formatar (disk tool, not the system) and Renomear (volume label), as in This PC
    void aDiskVolumeOffersFormatAndRenameLikeThisPC() {
        NM::Context c = ctxOf(K::LocalDrive); c.native = true;
        c.volumeLabel = true; c.canRename = true; c.canFormat = true;
        QVERIFY(appTexts(c).contains(QStringLiteral("Formatar...")));
        QVERIFY(appTexts(c).contains(QStringLiteral("Renomear")));
        for(const NM::Entry& e : NM::entries(c)) if(e.cmd == C::Rename) QVERIFY(e.enabled);
        c.canRename = false; c.canFormat = false;   // the system disk, a volume in fstab
        QVERIFY(!appTexts(c).contains(QStringLiteral("Formatar...")));
        bool greyed = false;
        for(const NM::Entry& e : NM::entries(c)) if(e.cmd == C::Rename) greyed = !e.enabled;
        QVERIFY(greyed);
    }
    void anUnmountedVolumeKeepsItsMountRowAndOnlyThat() {
        NM::Context c = ctxOf(K::LocalDrive); c.unmounted = true; c.openable = false;
        QCOMPARE(appTexts(c), rowsOf("Expandir | Montar"));
        NM::Context cd = ctxOf(K::OpticalDrive); cd.unmounted = true; cd.openable = false; cd.canEject = true;
        QCOMPARE(appTexts(cd), rowsOf("Expandir | Montar, Ejetar"));
    }

    // ---- the real QMenu: classic look, width/height formula, icons, arrows, bold, checks ----
    void menuWidthHeightAndIconsFollowTheClassicMechanism() {
        NM::Context ctx = fullFolder(K::PinnedFolder); ctx.pinned = true; ctx.hasChildren = false;
        NM::Hooks hooks; hooks.run = [](C) {};
        hooks.sendTo = [](QMenu* parent) { auto* sub = new QMenu(parent); sub->addAction(QStringLiteral("Documentos")); return sub; };
        QMenu* m = NM::buildMenu(ctx, hooks, nullptr, true);
        QVERIFY(m->property("explorerNavMenu").toBool());
        m->popup(QPoint(40, 40)); QTest::qWait(30);
        QVERIFY(m->isVisible());
        QCOMPARE(m->minimumWidth(), ExplorerContextMenu::classicMenuWidth(m));
        QVERIFY(m->width() >= m->minimumWidth() && m->width() <= m->minimumWidth() + 2);
        int n = 0, s = 0; for(QAction* a : m->actions()) (a->isSeparator() ? s : n)++;
        QCOMPARE(m->height(), 24 * n + 7 * s + 10);
        for(QAction* a : m->actions()) {
            if(a->isSeparator()) continue;
            const QString t = NM::plain(a->text());
            QCOMPARE(!a->icon().isNull(), false && t == QLatin1String("Abrir no Terminal"));   // only the clean set has the Windows glyph
            QCOMPARE(a->menu() != nullptr, t == QLatin1String("Enviar para") || t == QLatin1String("Novo"));
            QCOMPARE(a->font().bold(), false);
        }
        m->close();
        delete m;
        // a bin with something in it: Esvaziar Recycle Bin is live and keeps its icon; Expandir of a parent is the bold default
        NM::Context trash = ctxOf(K::Trash); trash.trashEmpty = false; trash.hasChildren = true;
        m = NM::buildMenu(trash, hooks, nullptr, true);
        QVERIFY(m->actions().first()->font().bold() && m->actions().first()->isEnabled());
        QAction* empty = nullptr; for(QAction* a : m->actions()) if(NM::plain(a->text()) == QLatin1String("Esvaziar Lixeira")) empty = a;
        QVERIFY(empty && empty->isEnabled() && !empty->icon().isNull());
        delete m;
    }
    // ---- the Windows 11 menu of the pane (measured 2026-12-25, tests/ctxmenu/windows-menus.json): rows, icon row, the bridge to the classic one
    static QString modernOf(const NM::Context& c) {
        QStringList rows;
        for(const NM::Entry& e : NM::modernEntries(c)) rows << (e.isSeparator() ? QStringLiteral("|") : NM::plain(e.text) + (e.bold ? QStringLiteral("*") : QString()));
        QStringList icons;
        for(C cmd : NM::modernIconRow(c)) icons << NM::plain(NM::windowsText(cmd, c));
        return QStringLiteral("[") + icons.join(QStringLiteral(",")) + QStringLiteral("] ") + rows.join(QStringLiteral(","));
    }
    void theModernMenuHasTheMeasuredRows() {
        NM::Context tree = fullFolder(K::TreeFolder); tree.hasChildren = false;
        QCOMPARE(modernOf(tree), QStringLiteral("[Recortar,Copiar,Renomear,Excluir] Abrir em nova guia,Abrir em nova janela,Fixar no Acesso rápido,Copiar como caminho,Novo,Propriedades,|,Abrir no Terminal"));
        NM::Context pinned = fullFolder(K::PinnedFolder); pinned.pinned = true; pinned.hasChildren = false;
        QCOMPARE(modernOf(pinned), QStringLiteral("[Copiar] Abrir em nova guia,Abrir em nova janela,Desafixar do Acesso rápido,Copiar como caminho,Novo,Propriedades,|,Abrir no Terminal"));
        NM::Context disk = fullFolder(K::LocalDrive); disk.hasChildren = true; disk.volumeLabel = disk.canRename = disk.canFormat = true; disk.canEject = false; disk.pinned = false;
        QCOMPARE(modernOf(disk), QStringLiteral("[Copiar,Renomear] Expandir,|,Abrir em nova guia,Abrir em nova janela,Formatar...,Fixar no Acesso rápido,Novo,Propriedades"));
        NM::Context cd = fullFolder(K::OpticalDrive); cd.hasChildren = true; cd.canEject = true; cd.pinned = false;
        QCOMPARE(modernOf(cd), QStringLiteral("[Copiar] Expandir,|,Abrir em nova guia,Abrir em nova janela,Ejetar,Fixar no Acesso rápido,Propriedades"));
        NM::Context net = fullFolder(K::NetworkDrive); net.hasChildren = true; net.canDisconnect = true; net.pinned = false;
        QCOMPARE(modernOf(net), QStringLiteral("[Copiar] Expandir,|,Abrir em nova guia,Abrir em nova janela,Desconectar-se,Fixar no Acesso rápido,Novo,Propriedades"));
        NM::Context bin = ctxOf(K::Trash); bin.trashEmpty = false; bin.hasChildren = false;
        QCOMPARE(modernOf(bin), QStringLiteral("[] Abrir em nova guia,Abrir em nova janela,Esvaziar Lixeira"));
        NM::Context pc = ctxOf(K::Computer); pc.hasChildren = true; pc.expanded = true;
        QCOMPARE(modernOf(pc), QStringLiteral("[] Recolher,|,Abrir em nova guia,Abrir em nova janela,Adicionar um local de rede"));
    }
    void theModernMenuReportsItsCommandsAndLeadsToTheClassicOne() {
        NM::Context ctx = fullFolder(K::TreeFolder);
        QList<C> got;
        NM::Hooks hooks; hooks.run = [&](C c) { got << c; };
        QWidget host;
        QMenu* m = NM::buildMenu(ctx, hooks, &host);          // no Application, no Shift: the modern look
        QVERIFY(m->objectName() != QLatin1String("explorerClassicMenu"));
        for(QAction* a : m->actions()) if(!a->isSeparator() && !a->menu() && a->property("explorerNavCmd").isValid()) a->trigger();
        QVERIFY(got.contains(C::NewTab) && got.contains(C::CopyPath) && got.contains(C::Properties) && !got.contains(C::Delete));
        got.clear();
        for(const char* id : {"menuCut", "menuCopy", "menuRename", "menuDelete"}) {
            m->popup(QPoint(20, 20)); QCoreApplication::processEvents();   // the icon row joins the menu when it is shown; a click closes the menu
            auto* b = m->findChild<QToolButton*>(QString::fromLatin1(id));
            QVERIFY2(b, id);
            b->click();
        }
        QCOMPARE(got, (QList<C>{C::Cut, C::Copy, C::Rename, C::Delete}));
        QAction* more = m->findChild<QAction*>(QStringLiteral("explorerShowMoreOptions"));
        QVERIFY(more && m->actions().last() == more);
        more->trigger();
        auto* classic = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        QVERIFY(classic && classic != m);
        QCOMPARE(classic->objectName(), QStringLiteral("explorerClassicMenu"));
        classic->close();
        delete m;
        ctx.shift = true;                                      // Shift + right click: the classic one at once
        m = NM::buildMenu(ctx, hooks, &host);
        QCOMPARE(m->objectName(), QStringLiteral("explorerClassicMenu"));
        delete m;
    }
    void triggeringARowReportsItsCommandAndTheNewMenuHasOneFolderEntry() {
        NM::Context ctx = fullFolder(K::TreeFolder);
        QList<C> got;
        NM::Hooks hooks; hooks.run = [&](C c) { got << c; };
        QMenu* m = NM::buildMenu(ctx, hooks, nullptr, true);
        for(QAction* a : m->actions()) if(!a->isSeparator() && !a->menu()) a->trigger();
        QCOMPARE(got.first(), C::NewTab);       // Expandir is grey (no children) and a grey row does not trigger
        QVERIFY(got.contains(C::NewTab) && got.contains(C::Properties) && got.contains(C::Delete) && got.contains(C::Rename));
        got.clear();
        for(QAction* a : m->actions()) if(a->menu() && NM::plain(a->text()) == QLatin1String("Novo")) { QCOMPARE(a->menu()->actions().size(), 1); a->menu()->actions().first()->trigger(); }
        QCOMPARE(got, QList<C>{C::NewFolder});
        delete m;
        // no real Send to target: the row (and its separators) disappear
        hooks.sendTo = [](QMenu*) -> QMenu* { return nullptr; };
        m = NM::buildMenu(ctx, hooks, nullptr, true);
        QStringList t; for(QAction* a : m->actions()) t << (a->isSeparator() ? QStringLiteral("-") : NM::plain(a->text()));
        QVERIFY(!t.contains(QStringLiteral("Enviar para")));
        for(int i = 1; i < t.size(); ++i) QVERIFY(!(t[i] == QLatin1String("-") && t[i - 1] == QLatin1String("-")));
        QVERIFY(t.first() != QLatin1String("-") && t.last() != QLatin1String("-"));
        delete m;
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    QApplication app(argc, argv);
    NavMenuTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_navmenu.moc"
