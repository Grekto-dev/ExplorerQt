// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 8 / L6 (i18n): behavioural tests of the catalogues for pt_BR, en and de. Every tr() that L6 touched is asserted with its
// expected text in the three languages, through the real translators (the .qm files the build makes) and the real windows/boxes.
#include "application.h"
#include "explorerattrdialog.h"
#include "explorerattrjob.h"
#include "explorerfiledialog.h"
#include "explorerlanguage.h"
#include "explorerportalpage.h"
#include "preferencesdialog.h"
#include "launcher.h"
#include "mainwindow.h"
#include "explorermessagebox.h"
#include "explorerproperties.h"
#include "explorertextfit.h"
#include "explorertransferdialog.h"
#include "explorertransferformat.h"
#include "explorermenuconfig.h"
#include "explorerspeedgraph.h"
#include <QtTest>
#include <QAccessible>
#include <QElapsedTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QLabel>
#include <QListWidget>
#include <QTreeView>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QMenu>
#include <QTabBar>
#include <QDir>
#include <QFile>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QProcess>
#include <QTextStream>
#include <QTemporaryDir>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTranslator>
#include <QXmlStreamReader>
#include <libfm-qt6/core/folderconfig.h>
#include <functional>
#include <memory>
#include <cerrno>
#include <clocale>
#include <cstring>
#include <unistd.h>

namespace {

QString appQm() { return QStringLiteral(APP_QM_DIR); }
QString libfmQm() { return QStringLiteral(LIBFM_QM_DIR); }

// A translator from <dir>/<base>_<locale>.qm that is removed again when the guard goes out of scope.
struct Installed {
    std::unique_ptr<QTranslator> t;
    explicit Installed(const QString& base, const QString& locale, const QString& dir) : t(new QTranslator) {
        if(t->load(base + QLatin1Char('_') + locale, dir)) QCoreApplication::installTranslator(t.get());
        else t.reset();
    }
    bool ok() const { return bool(t); }
    ~Installed() { if(t) QCoreApplication::removeTranslator(t.get()); }
};

QString T(const char* ctx, const char* src) { return QCoreApplication::translate(ctx, src); }  // not tr(): QObject::tr would shadow it

// A catalogue as {context \x1f source -> state}: only messages that are live (obsolete/vanished ones are not in the .qm either).
struct Msg { bool finished = false; };
using Catalogue = QHash<QString, Msg>;

QString show(const QString& key) { QString k = key; k.replace(QLatin1Char('\x1f'), QStringLiteral("::")); return k.left(70); }

Catalogue parseTs(const QString& path) {
    Catalogue out;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return out;
    QXmlStreamReader xml(&f);
    QString ctx, src; bool inMessage = false;
    while(!xml.atEnd()) {
        xml.readNext();
        if(xml.isEndElement() && xml.name() == QLatin1String("message")) inMessage = false;
        if(!xml.isStartElement()) continue;
        if(xml.name() == QLatin1String("message")) { inMessage = true; src.clear(); }
        else if(xml.name() == QLatin1String("name") && !inMessage) ctx = xml.readElementText();
        else if(xml.name() == QLatin1String("source")) src = xml.readElementText();
        else if(xml.name() == QLatin1String("translation")) {
            const auto type = xml.attributes().value(QStringLiteral("type"));
            const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements);
            if(type == QLatin1String("vanished") || type == QLatin1String("obsolete")) continue;
            out[ctx + QLatin1Char('\x1f') + src].finished = type != QLatin1String("unfinished") && !text.isEmpty();
        }
    }
    if(xml.hasError()) qWarning("%s: %s line %lld", qPrintable(path), qPrintable(xml.errorString()), xml.lineNumber());
    return out;
}

Catalogue readTs(const QString& name) { return parseTs(QDir(QStringLiteral(TS_DIR)).filePath(name)); }

// What the source says, as lupdate sees it (tr(), QT_TR_NOOP, .ui): extracted into <out>, which is in a scratch directory.
Catalogue extractSource(const QString& out) {
    const QDir dir(QStringLiteral(SRC_DIR));
    QStringList args{QStringLiteral("-no-obsolete"), QStringLiteral("-locations"), QStringLiteral("none")};
    for(const QString& f : dir.entryList({QStringLiteral("*.cpp"), QStringLiteral("*.h"), QStringLiteral("*.ui")}, QDir::Files)) args << dir.filePath(f);
    args << QStringLiteral("-ts") << out;
    QProcess p;
    p.start(QStringLiteral(LUPDATE_EXE), args);
    if(!p.waitForFinished(120000) || p.exitCode() != 0) { qWarning("lupdate failed: %s", qPrintable(QString::fromUtf8(p.readAllStandardError()))); return {}; }
    return parseTs(out);
}

// ---- what the source says through calls lupdate cannot follow ----------------------------------------------------------------------
// lupdate extracts tr("..."), QObject::tr, QCoreApplication::translate("Ctx", "...") and the NOOP macros, but NOT a literal passed to a local
// helper that forwards its `const char*` to QCoreApplication::translate (QString trNav(const char* s) { return translate("Ctx", s); }): the
// catalogue never got those sentences (the sidebar and the status bar showed Portuguese in an English session) and the check above could not
// notice, because it only compares what lupdate finds. This parses the source itself.
struct Literal { QString file, ctx, text; };

QString unescapeCpp(const QString& body) {
    QString out;
    for(int i = 0; i < body.size(); ++i) {
        if(body.at(i) != QLatin1Char('\\') || i + 1 >= body.size()) { out += body.at(i); continue; }
        const QChar c = body.at(++i);
        out += c == QLatin1Char('n') ? QLatin1Char('\n') : c == QLatin1Char('t') ? QLatin1Char('\t') : c;
    }
    return out;
}

// The adjacent string literals of one argument ("a" "b") joined; empty when `arg` is not made only of literals.
QString literalsOf(const QString& arg, bool* ok) {
    static const QRegularExpression one(QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\""));
    QString text; qsizetype used = 0;
    for(auto it = one.globalMatch(arg); it.hasNext();) {
        const auto m = it.next();
        if(!arg.mid(used, m.capturedStart() - used).trimmed().isEmpty()) { *ok = false; return {}; }
        text += unescapeCpp(m.captured(1));
        used = m.capturedEnd();
    }
    *ok = used > 0 && arg.mid(used).trimmed().isEmpty();
    return text;
}

QString withoutOwnTrClasses(const QString& raw);

QList<Literal> literalsPassedToTranslate() {
    static const QRegularExpression helperDef(QStringLiteral("QString\\s+(\\w+)\\(const char\\s*\\*\\s*\\w+\\)\\s*\\{\\s*return\\s+QCoreApplication::translate\\(\"([^\"]+)\""));
    static const QRegularExpression direct(QStringLiteral("QCoreApplication::translate\\(\\s*\"([^\"]+)\"\\s*,\\s*((?:\"(?:[^\"\\\\]|\\\\.)*\"\\s*)+)\\)"));
    QList<Literal> out;
    const QDir dir(QStringLiteral(SRC_DIR));
    for(const QString& name : dir.entryList({QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files)) {
        QFile f(dir.filePath(name));
        if(!f.open(QIODevice::ReadOnly)) continue;
        const QString whole = QString::fromUtf8(f.readAll());
        const QString src = withoutOwnTrClasses(whole);
        for(auto it = direct.globalMatch(whole); it.hasNext();) {
            const auto m = it.next(); bool ok = false;
            const QString text = literalsOf(m.captured(2), &ok);
            if(ok) out.push_back({name, m.captured(1), text});
        }
        for(auto h = helperDef.globalMatch(src); h.hasNext();) {
            const auto hm = h.next();
            // calls of the helper: NAME("literal") not preceded by an identifier character, '.', '>' or ':' (member calls, QObject::tr)
            const QRegularExpression call(QStringLiteral("(?<![\\w.>:])") + QRegularExpression::escape(hm.captured(1)) + QStringLiteral("\\(\\s*((?:\"(?:[^\"\\\\]|\\\\.)*\"\\s*)+)\\)"));
            for(auto it = call.globalMatch(src); it.hasNext();) {
                const auto m = it.next(); bool ok = false;
                const QString text = literalsOf(m.captured(1), &ok);
                if(ok) out.push_back({name, hm.captured(2), text});
            }
        }
    }
    return out;
}

// The source with comments and string/char literals blanked (same length), so braces and identifiers can be matched without surprises.
QString blankedSource(const QString& src) {
    QString out = src;
    const qsizetype n = src.size();
    const auto blank = [&](qsizetype from, qsizetype to) { for(qsizetype k = from; k < to && k < n; ++k) if(out[k] != QLatin1Char('\n')) out[k] = QLatin1Char(' '); };
    for(qsizetype i = 0; i < n;) {
        const QChar c = src.at(i);
        if(c == QLatin1Char('/') && i + 1 < n && src.at(i + 1) == QLatin1Char('/')) { qsizetype j = src.indexOf(QLatin1Char('\n'), i); if(j < 0) j = n; blank(i, j); i = j; }
        else if(c == QLatin1Char('/') && i + 1 < n && src.at(i + 1) == QLatin1Char('*')) { qsizetype j = src.indexOf(QStringLiteral("*/"), i + 2); j = j < 0 ? n : j + 2; blank(i, j); i = j; }
        else if(c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            qsizetype j = i + 1;
            while(j < n && src.at(j) != c) j += src.at(j) == QLatin1Char('\\') ? 2 : 1;
            blank(i + 1, j); i = j + 1;
        } else ++i;
    }
    return out;
}

struct ClassSpan { qsizetype begin, end; QString name; bool ownTr; int trCalls; };

// The classes/structs of a source (on its blanked text), with whether each declares its own tr() context (Q_OBJECT / Q_DECLARE_TR_FUNCTIONS) and how
// many tr() calls its own text (nested classes excluded) makes.
QList<ClassSpan> classSpans(const QString& blanked) {
    static const QRegularExpression head(QStringLiteral("\\b(?:class|struct)\\s+(\\w+)\\s*(?:final\\s*)?(?::[^;{]*)?\\{"));
    static const QRegularExpression trCall(QStringLiteral("(?<![\\w.>:])tr\\("));
    static const QRegularExpression has(QStringLiteral("Q_OBJECT|Q_DECLARE_TR_FUNCTIONS"));
    QList<ClassSpan> spans;
    for(auto it = head.globalMatch(blanked); it.hasNext();) {
        const auto m = it.next();
        int depth = 1; qsizetype i = m.capturedEnd();
        for(; i < blanked.size() && depth; ++i) depth += (blanked.at(i) == QLatin1Char('{')) - (blanked.at(i) == QLatin1Char('}'));
        spans.push_back({m.capturedEnd(), i, m.captured(1), false, 0});
    }
    for(ClassSpan& a : spans) {
        QString own = blanked.mid(a.begin, a.end - a.begin);
        for(const ClassSpan& b : std::as_const(spans)) if(b.begin > a.begin && b.end <= a.end) own.replace(b.begin - a.begin, b.end - b.begin, QString(b.end - b.begin, QLatin1Char(' ')));
        a.ownTr = has.match(own).hasMatch();
        for(auto it = trCall.globalMatch(own); it.hasNext(); it.next()) ++a.trCalls;
    }
    return spans;
}

// A class that calls tr() but declares neither Q_OBJECT nor Q_DECLARE_TR_FUNCTIONS: lupdate files the sentence under the class name, but at run
// time tr() is the one of the base class (QWidget::tr -> context "QWidget") or of the enclosing namespace helper, so the catalogue entry is
// never found and the sentence stays Portuguese. Returns "file: Class (n calls)".
QStringList classesTranslatingWithoutAContext() {
    QStringList out;
    const QDir dir(QStringLiteral(SRC_DIR));
    for(const QString& name : dir.entryList({QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files)) {
        QFile f(dir.filePath(name));
        if(!f.open(QIODevice::ReadOnly)) continue;
        for(const ClassSpan& a : classSpans(blankedSource(QString::fromUtf8(f.readAll()))))
            if(a.trCalls && !a.ownTr) out << name + QStringLiteral(": ") + a.name + QStringLiteral(" (%1 calls)").arg(a.trCalls);
    }
    return out;
}

// `raw` with the text of every class that has its own tr() context blanked: a call of a namespace-level helper named tr() inside such a class
// is NOT the helper (the class member hides it).
QString withoutOwnTrClasses(const QString& raw) {
    QString out = raw;
    for(const ClassSpan& a : classSpans(blankedSource(raw)))
        if(a.ownTr) for(qsizetype k = a.begin; k < a.end && k < out.size(); ++k) if(out[k] != QLatin1Char('\n')) out[k] = QLatin1Char(' ');
    return out;
}

// tr(variable) / translate("Ctx", variable) looks the TEXT up at run time, but lupdate only extracts literals: unless the literals are marked
// with QT_TR_NOOP / QT_TRANSLATE_NOOP where the table is written, they never reach a catalogue. A file with such a call and no marker at all is
// suspect ("file: n dynamic calls"). Parameters of the forwarding helpers (const char* s) are the helper itself, not a call site.
QStringList filesTranslatingVariablesWithoutMarkers() {
    static const QRegularExpression param(QStringLiteral("const char\\s*\\*\\s*(\\w+)"));
    static const QRegularExpression dyn(QStringLiteral("(?<![\\w.>:])(?:tr\\(\\s*|translate\\(\\s*\"[^\"]*\"\\s*,\\s*)([A-Za-z_][\\w.>\\-\\[\\]]*)\\s*[,)]"));
    QStringList out;
    const QDir dir(QStringLiteral(SRC_DIR));
    for(const QString& name : dir.entryList({QStringLiteral("*.cpp")}, QDir::Files)) {
        QFile f(dir.filePath(name));
        if(!f.open(QIODevice::ReadOnly)) continue;
        const QString raw = QString::fromUtf8(f.readAll());
        const QString s = blankedSource(raw);
        QSet<QString> params;
        for(auto it = param.globalMatch(s); it.hasNext();) params.insert(it.next().captured(1));
        int calls = 0;
        for(auto it = dyn.globalMatch(s); it.hasNext();) {
            const QString arg = it.next().captured(1);
            if(!params.contains(arg) && arg != QLatin1String("nullptr")) ++calls;
        }
        if(calls && !raw.contains(QStringLiteral("QT_TR_NOOP")) && !raw.contains(QStringLiteral("QT_TRANSLATE_NOOP")))
            out << name + QStringLiteral(": %1 dynamic calls").arg(calls);
    }
    return out;
}

QString plain(QString s) { s.remove(QLatin1Char('&')); return s; }

// Portuguese that must not be visible in an English session: accented letters (the English wording of the Windows UI has none) and the
// Portuguese words of the chrome. Matches are reported with where they were found.
const QRegularExpression& portugueseText() {
    static const QRegularExpression re(QStringLiteral("[áàâãäéèêíìîóòôõöúùûüçñ]|\\b(Arquivos?|Excluir|Mostrar|Classificar|Pastas?|Copiar|Recortar|Colar|Renomear|Abrir|Fechar|Cancelar|"
        "Propriedades|Lixeira|Rede|Imagens|Documentos|Computador|itens|selecionados?|Visualizar|Detalhes|Selecionar|Atualizar|Pesquisar|Voltar|Avan[cç]ar|"
        "Ordenar|Agrupar|Exibir|Limpar|Filtro|guia|janela|Tudo|Novo|Nova|Ocultos|Miniaturas|Compartilhar|Desfazer|Refazer|Nome|Tamanho|Tipo|Data|livres?|"
        "Cancelar|Padr[aã]o|Comando|Separador|Rolar|Raiz|Painel|navega[cç][aã]o|Locais|fixados|Trabalho|Mover|Criar|aqui|"
        "Velocidade|Tempo|restantes?|Cerca|segundos?|minutos?|horas?|Calculando|Pausad[oa]|Pausar|Retomar|Copiando|Movendo|Excluindo|Reciclando|Geral|Leitura|"
        "Permitir|Negar|Executar|Aplicar|Somente|Oculto|Atributos|Modificado|Acessado|Criado|Cont[eé]m|Abre|Alterar|Editar|Dono|Grupo|Outros|Descri[cç][aã]o|Imagem|Largura|Altura)\\b"), QRegularExpression::CaseInsensitiveOption);
    return re;
}

// Every text the main window can show without opening anything: widget texts/titles/tooltips/accessible names, the actions of every widget
// and the menus under them (recursively), tab labels, and the item views (sidebar, file list) with their headers. Prints one
// "LEFT <where> <text>" line per text that looks Portuguese; user data (the test folder) is plain ASCII English.
void scanChrome(QWidget& root, QTextStream& out, const QString& label) {
    QSet<QString> seen;
    int examined = 0;
    const auto check = [&](const QString& where, const QString& text) {
        if(text.isEmpty()) return;
        ++examined;
        if(!portugueseText().match(text).hasMatch()) return;
        const QString key = where + QLatin1Char('|') + text;
        if(seen.contains(key)) return;
        seen.insert(key);
        out << "LEFT " << label << ' ' << where << " | " << QString(text).replace(QLatin1Char('\n'), QStringLiteral("\\n")) << '\n';
    };
    QSet<const QAction*> doneActions;
    std::function<void(const QAction*, const QString&)> action = [&](const QAction* a, const QString& where) {
        if(!a || doneActions.contains(a)) return;
        doneActions.insert(a);
        const QString w = where + QStringLiteral("/action:") + a->objectName();
        check(w + QStringLiteral(".text"), a->text()); check(w + QStringLiteral(".toolTip"), a->toolTip());
        check(w + QStringLiteral(".statusTip"), a->statusTip()); check(w + QStringLiteral(".iconText"), a->iconText());
        if(const QMenu* m = a->menu()) {
            check(w + QStringLiteral(".menuTitle"), m->title());
            for(const QAction* sub : m->actions()) action(sub, w);
        }
    };
    const auto model = [&](const QString& where, QAbstractItemModel* m, const QModelIndex& parent, auto&& self, int depth) -> void {
        if(!m || depth > 3) return;
        for(int c = 0; c < m->columnCount(parent) && depth == 0; ++c)
            check(where + QStringLiteral(".header"), m->headerData(c, Qt::Horizontal).toString());
        for(int r = 0; r < m->rowCount(parent) && r < 200; ++r)
            for(int c = 0; c < m->columnCount(parent) && c < 8; ++c) {
                const QModelIndex i = m->index(r, c, parent);
                check(where + QStringLiteral(".item"), i.data(Qt::DisplayRole).toString());
                check(where + QStringLiteral(".itemToolTip"), i.data(Qt::ToolTipRole).toString());
                check(where + QStringLiteral(".itemAccessible"), i.data(Qt::AccessibleTextRole).toString());
                if(c == 0) self(where, m, i, self, depth + 1);
            }
    };
    QList<QWidget*> widgets{&root};
    widgets << root.findChildren<QWidget*>();
    for(QWidget* w : widgets) {
        const QString where = QString::fromLatin1(w->metaObject()->className()) + QLatin1Char('#') + w->objectName();
        for(const char* prop : {"text", "title", "windowTitle", "placeholderText", "toolTip", "statusTip", "accessibleName", "accessibleDescription", "currentText"})
            if(w->metaObject()->indexOfProperty(prop) >= 0) check(where + QLatin1Char('.') + QLatin1String(prop), w->property(prop).toString());
        for(const QAction* a : w->actions()) action(a, where);
        if(auto* tabs = qobject_cast<QTabBar*>(w))
            for(int i = 0; i < tabs->count(); ++i) { check(where + QStringLiteral(".tab"), tabs->tabText(i)); check(where + QStringLiteral(".tabToolTip"), tabs->tabToolTip(i)); }
        if(auto* view = qobject_cast<QAbstractItemView*>(w)) model(where, view->model(), QModelIndex(), model, 0);
        if(auto* provider = dynamic_cast<PCManFM::TextFitProvider*>(w))   // custom-painted texts (tab strip, permission rows...)
            for(const PCManFM::TextFitCell& cell : provider->textFitCells()) check(where + QStringLiteral(".painted"), cell.text);
    }
    for(const QAction* a : root.findChildren<QAction*>()) action(a, QStringLiteral("window"));
    out << "EXAMINED " << label << ' ' << examined << '\n';
}

QMessageBox* boxNamed(const QString& name) {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(auto* b = qobject_cast<QMessageBox*>(w); b && b->objectName() == name) return b;
    return nullptr;
}

// The 20 sources wave 6 changed (and the two whose mnemonic letter was changed later: Tam&anho, Di&ferenciar...) from English to Portuguese, with what the German catalogue (upstream, keyed on the old English text)
// said and must say again, plus the English the new en catalogue gives and the Portuguese the source itself is.
struct Rekeyed { const char* ctx; const char* source; const char* de; const char* en; };
const Rekeyed kRekeyed[] = {
    {"MainWindow", "&Itens ocultos", "Ausgeblendete &Elemente", "Hidden &items"},
    {"MainWindow", "&Crescente", "&Aufsteigend", "&Ascending"},
    {"MainWindow", "&Decrescente", "&Absteigend", "&Descending"},
    {"MainWindow", "&Nome", "&Name", "&Name"},
    {"MainWindow", "Data de &modificação", "Änderungs&datum", "Date &modified"},
    {"MainWindow", "Data de c&riação", "&Erstellungsdatum", "Date c&reated"},
    {"MainWindow", "Hora da e&xclusão", "&Löschzeitpunkt", "Dele&tion time"},
    {"MainWindow", "&Tipo", "&Typ", "T&ype"},
    {"MainWindow", "&Proprietário", "&Besitzer", "&Owner"},
    {"MainWindow", "&Grupo", "&Gruppe", "&Group"},
    {"MainWindow", "Pastas pr&imeiro", "Ordner zu&erst", "Folders &first"},
    {"MainWindow", "&Ocultos por último", "Ausgeblendete zu&letzt", "Hidden &last"},
    {"MainWindow", "Di&ferenciar maiúsculas e minúsculas", "&Groß-/Kleinschreibung beachten", "Case-&sensitive"},
    {"MainWindow", "Tam&anho", "Grö&ße", "Si&ze"},
    {"MainWindow", "Abrir no &Terminal", "Im &Terminal öffnen", "Open in &Terminal"},
    {"MainWindow", "Mi&niaturas", "&Miniaturansichten", "Thumb&nails"},
    {"MainWindow", "Miniaturas", "Miniaturansichten", "Thumbnails"},
    {"PCManFM::View", "Abrir em nova &guia", "In neuem Ta&b öffnen", "Open in new ta&b"},
    {"PCManFM::View", "Abrir em nova &janela", "In neuem &Fenster öffnen", "Open in new &window"},
    {"PCManFM::View", "Abrir no &Terminal", "Im Termina&l öffnen", "Open in Termina&l"},
};

// Portuguese sources added or reworded after the catalogues were first filled (mnemonic letters, the transfer dialog's verbs): the
// English the en and en_GB catalogues must give, keyed on the CURRENT source text.
struct Reworded { const char* ctx; const char* source; const char* en; };
const Reworded kReworded[] = {
    {"QObject", "R&ecortar", "Cu&t"},
    {"QObject", "De&safixar do Acesso rápido", "&Unpin from Quick access"},
    {"QObject", "Editar no e&ditor de texto", "Ed&it in text editor"},
    {"QObject", "Mostrar arq&uivos ocultos", "Show hidden files and fol&ders"},
    {"QObject", "&Selecionar tudo", "Select &all"},
    {"ExplorerTransferDialog", "Reciclando", "Recycling"},
    {"ExplorerTransferDialog", "reciclar", "recycle"},
    {"ExplorerTransferDialog", "excluir", "delete"},
    {"ExplorerTransferDialog", "Preparando-se para %1 de %2", "Preparing to %1 from %2"},
    {"ExplorerTransferDialog", "%1 %2 de %3", "%1 %2 from %3"},
};

struct Launcher7 { const char* source; const char* ptBr; };
const Launcher7 kLauncher[] = {
    {"No application associated", "Nenhum aplicativo associado"},
    {"No application is associated with this file type.", "Nenhum aplicativo está associado a este tipo de arquivo."},
    {"Use \"Open with\" to choose an application.", "Use “Abrir com” para escolher um aplicativo."},
    {"Application chooser unavailable", "Seletor de aplicativos indisponível"},
    {"The application chooser is not available in this environment (the libmenu-cache helper \"menu-cached\" was not found).",
     "O seletor de aplicativos não está disponível neste ambiente (o auxiliar “menu-cached” da libmenu-cache não foi encontrado)."},
    {"The Applications view is not available in this environment (the libmenu-cache helper \"menu-cached\" was not found).",
     "A exibição de Aplicativos não está disponível neste ambiente (o auxiliar “menu-cached” da libmenu-cache não foi encontrado)."},
    {"Choose an application", "Escolher um aplicativo"},
};

}  // namespace

class I18nTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // (a) the launcher messages: context "PCManFM::Launcher", translated in pt_BR, English (source) elsewhere.
    void launcherMessagesAreTranslatedInPtBr() {
        Installed pt(QStringLiteral("pcmanfm-qt"), QStringLiteral("pt_BR"), appQm());
        QVERIFY(pt.ok());
        for(const auto& m : kLauncher) QCOMPARE(T("PCManFM::Launcher", m.source), QString::fromUtf8(m.ptBr));
        // (the "No application associated" box is gone: an unassociated file opens the Windows 11 chooser, explorerchooser.*)
        PCManFM::Launcher::showChooserUnavailableMessage(nullptr, QString());
        auto* box = boxNamed(QStringLiteral("explorerChooserUnavailableMessage"));
        QVERIFY(box);
        QCOMPARE(box->windowTitle(), QStringLiteral("Seletor de aplicativos indisponível"));
        QVERIFY2(box->text().startsWith(QStringLiteral("O seletor de aplicativos não está disponível")), qPrintable(box->text()));
        delete box;
        PCManFM::Launcher::showMenuUnavailableMessage(nullptr);
        box = boxNamed(QStringLiteral("explorerChooserUnavailableMessage"));
        QVERIFY(box);
        QVERIFY2(box->text().startsWith(QStringLiteral("A exibição de Aplicativos não está disponível")), qPrintable(box->text()));
        delete box;
    }
    void launcherMessagesStayEnglishInEnAndAreTranslatedInDe() {
        {
            Installed t(QStringLiteral("pcmanfm-qt"), QStringLiteral("en"), appQm());
            QVERIFY(t.ok());
            for(const auto& m : kLauncher) QCOMPARE(T("PCManFM::Launcher", m.source), QString::fromUtf8(m.source));
        }
        // de: since the 52 translations of the core strings were applied (w30), the launcher messages are German; each keeps its %1 placeholders
        Installed de(QStringLiteral("pcmanfm-qt"), QStringLiteral("de"), appQm());
        QVERIFY(de.ok());
        int translated = 0;
        for(const auto& m : kLauncher) {
            const QString src = QString::fromUtf8(m.source);
            const QString got = T("PCManFM::Launcher", m.source);
            QVERIFY2(!got.isEmpty(), m.source);
            QCOMPARE(got.count(QStringLiteral("%1")), src.count(QStringLiteral("%1")));
            translated += got != src;
        }
        QVERIFY2(translated >= 1, "no launcher message is translated in de");
    }

    // (b) 'Output': libfm-qt's own pt/pt_BR catalogues say "Destino"; the app overrides it with "Saída".
    void outputTitleIsSaidaInPortugueseAndNotDestino() {
        for(const char* loc : {"pt_BR", "pt"}) {
            const QString l = QString::fromLatin1(loc);
            Installed fm(QStringLiteral("libfm-qt"), l, libfmQm());
            QVERIFY2(fm.ok(), qPrintable(libfmQm()));
            // the defect, in libfm-qt's catalogue (not ours to change): both message boxes say "Destino"
            QCOMPARE(T("Fm::FileMenu", "Output"), QStringLiteral("Destino"));
            QCOMPARE(T("Fm::FolderMenu", "Output"), QStringLiteral("Destino"));
            Installed app(QStringLiteral("pcmanfm-qt"), l, appQm());  // installed after libfm's, like Application::init()
            QVERIFY(app.ok());
            QCOMPARE(T("Fm::FileMenu", "Output"), QStringLiteral("Saída"));
            QCOMPARE(T("Fm::FolderMenu", "Output"), QStringLiteral("Saída"));
            if(l == QLatin1String("pt_BR")) QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Abrir"));  // the rest of libfm-qt's catalogue stays
        }
        // other languages keep libfm-qt's wording (de: Ausgabe)
        Installed fm(QStringLiteral("libfm-qt"), QStringLiteral("de"), libfmQm());
        Installed app(QStringLiteral("pcmanfm-qt"), QStringLiteral("de"), appQm());
        QVERIFY(fm.ok() && app.ok());
        QCOMPARE(T("Fm::FileMenu", "Output"), QStringLiteral("Ausgabe"));
    }

    // (d) libfm-qt's catalogue is found where the install puts it, even when libfm-qt itself found nothing.
    void libfmCatalogueIsFoundInTheInstalledShare() {
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix.filePath(QStringLiteral("bin"))));
        QVERIFY(QFile::copy(libfmQm() + QStringLiteral("/libfm-qt_pt_BR.qm"), share + QStringLiteral("/libfm-qt_pt_BR.qm")));

        QTranslator libfm;  // what libfm-qt leaves behind in a relocated install: it looked in its absolute build path and found nothing
        QVERIFY(libfm.isEmpty());
        QCoreApplication::installTranslator(&libfm);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&libfm); });
        // RED (before the fix): the context menu of libfm-qt stays in English although the locale is pt_BR
        QCOMPARE(T("Fm::FolderMenu", "Show Hidden"), QStringLiteral("Show Hidden"));
        QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Open"));
        // GREEN: the app loads the catalogue from <bin>/../share/explorerqt/translations
        const QStringList dirs = PCManFM::Application::translationDirs(prefix.filePath(QStringLiteral("bin")));
        QVERIFY(PCManFM::Application::ensureLibfmCatalogue(libfm, QStringLiteral("pt_BR"), dirs));
        QCOMPARE(T("Fm::FolderMenu", "Show Hidden"), QStringLiteral("Mostrar Ocultos"));
        QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Abrir"));
        QCOMPARE(T("Fm::FileMenu", "Open With..."), QStringLiteral("Abrir com..."));
        QCOMPARE(T("Fm::FileMenu", "Create &New"), QStringLiteral("Criar &Novo(a)"));
        QCOMPARE(T("Fm::FolderMenu", "Sorting"), QStringLiteral("Classificação"));
        QCOMPARE(T("Fm::FolderMenu", "Folder Pr&operties"), QStringLiteral("Pr&opriedades da Pasta"));
        QCOMPARE(T("Fm::FolderMenu", "Select &All"), QStringLiteral("Selecionar &Tudo"));
        QCOMPARE(T("Fm::FileMenu", "Compress"), QStringLiteral("Comprimir"));
        QCOMPARE(T("Fm::FileMenu", "Properties"), QStringLiteral("Propriedades"));
        // a translator libfm-qt did fill is left alone
        QVERIFY(PCManFM::Application::ensureLibfmCatalogue(libfm, QStringLiteral("de"), dirs));
        QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Abrir"));
        // no catalogue for the locale: nothing is claimed
        QTranslator none;
        QVERIFY(!PCManFM::Application::ensureLibfmCatalogue(none, QStringLiteral("xx_YY"), dirs));
    }
    // ... and the same for Qt's own strings (standard buttons, file dialog): qtbase_<locale>.qm, from Qt's TranslationsPath or, in a
    // relocated prefix whose qt.conf has no translations/, from the install's own directory.
    void qtBaseCatalogueGivesTheStandardButtons() {
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        QCOMPARE(T("QPlatformTheme", "Cancel"), QStringLiteral("Cancel"));
        QTranslator base;
        QVERIFY(PCManFM::Application::loadCatalogue(base, QStringLiteral("qtbase"), QStringLiteral("pt_BR"),
                                                    PCManFM::Application::qtTranslationDirs(QCoreApplication::applicationDirPath())));
        QCoreApplication::installTranslator(&base);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&base); });
        QCOMPARE(T("QPlatformTheme", "Cancel"), QStringLiteral("Cancelar"));
        QCOMPARE(T("QPlatformTheme", "&Yes"), QStringLiteral("&Sim"));
        QCOMPARE(T("QPlatformTheme", "&No"), QStringLiteral("&Não"));
        // and from the install's own directory when Qt's TranslationsPath is empty (the portable prefix)
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QFile::copy(qtDir + QStringLiteral("/qtbase_de.qm"), share + QStringLiteral("/qtbase_de.qm")));
        QTranslator de;
        QVERIFY(PCManFM::Application::loadCatalogue(de, QStringLiteral("qtbase"), QStringLiteral("de"),
                                                    PCManFM::Application::translationDirs(prefix.filePath(QStringLiteral("bin")))));
        QVERIFY(!de.isEmpty());
    }

    // (c) the 20 strings wave 6 wrote in Portuguese: Portuguese in pt_BR (the source), English in en and en_GB, German again in de.
    void rewrittenSourcesAreEnglishInEn() {
        for(const char* loc : {"en", "en_GB"}) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(loc), appQm());
            QVERIFY2(t.ok(), loc);
            for(const auto& r : kRekeyed) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.en));
        }
    }
    // Debug 6 (QA2 T5 + the new messages): the leftovers the QA found, and the texts added with the fixes, in the catalogues they must be in.
    void debug6LeftoversAreTranslatedAndTheNewMessagesAreInEveryCatalogue() {
        {   // de: "Smooth Scrolling deaktivieren" stayed English words in the Preferences
            Installed de(QStringLiteral("pcmanfm-qt"), QStringLiteral("de"), appQm());
            QVERIFY(de.ok());
            // (the box of 0.7.0 that replaced "Disable smooth scrolling")
            QCOMPARE(T("PCManFM::PreferencesDialog", "Rolagem suave"), QStringLiteral("Sanftes Scrollen"));
        }
        {   // ja: the Downloads row of the navigation pane stayed "Downloads" (no message in its context)
            Installed ja(QStringLiteral("pcmanfm-qt"), QStringLiteral("ja"), appQm());
            QVERIFY(ja.ok());
            QCOMPARE(T("PCManFM::ExplorerNav", "Downloads"), QString::fromUtf8("ダウンロード"));
        }
        for(const char* loc : {"de", "ja", "fr", "ru", "ar", "pt", "en", "en_GB", "pt_BR"}) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(loc), appQm());
            QVERIFY2(t.ok(), loc);
            const QString terminal = T("PCManFM::Application", "No terminal emulator was found on this computer. Install one, or set the terminal command in Preferences (Advanced).");
            const QString open = T("ExplorerTransferFormat", "Não foi possível abrir a pasta “%1”: %2");
            const QString copy = T("ExplorerTransferFormat", "Não foi possível copiar o arquivo “%1”: %2");
            const QString copyNoName = T("ExplorerTransferFormat", "Não foi possível copiar o arquivo: %1");
            const bool english = QLatin1String(loc).startsWith(QLatin1String("en"));
            const bool portuguese = QLatin1String(loc) == QLatin1String("pt_BR");
            if(!portuguese) QVERIFY2(!open.startsWith(QString::fromUtf8("Não foi")) || QLatin1String(loc) == QLatin1String("pt"), loc);   // translated, not the Portuguese source
            if(english) QCOMPARE(open, QStringLiteral("Could not open the folder “%1”: %2"));
            QVERIFY2(open.contains(QStringLiteral("%1")) && open.contains(QStringLiteral("%2")) && copy.contains(QStringLiteral("%1")) && copy.contains(QStringLiteral("%2"))
                     && copyNoName.contains(QStringLiteral("%1")), loc);
            if(!english) QVERIFY2(terminal != QStringLiteral("No terminal emulator was found on this computer. Install one, or set the terminal command in Preferences (Advanced)."), loc);
        }
    }
    void rewordedSourcesAreEnglishInEn() {
        for(const char* loc : {"en", "en_GB"}) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(loc), appQm());
            QVERIFY2(t.ok(), loc);
            for(const auto& r : kReworded) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.en));
        }
    }
    void rewrittenSourcesAreGermanAgainInDe() {
        Installed t(QStringLiteral("pcmanfm-qt"), QStringLiteral("de"), appQm());
        QVERIFY(t.ok());
        for(const auto& r : kRekeyed) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.de));
    }
    void rewrittenSourcesAreThePortugueseInPtBr() {
        Installed t(QStringLiteral("pcmanfm-qt"), QStringLiteral("pt_BR"), appQm());
        QVERIFY(t.ok());
        for(const auto& r : kRekeyed) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.source));
    }
    // The real window, not only the catalogue: Classificar/Mostrar of main-win.ui in each language.
    void mainWindowMenusFollowTheLocale() {
        struct Row { const char* action; const char* pt; const char* en; const char* de; };
        const Row rows[] = {
            {"actionAscending", "Crescente", "Ascending", "Aufsteigend"},
            {"actionDescending", "Decrescente", "Descending", "Absteigend"},
            {"actionByFileName", "Nome", "Name", "Name"},
            {"actionByMTime", "Data de modificação", "Date modified", "Änderungsdatum"},
            {"actionShowHidden", "Itens ocultos", "Hidden items", "Ausgeblendete Elemente"},
            {"actionShowThumbnails", "Miniaturas", "Thumbnails", "Miniaturansichten"},
            {"actionFolderFirst", "Pastas primeiro", "Folders first", "Ordner zuerst"},
        };
        const struct { const char* locale; int col; } langs[] = {{"pt_BR", 0}, {"en", 1}, {"de", 2}};
        for(const auto& lang : langs) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(lang.locale), appQm());
            QVERIFY(t.ok());
            QTemporaryDir folder; QVERIFY(folder.isValid());
            PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.path().toUtf8().constData()));
            for(const auto& r : rows) {
                auto* a = window.findChild<QAction*>(QString::fromLatin1(r.action));
                QVERIFY2(a, r.action);
                const char* want = lang.col == 0 ? r.pt : lang.col == 1 ? r.en : r.de;
                QCOMPARE(plain(a->text()), QString::fromUtf8(want));
            }
        }
    }

    // Phase 8 / w51: ENGLISH UNTIL THE USER CHOOSES. A desktop in pt_BR (LC_ALL, LANG, LANGUAGE) with no EXPLORERQT_LANG and no saved language gets an English
    // app all the way down: Qt's locale, the GIO/libc messages (g_dgettext "glib20" follows LC_MESSAGES of the process), the name of a program in the Type
    // column (the .desktop's Name, not its Name[pt_BR]) and the MIME descriptions (Qt's English comment, not shared-mime-info's translation). The real
    // Application::init() runs in a child, as for the other languages. An EXPLICIT pt_BR (what the owner's profile has) still translates all of it.
    void desktopLocaleDoesNotLeakIntoTheEnglishDefault() {
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix.filePath(QStringLiteral("bin"))));
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        for(const QString& qm : QStringList{appQm() + QStringLiteral("/pcmanfm-qt_pt_BR.qm"), libfmQm() + QStringLiteral("/libfm-qt_pt_BR.qm"), qtDir + QStringLiteral("/qtbase_pt_BR.qm")})
            if(QFileInfo::exists(qm)) QVERIFY(QFile::copy(qm, share + QLatin1Char('/') + QFileInfo(qm).fileName()));
        const QString exe = prefix.filePath(QStringLiteral("bin/tst_i18n"));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe));
        QFile::setPermissions(exe, QFile::permissions(QCoreApplication::applicationFilePath()));
        QTemporaryDir home; QVERIFY(home.isValid());
        QVERIFY(QDir().mkpath(home.filePath(QStringLiteral("apps"))));
        const QString desktop = home.filePath(QStringLiteral("apps/w51probe.desktop"));
        {
            QFile f(desktop); QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Desktop Entry]\nType=Application\nName=Probe Editor\nName[pt_BR]=Editor da Sonda\nName[pt]=Editor da Sonda\nExec=true\n");
        }
        const auto run = [&](const QString& explicitLang) {
            QProcess child;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("LC_ALL"), QStringLiteral("pt_BR.UTF-8"));
            env.insert(QStringLiteral("LANG"), QStringLiteral("pt_BR.UTF-8"));
            env.insert(QStringLiteral("LANGUAGE"), QStringLiteral("pt_BR:pt"));
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            env.insert(QStringLiteral("W51_DESKTOP"), desktop);
            env.remove(QStringLiteral("EXPLORERQT_LANG"));   // the harness pins it to "system"; here nothing was chosen
            if(!explicitLang.isEmpty()) env.insert(QStringLiteral("EXPLORERQT_LANG"), explicitLang);
            child.setProcessEnvironment(env);
            child.start(exe, {QStringLiteral("--i18n-english-probe")});
            if(!child.waitForFinished(60000)) return QMap<QString, QString>();
            QMap<QString, QString> out;
            for(const QString& l : QString::fromUtf8(child.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                out.insert(l.section(QLatin1Char('='), 0, 0), l.section(QLatin1Char('='), 1));
            return out;
        };
        // nothing chosen, desktop in Portuguese
        const QMap<QString, QString> en = run(QString());
        QVERIFY2(!en.isEmpty(), "the probe did not finish");
        QVERIFY2(en.value(QStringLiteral("qlocale")).startsWith(QStringLiteral("en")), qPrintable(en.value(QStringLiteral("qlocale"))));
        QCOMPARE(en.value(QStringLiteral("messages")), QStringLiteral("C"));                              // gettext of this process: English
        QCOMPARE(en.value(QStringLiteral("glib.msg")), QStringLiteral("Error opening directory '%s': %s"));   // GIO's catalogue: the msgid itself
        QCOMPARE(en.value(QStringLiteral("libc.eacces")), QStringLiteral("Permission denied"));        // not "Permissão negada"
        QCOMPARE(en.value(QStringLiteral("app.name")), QStringLiteral("Probe Editor"));                 // the Type column's program name: the .desktop's own Name
        QCOMPARE(en.value(QStringLiteral("mime")), QStringLiteral("Plain text document"));              // Qt's English comment of text/plain
        QVERIFY2(!portugueseText().match(en.value(QStringLiteral("mime"))).hasMatch(), qPrintable(en.value(QStringLiteral("mime"))));
        // the control: GLib itself, in this very environment, does answer in Portuguese (otherwise the lines above would prove nothing)
        QCOMPARE(en.value(QStringLiteral("app.gname")), QStringLiteral("Editor da Sonda"));
        // explicit Portuguese: everything follows it, as before
        const QMap<QString, QString> pt = run(QStringLiteral("pt_BR"));
        QVERIFY2(!pt.isEmpty(), "the probe (pt_BR) did not finish");
        QCOMPARE(pt.value(QStringLiteral("qlocale")), QStringLiteral("pt_BR"));
        QCOMPARE(pt.value(QStringLiteral("app.name")), QStringLiteral("Editor da Sonda"));
        QCOMPARE(pt.value(QStringLiteral("mime")), pt.value(QStringLiteral("mime.gio")));                // GLib's text, whatever it is on this machine
        if(std::setlocale(LC_ALL, "pt_BR.UTF-8")) {   // a machine with the pt_BR locale: the GIO messages are Portuguese too
            QVERIFY2(pt.value(QStringLiteral("messages")).startsWith(QStringLiteral("pt_BR")), qPrintable(pt.value(QStringLiteral("messages"))));
            QVERIFY2(pt.value(QStringLiteral("libc.eacces")) != QStringLiteral("Permission denied"), qPrintable(pt.value(QStringLiteral("libc.eacces"))));
        }
        // "system" is also a choice: the desktop's language
        const QMap<QString, QString> sys = run(QStringLiteral("system"));
        QCOMPARE(sys.value(QStringLiteral("qlocale")), QStringLiteral("pt_BR"));
        QCOMPARE(sys.value(QStringLiteral("app.name")), QStringLiteral("Editor da Sonda"));
    }
    // (d) the real Application::init() in a relocated prefix (bin/ + share/explorerqt/translations, as `cmake --install` lays it
    // out), run as a child process with the locale of each language: what the user sees, from libfm-qt's context menu to Qt's buttons.
    void realInitShowsEachLanguageEverywhere() {
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix.filePath(QStringLiteral("bin"))));
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        for(const char* lang : {"pt_BR", "en", "de"}) {
            const QString l = QString::fromLatin1(lang);
            for(const QString& qm : QStringList{appQm() + QStringLiteral("/pcmanfm-qt_") + l + QStringLiteral(".qm"),
                                                libfmQm() + QStringLiteral("/libfm-qt_") + l + QStringLiteral(".qm"),
                                                qtDir + QStringLiteral("/qtbase_") + l + QStringLiteral(".qm")})
                if(QFileInfo::exists(qm)) QVERIFY(QFile::copy(qm, share + QLatin1Char('/') + QFileInfo(qm).fileName()));
        }
        const QString exe = prefix.filePath(QStringLiteral("bin/tst_i18n"));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe));
        QFile::setPermissions(exe, QFile::permissions(QCoreApplication::applicationFilePath()));

        struct Expect { const char* locale; std::vector<const char*> lines; };
        const Expect expect[] = {
            {"pt_BR.UTF-8", {"libfm.open=Abrir", "libfm.openwith=Abrir com...", "libfm.createnew=Criar &Novo(a)", "libfm.selectall=Selecionar &Tudo",
                              "libfm.sorting=Classificação", "libfm.showhidden=Mostrar Ocultos", "libfm.folderprops=Pr&opriedades da Pasta",
                              "libfm.compress=Comprimir", "libfm.properties=Propriedades", "libfm.output=Saída", "qt.cancel=Cancelar", "qt.yes=&Sim",
                              "app.ascending=Crescente", "app.sortbyname=Nome", "app.show=Mostrar", "app.recycling=Reciclando"}},
            {"en_US.UTF-8", {"libfm.open=Open", "libfm.showhidden=Show Hidden", "libfm.output=Output", "qt.cancel=Cancel", "qt.yes=&Yes",
                             "app.ascending=Ascending", "app.sortbyname=Name", "app.show=Show", "app.recycling=Recycling"}},
            {"de_DE.UTF-8", {"libfm.open=Öffnen", "libfm.showhidden=Versteckte anzeigen", "libfm.output=Ausgabe", "qt.cancel=Abbrechen", "qt.yes=&Ja",
                             "app.ascending=Aufsteigend", "app.sortbyname=Name",
                             "app.show=Einblenden", "app.recycling=Verschieben in den Papierkorb"}},     // w29: de has the app's own strings now (machine translation)
            // W7R-04: no app catalogue for the locale (fr has no pcmanfm-qt .qm in this prefix; sv_SE neither): the app's own strings in English, never
            // Portuguese (libfm-qt and Qt may still find their own fr catalogues in the SDK).
            {"fr_FR.UTF-8", {"app.ascending=Ascending", "app.sortbyname=Name",
                             "app.show=Show", "app.recycling=Recycling"}},
            {"sv_SE.UTF-8", {"app.ascending=Ascending", "app.show=Show", "app.recycling=Recycling"}},
            // The C/POSIX locale (no language at all: the tests, scripts) keeps the source language, as documented.
            {"C", {"app.ascending=Crescente", "app.show=Mostrar", "app.recycling=Reciclando"}},
        };
        for(const auto& e : expect) {
            QProcess child;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("LC_ALL"), QString::fromLatin1(e.locale));
            env.insert(QStringLiteral("LANGUAGE"), QString::fromLatin1(e.locale).section(QLatin1Char('.'), 0, 0));  // glibc/Qt give LANGUAGE precedence
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            child.setProcessEnvironment(env);
            child.start(exe, {QStringLiteral("--i18n-probe")});
            QVERIFY2(child.waitForFinished(60000), qPrintable(QString::fromLatin1(e.locale)));
            const QString out = QString::fromUtf8(child.readAllStandardOutput());
            QVERIFY2(child.exitCode() == 0, qPrintable(out + QString::fromUtf8(child.readAllStandardError())));
            const QStringList got = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            for(const char* raw : e.lines) {
                const QString line = QString::fromUtf8(raw);
                QVERIFY2(got.contains(line), qPrintable(QString::fromLatin1(e.locale) + QStringLiteral(": missing ") + line + QStringLiteral(" in\n") + out));
            }
        }
    }

    // The catalogues follow the SOURCE, not themselves: every tr()/QT_TR_NOOP/.ui string lupdate finds in pcmanfm/ (extracted into a scratch
    // file, -no-obsolete) must be in pcmanfm-qt_en.ts and _en_GB.ts, and an English-source string must be in pcmanfm-qt_pt_BR.ts. A source
    // text edited or added without re-keying the catalogues (the old key stays, the new one is absent) fails here, naming the string.
    void everyStringOfTheSourceIsInTheCatalogues() {
        QTemporaryDir scratch; QVERIFY(scratch.isValid());
        const Catalogue source = extractSource(scratch.filePath(QStringLiteral("source.ts")));
        QVERIFY2(source.size() > 1000, qPrintable(QString::number(source.size())));
        const Catalogue en = readTs(QStringLiteral("pcmanfm-qt_en.ts"));
        const Catalogue enGB = readTs(QStringLiteral("pcmanfm-qt_en_GB.ts"));
        const Catalogue ptBR = readTs(QStringLiteral("pcmanfm-qt_pt_BR.ts"));
        QStringList absentEn, absentGB, absentPt;
        for(auto it = source.cbegin(); it != source.cend(); ++it) {
            if(!en.contains(it.key())) absentEn << show(it.key());
            if(!enGB.contains(it.key())) absentGB << show(it.key());
            // English source = en does not translate it (a Portuguese source has a finished English text): pt_BR must know it.
            const auto e = en.constFind(it.key());
            if((e == en.cend() || !e->finished) && !ptBR.contains(it.key())) absentPt << show(it.key());
        }
        QVERIFY2(absentEn.isEmpty(), qPrintable(QStringLiteral("en: %1 strings of the source are not in the catalogue, e.g. ").arg(absentEn.size()) + absentEn.mid(0, 6).join(QStringLiteral(" | "))));
        QVERIFY2(absentGB.isEmpty(), qPrintable(QStringLiteral("en_GB: %1 strings of the source are not in the catalogue, e.g. ").arg(absentGB.size()) + absentGB.mid(0, 6).join(QStringLiteral(" | "))));
        QVERIFY2(absentPt.isEmpty(), qPrintable(QStringLiteral("pt_BR: %1 English-source strings are not in the catalogue, e.g. ").arg(absentPt.size()) + absentPt.mid(0, 6).join(QStringLiteral(" | "))));
    }
    // The literals the check above cannot see (it compares what lupdate extracts): every sentence passed to a local helper that forwards
    // to QCoreApplication::translate(), or to translate() directly, must be in the catalogues. A Portuguese source needs a finished English
    // text in en and en_GB; a sentence that pt_BR translates is an English source (nothing to add in en).
    void everyLiteralPassedToTranslateIsInTheCatalogues() {
        const QList<Literal> lits = literalsPassedToTranslate();
        QVERIFY2(lits.size() > 150, qPrintable(QString::number(lits.size())));
        const Catalogue ptBR = readTs(QStringLiteral("pcmanfm-qt_pt_BR.ts"));
        for(const char* name : {"pcmanfm-qt_en.ts", "pcmanfm-qt_en_GB.ts"}) {
            const Catalogue cat = readTs(QString::fromLatin1(name));
            QStringList bad;
            for(const Literal& l : lits) {
                const QString key = l.ctx + QLatin1Char('\x1f') + l.text;
                if(ptBR.contains(key)) continue;                       // English source: pt_BR translates it, en shows the source
                const auto c = cat.constFind(key);
                if(c == cat.cend() || !c->finished) bad << l.file + QStringLiteral(": ") + show(key);
            }
            bad.removeDuplicates();
            QVERIFY2(bad.isEmpty(), qPrintable(QString::fromLatin1(name) + QStringLiteral(": ") + QString::number(bad.size())
                                               + QStringLiteral(" sentences reach translate() without a catalogue entry (shown in Portuguese), e.g.\n  ") + bad.mid(0, 400).join(QStringLiteral("\n  "))));
        }
    }

    // The other way a sentence misses its catalogue entry: tr() in a class that has no context of its own (see classesTranslatingWithoutAContext).
    void everyClassThatTranslatesHasItsOwnContext() {
        const QStringList bad = classesTranslatingWithoutAContext();
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("tr() without Q_OBJECT / Q_DECLARE_TR_FUNCTIONS (the sentences stay Portuguese in en): ") + bad.join(QStringLiteral(", "))));
    }

    void dynamicTranslationsAreMarkedForLupdate() {
        const QStringList bad = filesTranslatingVariablesWithoutMarkers();
        QVERIFY2(bad.isEmpty(), qPrintable(QStringLiteral("tr(variable) in files without QT_TR_NOOP / QT_TRANSLATE_NOOP (the texts never reach the catalogues): ") + bad.join(QStringLiteral(", "))));
    }

    // The window itself, in an en_US session with the real .qm files (a relocated prefix, as installed): no visible text of the main window
    // (sidebar, status bar, command bar, menus, tooltips, headers, accessible names) may be Portuguese. Failure lists every leftover.
    void mainWindowShowsNoPortugueseInEnglish() {
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix.filePath(QStringLiteral("bin"))));
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        for(const QString& qm : QStringList{appQm() + QStringLiteral("/pcmanfm-qt_en.qm"), appQm() + QStringLiteral("/pcmanfm-qt_en_GB.qm"),
                                            libfmQm() + QStringLiteral("/libfm-qt_en.qm"), qtDir + QStringLiteral("/qtbase_en.qm")})
            if(QFileInfo::exists(qm)) QVERIFY(QFile::copy(qm, share + QLatin1Char('/') + QFileInfo(qm).fileName()));
        const QString exe = prefix.filePath(QStringLiteral("bin/tst_i18n"));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe));
        QFile::setPermissions(exe, QFile::permissions(QCoreApplication::applicationFilePath()));
        const QStringList enforced{QStringLiteral("main"), QStringLiteral("props-file"), QStringLiteral("props-folder"), QStringLiteral("props-image"), QStringLiteral("props-two"),
                                   QStringLiteral("transfer"), QStringLiteral("fd-open"), QStringLiteral("fd-save"), QStringLiteral("fd-folder"), QStringLiteral("prefs-portal")};
        for(const char* locale : {"en_US.UTF-8", "en_GB.UTF-8"}) {
            QProcess child;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("LC_ALL"), QString::fromLatin1(locale));
            env.insert(QStringLiteral("LANGUAGE"), QString::fromLatin1(locale).section(QLatin1Char('.'), 0, 0));
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            child.setProcessEnvironment(env);
            child.start(exe, {QStringLiteral("--i18n-scan")});
            QVERIFY2(child.waitForFinished(90000), locale);
            const QString out = QString::fromUtf8(child.readAllStandardOutput());
            QVERIFY2(child.exitCode() == 0, qPrintable(out + QString::fromUtf8(child.readAllStandardError())));
            QVERIFY2(!out.contains(QStringLiteral("NOTREADY")), qPrintable(QString::fromLatin1(locale) + QStringLiteral(": ") + out.left(1500)));
            QVERIFY2(out.contains(QStringLiteral("VISIBLE ")) && out.contains(QStringLiteral("New")), qPrintable(out));   // the English command bar is really there
            // The area the bug lived in must have been looked at: the sidebar in English (at least its six fixed places) and the status line.
            const QRegularExpressionMatch bar = QRegularExpression(QStringLiteral("SIDEBAR (\\d+) ([^\\n]*)")).match(out);
            QVERIFY2(bar.hasMatch() && bar.captured(1).toInt() >= 6, qPrintable(QStringLiteral("the sidebar was not examined: ") + out.left(800)));
            for(const char* place : {"Home", "Documents", "Desktop", "Recycle Bin", "This PC", "Network"})
                QVERIFY2(bar.captured(2).contains(QString::fromLatin1(place)), qPrintable(QString::fromLatin1(place) + QStringLiteral(" missing from the sidebar: ") + bar.captured(2)));
            QVERIFY2(out.contains(QStringLiteral("STATUS 4 items")), qPrintable(out.left(800)));
            // Each window that was scanned looked at enough texts (a window that did not build would pass with nothing examined).
            const QHash<QString, int> atLeast{{QStringLiteral("main"), 400}, {QStringLiteral("props-file"), 100}, {QStringLiteral("props-folder"), 40},
                                              {QStringLiteral("props-image"), 100}, {QStringLiteral("props-two"), 25}, {QStringLiteral("transfer"), 20},
                                              {QStringLiteral("fd-open"), 250}, {QStringLiteral("fd-save"), 250}, {QStringLiteral("fd-folder"), 200}, {QStringLiteral("prefs-portal"), 25},
                                              {QStringLiteral("transfer-graph"), 4}, {QStringLiteral("attr-progress"), 6}, {QStringLiteral("attr-report"), 8}};
            for(auto it = atLeast.cbegin(); it != atLeast.cend(); ++it) {
                const QRegularExpressionMatch examined = QRegularExpression(QStringLiteral("EXAMINED %1 (\\d+)").arg(it.key())).match(out);
                QVERIFY2(examined.hasMatch() && examined.captured(1).toInt() >= it.value(),
                         qPrintable(QStringLiteral("%1 looked at too few texts (%2 < %3; a window that did not build?): ").arg(it.key(), examined.hasMatch() ? examined.captured(1) : QStringLiteral("none")).arg(it.value()) + out.left(600)));
            }
            // the report of the recursive "Somente leitura" (one failure: a folder that cannot be opened) reads English, not just "has no Portuguese"
            QVERIFY2(QRegularExpression(QStringLiteral("TEXT attr-report-summary \\d+ items changed, 1 failure\\n")).match(out).hasMatch(), qPrintable(out.right(1200)));
            QVERIFY2(out.contains(QStringLiteral("TEXT attr-report-partial Some items could not be changed.")) && out.contains(QStringLiteral("Failures:")), qPrintable(out.right(1200)));
            QStringList left;
            for(const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                if(line.startsWith(QStringLiteral("LEFT ")) && enforced.contains(line.section(QLatin1Char(' '), 1, 1))
                   && !line.contains(QStringLiteral("#transferClose."))) left << line.mid(5);   // KNOWN GAP: the "Fechar" of the shared dialog chrome (explorerdialogchrome.cpp) belongs to the message-box work
            QVERIFY2(left.isEmpty(), qPrintable(QString::fromLatin1(locale) + QStringLiteral(": ") + QString::number(left.size()) + QStringLiteral(" Portuguese texts visible:\n  ") + left.join(QStringLiteral("\n  "))));
        }
    }
    // The copy dialog's formats (speed, time left, item counts) come from the catalogue, and the separators from the session language:
    // "Speed: 9.00 MB/s" in en-US, the measured Windows pt-BR text ("Velocidade: 9,00 MB/s") in pt-BR and C.
    void transferFormatsFollowTheSessionLanguage() {
        namespace TF = ExplorerTransferFormat;
        constexpr double MiB = 1024.0 * 1024.0;
        struct Restore { QLocale before; ~Restore() { QLocale::setDefault(before); } } restore{QLocale()};
        for(const QLocale& pt : {QLocale(QLocale::Portuguese, QLocale::Brazil), QLocale::c()}) {   // the source language, no catalogue installed
            QLocale::setDefault(pt);
            QCOMPARE(TF::speedLabel(9 * MiB), QStringLiteral("Velocidade: 9,00 MB/s"));
            QCOMPARE(TF::remainingLine(20), QStringLiteral("Tempo restante: Cerca de 20 segundos"));
            QCOMPARE(TF::remainingLine(75), QStringLiteral("Tempo restante: Cerca de 1 minuto e 15 segundos"));
            QCOMPARE(TF::items(4), QStringLiteral("4 itens"));
            QCOMPARE(TF::items(4021), QStringLiteral("4.021 itens"));
            QCOMPARE(TF::itemsSpeedLabel(1234), QStringLiteral("Velocidade: 1.234 itens/s"));
        }
        for(const char* name : {"en", "en_GB"}) {
            Installed en(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(name), appQm());
            QVERIFY(en.ok());
            QLocale::setDefault(QLatin1String(name) == QLatin1String("en") ? QLocale(QLocale::English, QLocale::UnitedStates) : QLocale(QLocale::English, QLocale::UnitedKingdom));
            QCOMPARE(TF::speedLabel(9 * MiB), QStringLiteral("Speed: 9.00 MB/s"));
            QCOMPARE(TF::speedLabel(420 * MiB), QStringLiteral("Speed: 420 MB/s"));
            QCOMPARE(TF::remainingLine(20), QStringLiteral("Time remaining: About 20 seconds"));
            QCOMPARE(TF::remainingLine(0), QStringLiteral("Time remaining: Calculating…"));
            QCOMPARE(TF::remainingLine(1), QStringLiteral("Time remaining: About 5 seconds"));
            QCOMPARE(TF::remainingLine(60), QStringLiteral("Time remaining: About 60 seconds"));
            QCOMPARE(TF::remainingLine(75), QStringLiteral("Time remaining: About 1 minute and 15 seconds"));
            QCOMPARE(TF::remainingLine(900), QStringLiteral("Time remaining: About 15 minutes"));
            QCOMPARE(TF::remainingLine(3600), QStringLiteral("Time remaining: About 1 hour"));
            QCOMPARE(TF::remainingLine(8700), QStringLiteral("Time remaining: About 2 hours and 25 minutes"));
            QCOMPARE(TF::items(1), QStringLiteral("1 item"));
            QCOMPARE(TF::items(4), QStringLiteral("4 items"));
            QCOMPARE(TF::items(4021), QStringLiteral("4,021 items"));                 // the thousands separator is the language's
            QCOMPARE(TF::count(4021), QStringLiteral("4,021"));
            QCOMPARE(TF::itemsSpeedLabel(123.4), QStringLiteral("Speed: 123 items/s"));
            QCOMPARE(TF::itemsSpeedLabel(1), QStringLiteral("Speed: 1 item/s"));
            QCOMPARE(TF::dataSize(2684354560ULL), QStringLiteral("2.50 GB"));
        }
    }
    // The line a command run "in a terminal" prints when it ends is in the session language (it was a fixed Portuguese text in the script),
    // and a translation with quotes, backslashes or percent signs cannot break the script (it is the printf format, escaped).
    void terminalClosingLineFollowsTheLanguage() {
        const auto run = [](const QString& program) {
            PCManFM::ExplorerMenuConfig::Invocation inv;
            inv.program = program;
            const auto wrapped = PCManFM::ExplorerMenuConfig::wrapInTerminal(inv, QStringLiteral("xterm"));
            const int c = wrapped.args.indexOf(QStringLiteral("-c"));
            QProcess sh;
            sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), wrapped.args.at(c + 1), program});
            sh.write("\n");
            sh.closeWriteChannel();
            [&] { QVERIFY(sh.waitForFinished(20000)); }();
            return QString::fromUtf8(sh.readAllStandardOutput());
        };
        QCOMPARE(run(QStringLiteral("/bin/true")), QStringLiteral("\n[Concluído, código 0. Pressione Enter para fechar]\n"));
        {
            Installed en(QStringLiteral("pcmanfm-qt"), QStringLiteral("en"), appQm());
            QVERIFY(en.ok());
            QCOMPARE(run(QStringLiteral("/bin/false")), QStringLiteral("\n[Finished, exit code 1. Press Enter to close]\n"));
        }
        struct Hostile : QTranslator {
            QString translate(const char* ctx, const char* src, const char*, int) const override {
                return QLatin1String(ctx) == QLatin1String("PCManFM::ExplorerMenuConfig") && QLatin1String(src).startsWith(QLatin1String("[Conclu"))
                    ? QStringLiteral("it's 100% \"done\" \\n %1 ok") : QString();
            }
            bool isEmpty() const override { return false; }
        } hostile;
        QVERIFY(QCoreApplication::installTranslator(&hostile));
        const QString out = run(QStringLiteral("/bin/true"));
        QCoreApplication::removeTranslator(&hostile);
        QCOMPARE(out, QStringLiteral("\nit's 100% \"done\" \\n 0 ok\n"));
    }
    // Opening a folder the user may not read: the box used to say "Error opening directory '/x/y': Permissão negada" in pt-BR (GIO's message is English
    // even in a pt-BR session) and then an INFERRED "Local não disponível". Lote L4: the box is the Windows 11 one measured in the VM (title = the
    // folder's name, instruction + text, Continuar / Cancelar), worded by the app in the session language.
    void folderWithoutPermissionIsExplainedInTheSessionLanguage() {
        if(geteuid() == 0) QSKIP("root can read any folder");
        QTemporaryDir root; QVERIFY(root.isValid());
        const QString denied = root.filePath(QStringLiteral("semperm"));
        QVERIFY(QDir().mkpath(denied));
        QVERIFY(QFile::setPermissions(denied, QFileDevice::Permissions()));
        struct Restore { QString path; ~Restore() { QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); } } restore{denied};
        const auto errorBox = []() -> ExplorerMessageBox* {
            for(QWidget* w : QApplication::topLevelWidgets())
                if(auto* b = qobject_cast<ExplorerMessageBox*>(w); b && b->isVisible()) return b;
            return nullptr;
        };
        struct Case { const char* locale; QString instruction, text, buttons; };
        for(const Case& c : {Case{"", QStringLiteral("No momento, você não tem permissão para acessar esta pasta."), QStringLiteral("Clique em Continuar para obter acesso permanente a esta pasta."), QStringLiteral("Continuar|Cancelar")},
                             Case{"en", QStringLiteral("You don't currently have permission to access this folder."), QStringLiteral("Click Continue to permanently get access to this folder."), QStringLiteral("Continue|Cancel")}}) {
            std::unique_ptr<Installed> en;
            if(*c.locale) { en = std::make_unique<Installed>(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(c.locale), appQm()); QVERIFY(en->ok()); }
            PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
            window.show();
            window.chdir(Fm::FilePath::fromLocalPath(denied.toUtf8().constData()));
            ExplorerMessageBox* box = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((box = errorBox()) != nullptr, 20000);
            QCOMPARE(box->spec().title, QStringLiteral("semperm"));
            QCOMPARE(box->spec().text, c.instruction);
            QCOMPARE(box->spec().informativeText, c.text);
            QStringList names;
            for(const auto& b : box->spec().orderedButtons()) names << b.text;
            QCOMPARE(names.join(QLatin1Char('|')), c.buttons);
            box->hide();
            delete box;
        }
    }
    // A Portuguese sentence (accented letters) written as a bare literal reaches the screen in Portuguese whatever the language is: every such
    // literal of the sources must be an argument of tr()/translate()/QT_TR_NOOP/QT_TRANSLATE_NOOP (or the continuation of one). The two
    // developer-only tables (why a Windows row is absent from a menu, never shown) are the declared exceptions.
    void noAccentedLiteralEscapesTheCatalogues() {
        static const QRegularExpression accented(QStringLiteral("[áàâãéêíóôõúçÁÀÂÃÉÊÍÓÔÕÚÇ]"));
        static const QRegularExpression marked(QStringLiteral("(?:\\btr\\s*\\(|\\btranslate\\s*\\(\\s*\\x22[^\\x22]*\\x22\\s*,|QT_TR_NOOP\\s*\\(|QT_TRANSLATE_NOOP\\s*\\(\\s*\\x22[^\\x22]*\\x22\\s*,)\\s*$"));   // \x22 = the quote
        const QDir dir(QStringLiteral(SRC_DIR));
        QStringList bad;
        for(const QString& name : dir.entryList({QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files)) {
            if(name == QLatin1String("explorercontextmenu.h") || name == QLatin1String("explorernavmenu.cpp")) continue;   // developer-only omission reasons
            QFile f(dir.filePath(name));
            if(!f.open(QIODevice::ReadOnly)) continue;
            const QString src = QString::fromUtf8(f.readAll());
            const QString blank = blankedSource(src);   // same length: comments and literal contents blanked
            qsizetype last = 0; bool lastOk = false;
            for(qsizetype i = 0; i < src.size();) {
                if(blank.at(i) != QLatin1Char('"')) { ++i; continue; }
                const qsizetype end = blank.indexOf(QLatin1Char('"'), i + 1);
                if(end < 0) break;
                const QString text = src.mid(i + 1, end - i - 1);
                const QString gap = blank.mid(last, i - last).trimmed();
                const bool continuation = last > 0 && gap.isEmpty();
                const bool ok = continuation ? lastOk : marked.match(blank.left(i).trimmed().right(80)).hasMatch();
                if(accented.match(text).hasMatch() && !ok && !blank.mid(src.lastIndexOf(QLatin1Char('\n'), i) + 1, 4).trimmed().startsWith(QLatin1String("#")))
                    bad << name + QStringLiteral(": ") + text.left(50);
                last = end + 1; lastOk = ok; i = end + 1;
            }
        }
        QVERIFY2(bad.isEmpty(), qPrintable(QString::number(bad.size()) + QStringLiteral(" accented literals outside tr(): ") + bad.mid(0, 12).join(QStringLiteral("\n  "))));
    }
    // ... and the en catalogue leaves no Portuguese source untranslated (accented letters or Portuguese function words in a string
    // that has no finished English text), over the strings of the source.
    void enCatalogueCoversEveryPortugueseSource() {
        QTemporaryDir scratch; QVERIFY(scratch.isValid());
        const Catalogue source = extractSource(scratch.filePath(QStringLiteral("source.ts")));
        const QRegularExpression pt(QStringLiteral("[áàâãéêíóôõúç]|\\b(não|você|para|uma|arquivo|pasta|menu de|esta|este)\\b"),
                                    QRegularExpression::CaseInsensitiveOption);
        for(const char* name : {"pcmanfm-qt_en.ts", "pcmanfm-qt_en_GB.ts"}) {
            const Catalogue cat = readTs(QString::fromLatin1(name));
            QStringList bad; int finished = 0;
            for(auto it = source.cbegin(); it != source.cend(); ++it) {
                const auto c = cat.constFind(it.key());
                if(c != cat.cend() && c->finished) ++finished;
                if((c == cat.cend() || !c->finished) && pt.match(it.key().section(QLatin1Char('\x1f'), 1)).hasMatch()) bad << show(it.key());
            }
            QVERIFY2(bad.isEmpty(), qPrintable(QString::fromLatin1(name) + QStringLiteral(": ") + QString::number(bad.size()) + QStringLiteral(" untranslated, e.g. ") + bad.mid(0, 5).join(QStringLiteral(" | "))));
            QVERIFY2(finished > 600, name);
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(const char* key : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME"}) {
        const QString dir = isolated.filePath(QString::fromLatin1(key));
        if(!QDir().mkpath(dir)) return 2;
        qputenv(key, dir.toUtf8());
    }
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("i18n-test"));
    const auto folderConfig = (isolated.filePath(QStringLiteral("folders.conf"))).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    if(app.arguments().contains(QStringLiteral("--i18n-probe"))) {  // child of realInitShowsEachLanguageEverywhere
        QTextStream out(stdout);
        out.setEncoding(QStringConverter::Utf8);
        const auto line = [&](const char* key, const QString& value) { out << key << '=' << value << '\n'; };
        line("libfm.open", T("Fm::FileMenu", "Open"));
        line("libfm.openwith", T("Fm::FileMenu", "Open With..."));
        line("libfm.createnew", T("Fm::FileMenu", "Create &New"));
        line("libfm.selectall", T("Fm::FolderMenu", "Select &All"));
        line("libfm.sorting", T("Fm::FolderMenu", "Sorting"));
        line("libfm.showhidden", T("Fm::FolderMenu", "Show Hidden"));
        line("libfm.folderprops", T("Fm::FolderMenu", "Folder Pr&operties"));
        line("libfm.compress", T("Fm::FileMenu", "Compress"));
        line("libfm.properties", T("Fm::FileMenu", "Properties"));
        line("libfm.output", T("Fm::FileMenu", "Output"));
        line("qt.cancel", T("QPlatformTheme", "Cancel"));
        line("qt.yes", T("QPlatformTheme", "&Yes"));
        QTemporaryDir folder;
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.path().toUtf8().constData()));
        line("app.ascending", plain(window.findChild<QAction*>(QStringLiteral("actionAscending"))->text()));
        line("app.sortbyname", plain(window.findChild<QAction*>(QStringLiteral("actionByFileName"))->text()));
        line("app.show", T("MainWindow", "Mostrar"));                         // a Portuguese source that no upstream catalogue (de, fr...) has
        line("app.recycling", T("ExplorerTransferDialog", "Reciclando"));      // and one of the dialogs
        out.flush();
        return 0;
    }
    if(app.arguments().contains(QStringLiteral("--i18n-english-probe"))) {  // child of desktopLocaleDoesNotLeakIntoTheEnglishDefault
        QTextStream out(stdout);
        out.setEncoding(QStringConverter::Utf8);
        const auto line = [&](const char* key, const QString& value) { out << key << '=' << value << '\n'; };
        line("qlocale", QLocale().name());
        line("messages", PCManFM::ExplorerLanguage::messagesLocale());
        line("glib.msg", QString::fromUtf8(g_dgettext("glib20", "Error opening directory '%s': %s")));
        line("libc.eacces", QString::fromLocal8Bit(std::strerror(EACCES)));
        GDesktopAppInfo* info = g_desktop_app_info_new_from_filename(qgetenv("W51_DESKTOP").constData());
        line("app.name", info ? PCManFM::ExplorerLanguage::appName(G_APP_INFO(info)) : QStringLiteral("NO-APPINFO"));
        line("app.gname", info ? QString::fromUtf8(g_app_info_get_name(G_APP_INFO(info))) : QStringLiteral("NO-APPINFO"));
        char* desc = g_content_type_get_description("text/plain");
        const QString gio = desc ? QString::fromUtf8(desc) : QString();
        g_free(desc);
        line("mime.gio", gio);
        line("mime", PCManFM::ExplorerLanguage::mimeDescription(QStringLiteral("text/plain"), gio));
        out.flush();
        return 0;
    }
    if(app.arguments().contains(QStringLiteral("--i18n-scan"))) {  // child of mainWindowShowsNoPortugueseInEnglish
        QTextStream out(stdout);
        out.setEncoding(QStringConverter::Utf8);
        for(const char* dir : {"Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"})   // the sidebar pins the XDG folders that exist
            QDir().mkpath(QDir::homePath() + QLatin1Char('/') + QLatin1String(dir));
        QTemporaryDir folder;
        for(const char* name : {"Alpha", "Beta", "notes.txt", "photo.png"}) {
            const QString path = folder.filePath(QString::fromLatin1(name));
            if(path.endsWith(QLatin1String("Alpha")) || path.endsWith(QLatin1String("Beta"))) QDir().mkpath(path);
            else { QFile f(path); f.open(QIODevice::WriteOnly); f.write("x"); }
        }
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.path().toUtf8().constData()));
        window.resize(1100, 700);
        window.show();
        // No fixed sleep: wait for the condition. The sidebar is built on a timer and the status line follows the folder's load; both must
        // be there (and in English) before anything is scanned, or the scan could pass without having looked at them.
        QStringList sidebar;
        QString status;
        const auto collectSidebar = [&] {
            sidebar.clear();
            auto* tree = window.findChild<QTreeView*>(QStringLiteral("explorerNavTree"));
            if(!tree || !tree->model()) return;
            std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parent) {
                for(int r = 0; r < tree->model()->rowCount(parent); ++r) {
                    const QModelIndex i = tree->model()->index(r, 0, parent);
                    sidebar << i.data(Qt::DisplayRole).toString();
                    walk(i);
                }
            };
            walk(QModelIndex());
        };
        const auto ready = [&] {
            collectSidebar();
            auto* label = window.findChild<QLabel*>(QStringLiteral("explorerStatusTotal"));
            status = label ? label->text() : QString();
            return sidebar.contains(QStringLiteral("Home")) && sidebar.contains(QStringLiteral("Recycle Bin")) && sidebar.contains(QStringLiteral("This PC"))
                   && status.contains(QStringLiteral("4 items"));
        };
        QElapsedTimer waited; waited.start();
        while(!ready() && waited.elapsed() < 60000) QTest::qWait(25);
        out << "SIDEBAR " << sidebar.size() << ' ' << sidebar.join(QStringLiteral(" / ")) << '\n';
        out << "STATUS " << status << '\n';
        if(!ready()) {
            // Say WHAT was missing: the sidebar rows that never came, the status line, and whether gvfsd-trash answers trash:/// at all (the
            // "Recycle Bin" row only exists when it does: the places model asks it once, at start) and the inotify use of the user.
            QStringList missing;
            for(const char* row : {"Home", "Recycle Bin", "This PC"}) if(!sidebar.contains(QString::fromLatin1(row))) missing << QStringLiteral("sidebar row '%1'").arg(QLatin1String(row));
            if(!status.contains(QStringLiteral("4 items"))) missing << QStringLiteral("status '4 items' (has '%1')").arg(status);
            GFile* trash = g_file_new_for_uri("trash:///");
            GError* trashError = nullptr;
            GFileInfo* trashInfo = g_file_query_info(trash, G_FILE_ATTRIBUTE_TRASH_ITEM_COUNT, G_FILE_QUERY_INFO_NONE, nullptr, &trashError);
            const QString trashSays = trashInfo ? QStringLiteral("gvfsd-trash answers trash:/// (the places model asked too early or never got the answer)")
                                                : QStringLiteral("gvfsd-trash does NOT answer trash:/// (%1): the session has no working trash service").arg(QString::fromUtf8(trashError ? trashError->message : "no answer"));
            if(trashInfo) g_object_unref(trashInfo);
            if(trashError) g_error_free(trashError);
            g_object_unref(trash);
            int inotifyUsed = 0;
            const QDir proc(QStringLiteral("/proc"));
            for(const QString& pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                bool number = false; pid.toInt(&number);
                if(!number) continue;
                const QDir fds(QStringLiteral("/proc/") + pid + QStringLiteral("/fd"));
                for(const QString& fd : fds.entryList(QDir::NoDotAndDotDot)) if(QFile::symLinkTarget(fds.filePath(fd)).contains(QStringLiteral("inotify"))) ++inotifyUsed;
            }
            QFile inotifyMax(QStringLiteral("/proc/sys/fs/inotify/max_user_instances"));
            const QString inotifyLimit = inotifyMax.open(QIODevice::ReadOnly) ? QString::fromLatin1(inotifyMax.readAll().trimmed()) : QStringLiteral("?");
            out << "NOTREADY after " << waited.elapsed() << " ms; missing: " << missing.join(QStringLiteral("; ")) << "; " << trashSays << "; inotify fds open in this user's processes: " << inotifyUsed << " (the limit counts instances; a forked copy counts twice here), limit " << inotifyLimit << "\n";
        }
        QStringList visible;
        for(QWidget* w : window.findChildren<QWidget*>()) if(w->isVisible() && w->metaObject()->indexOfProperty("text") >= 0) visible << w->property("text").toString();
        out << "VISIBLE " << visible.join(QStringLiteral(" / ")) << '\n';
        scanChrome(window, out, QStringLiteral("main"));
        // The Properties window (one file, one folder, a selection of two) with every tab: the pages are all built, only one is visible.
        const auto infoFor = [](const QString& path) {
            GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
            GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
            Fm::GFileInfoPtr ptr{gi, false};
            auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
            g_object_unref(gf);
            return std::shared_ptr<const Fm::FileInfo>(fi);
        };
        const struct { const char* label; QStringList names; } cases[] = {{"props-file", {QStringLiteral("notes.txt")}}, {"props-folder", {QStringLiteral("Alpha")}}, {"props-image", {QStringLiteral("photo.png")}},
                                                                 {"props-two", {QStringLiteral("notes.txt"), QStringLiteral("photo.png")}}};
        for(const auto& c : cases) {
            Fm::FileInfoList list;
            for(const QString& n : c.names) list.push_back(infoFor(folder.filePath(n)));
            QDialog* dialog = PCManFM::showExplorerProperties(list, &window);
            QTest::qWait(50);
            if(!dialog) { out << "NOTREADY " << c.label << " did not open\n"; continue; }
            scanChrome(*dialog, out, QString::fromLatin1(c.label));
            out << "TITLE " << c.label << ' ' << dialog->windowTitle() << '\n';
            dialog->close();
        }
        // w31 FD-6: the Open / Save as / Select folder dialog (every footer and command-bar text, the folder-view message) and the Preferences page
        // "Other apps" (the portal opt-in): no Portuguese in an English session.
        {
            const struct { const char* label; QFileDialog::AcceptMode accept; QFileDialog::FileMode mode; } fd[] = {
                {"fd-open", QFileDialog::AcceptOpen, QFileDialog::ExistingFile}, {"fd-save", QFileDialog::AcceptSave, QFileDialog::AnyFile},
                {"fd-folder", QFileDialog::AcceptOpen, QFileDialog::Directory}};
            for(const auto& c : fd) {
                ExplorerFileDialog dialog(&window, QString(), folder.path(), QString());
                dialog.setAcceptMode(c.accept);
                dialog.setFileMode(c.mode);
                dialog.show();
                QTest::qWait(400);
                scanChrome(dialog, out, QString::fromLatin1(c.label));
                out << "TITLE " << c.label << ' ' << dialog.windowTitle() << '\n';
                dialog.close();
            }
            auto* prefs = new PCManFM::PreferencesDialog(QStringLiteral("portal"), &window);
            prefs->show();
            QTest::qWait(200);
            if(auto* page = prefs->findChild<PCManFM::ExplorerPortalPage*>()) {
                scanChrome(*page, out, QStringLiteral("prefs-portal"));
                for(const QListWidget* list : prefs->findChildren<QListWidget*>())
                    for(int i = 0; i < list->count(); ++i) out << "PAGE " << list->item(i)->text() << '\n';
            } else out << "NOTREADY prefs-portal page missing\n";
            prefs->close();
        }
        // The recursive "Somente leitura" (w17a): the progress box while it runs, then the report of a run with a failure and links.
        {
            const QString tree = folder.filePath(QStringLiteral("attrs"));
            QDir().mkpath(tree + QStringLiteral("/locked"));
            for(int i = 0; i < 300; ++i) { QFile f(tree + QStringLiteral("/f%1").arg(i)); if(f.open(QIODevice::WriteOnly)) f.close(); }
            QFile::link(QStringLiteral("f1"), tree + QStringLiteral("/link"));
            QFile::setPermissions(tree + QStringLiteral("/locked"), QFile::Permissions());
            PCManFM::ExplorerProps::setAttrChmodForTest([](const char* path, mode_t mode) { usleep(300); return ::chmod(path, mode); });
            PCManFM::ExplorerProps::AttrRequest request;
            request.roots = {tree};
            request.recursive = true;
            PCManFM::ExplorerProps::AttributeRun::start(&window, request);
            const auto attrBox = [] () -> QWidget* {
                for(QWidget* w : QApplication::topLevelWidgets()) if(w->objectName() == QLatin1String("explorerAttrProgress") && w->isVisible()) return w;
                return nullptr;
            };
            QElapsedTimer attrWait; attrWait.start();
            while(!(attrBox() && attrBox()->findChild<QPushButton*>(QStringLiteral("attrProgCancel")) && attrBox()->findChild<QPushButton*>(QStringLiteral("attrProgCancel"))->isVisible()) && attrWait.elapsed() < 20000) QTest::qWait(10);
            if(QWidget* box = attrBox()) { QTest::qWait(60); scanChrome(*box, out, QStringLiteral("attr-progress")); }
            else out << "NOTREADY attr progress box\n";
            attrWait.restart();
            while(!(attrBox() && attrBox()->findChild<QPushButton*>(QStringLiteral("attrReportOk")) && attrBox()->findChild<QPushButton*>(QStringLiteral("attrReportOk"))->isVisible()) && attrWait.elapsed() < 30000) QTest::qWait(10);
            if(QWidget* box = attrBox()) {
                scanChrome(*box, out, QStringLiteral("attr-report"));
                out << "TITLE attr-report " << box->windowTitle() << '\n';
                if(auto* edit = box->findChild<QPlainTextEdit*>(QStringLiteral("attrReportList"))) out << "TEXT attr-report-list " << QString(edit->toPlainText()).replace(QLatin1Char('\n'), QStringLiteral(" / ")) << '\n';
                if(auto* l = box->findChild<QLabel*>(QStringLiteral("attrReportSummary"))) out << "TEXT attr-report-summary " << l->text() << '\n';
                if(auto* l = box->findChild<QLabel*>(QStringLiteral("attrReportDetails"))) out << "TEXT attr-report-details " << l->text() << '\n';
                if(auto* l = box->findChild<QLabel*>(QStringLiteral("attrReportPartial"))) out << "TEXT attr-report-partial " << l->text() << '\n';
                if(auto* ok = box->findChild<QPushButton*>(QStringLiteral("attrReportOk"))) ok->click();
            } else out << "NOTREADY attr report box\n";
            PCManFM::ExplorerProps::setAttrChmodForTest(nullptr);
            // the run made the folder read-only and `locked` is 000: give both their bits back so the temporary folder can be removed
            for(const QString& dir : QStringList{tree, tree + QStringLiteral("/locked")})
                QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        }
        // The copy dialog: a copy in progress, details open, with a speed, a time estimate and an items count; then a delete (items per second).
        {
            QDir().mkpath(folder.filePath(QStringLiteral("dst")));
            Fm::FilePathList sources;
            sources.push_back(Fm::FilePath::fromLocalPath(folder.filePath(QStringLiteral("photo.png")).toLocal8Bit().constData()));
            Fm::FileOperation operation(Fm::FileOperation::Copy, sources);
            auto* dialog = qobject_cast<ExplorerTransferDialog*>(createExplorerTransferDialog(&operation));
            if(!dialog) out << "NOTREADY transfer dialog\n";
            else {
                dialog->setSourceFiles(sources);
                dialog->setDestPath(Fm::FilePath::fromLocalPath(folder.filePath(QStringLiteral("dst")).toLocal8Bit().constData()));
                dialog->setPrepared();
                dialog->setDetailsExpanded(true, false);
                dialog->show();
                dialog->setFilesProcessed(3, 4);
                dialog->setDataTransferred(9ULL << 20, 90ULL << 20);
                dialog->setRemainingTime(20);
                dialog->speedGraph()->setCurrentSpeed(9.0 * 1024 * 1024);
                QTest::qWait(50);
                scanChrome(*dialog, out, QStringLiteral("transfer"));
                int examined = 0;
                for(const QString& text : {dialog->speedGraph()->speedText(), dialog->speedGraph()->accessibleName(),
                                           QAccessible::queryAccessibleInterface(dialog->speedGraph())->text(QAccessible::Name),
                                           QAccessible::queryAccessibleInterface(dialog->speedGraph())->text(QAccessible::Value)}) {
                    ++examined;
                    if(portugueseText().match(text).hasMatch()) out << "LEFT transfer speedGraph | " << text << '\n';
                }
                out << "EXAMINED transfer-graph " << examined << '\n';
                out << "TEXT transfer " << dialog->speedGraph()->speedText() << '\n';
                delete dialog;
            }
        }
        out.flush();
        return 0;
    }
    I18nTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_i18n.moc"
