// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include <gio/gio.h>   // first: before Qt's `signals` keyword (g_content_type_is_a for isTextEditableMime)
#include "explorermenuconfig.h"
#include <QCoreApplication>
#include <functional>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>

namespace PCManFM {
namespace ExplorerMenuConfig {
namespace {

QString tr(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerMenuConfig", s); }
QString L(const char* s) { return QString::fromUtf8(s); }

constexpr unsigned kFile = 1u << int(TargetType::File), kFolder = 1u << int(TargetType::Folder), kDrive = 1u << int(TargetType::Drive),
                   kBackground = 1u << int(TargetType::Background);

// The catalogue: every entry of the context menus the application always had. Order = factory order within a surface.
// Separators of the factory layout sit between the groups marked by "|".
const QList<BuiltinInfo>& catalog() {
    static const QList<BuiltinInfo> list = [] {
        const Surface I = Surface::Item, B = Surface::Background;
        QList<BuiltinInfo> l;
        const auto add = [&](const char* id, const char* label, Surface s, unsigned t) { l.push_back(BuiltinInfo{id, label, s, t}); };
        add("open", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Abrir"), I, kFile | kFolder | kDrive);
        add("openNewTab", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Abrir em nova guia"), I, kFolder | kDrive);
        add("openNewWindow", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Abrir em nova janela"), I, kFolder | kDrive);
        add("pin", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Fixar no Acesso rápido"), I, kFolder | kDrive);
        add("editor", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Editar no editor de texto"), I, kFile);
        add("terminal", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Abrir no Terminal"), I, kFolder | kDrive);
        add("openWith", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Abrir com"), I, kFile | kFolder);
        add("extractTo", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Extrair Tudo…"), I, kFile);
        add("extractHere", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Extrair aqui"), I, kFile);
        add("copyPath", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Copiar como caminho"), I, kFile | kFolder);
        add("extras", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Outros itens do sistema"), I, kFile | kFolder);
        add("sendTo", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Enviar para"), I, kFile | kFolder);
        add("create", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Novo"), I, kFolder);
        add("cut", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Recortar"), I, kFile | kFolder);
        add("copy", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Copiar"), I, kFile | kFolder | kDrive);
        add("paste", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Colar"), I, kFolder);
        add("eject", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Ejetar"), I, kDrive);
        add("unTrash", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Restaurar"), I, kFile | kFolder);
        add("shortcut", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Criar atalho"), I, kFile | kFolder | kDrive);
        add("delete", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Excluir"), I, kFile | kFolder);
        add("rename", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Renomear"), I, kFile | kFolder | kDrive);
        add("properties", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Propriedades"), I, kFile | kFolder | kDrive);
        add("view", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Exibir"), B, kBackground);
        add("sort", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Classificar por"), B, kBackground);
        add("group", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Agrupar por"), B, kBackground);
        add("refresh", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Atualizar"), B, kBackground);
        add("paste", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Colar"), B, kBackground);
        add("terminal", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Abrir no Terminal"), B, kBackground);
        add("selectAll", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Selecionar tudo"), B, kBackground);
        add("showHidden", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Mostrar arquivos ocultos"), B, kBackground);
        add("extras", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Outros itens do sistema"), B, kBackground);
        add("create", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Novo"), B, kBackground);
        add("addNetwork", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Adicionar um local de rede"), B, kBackground);
        add("properties", QT_TRANSLATE_NOOP("PCManFM::ExplorerMenuEditor", "Propriedades"), B, kBackground);
        return l;
    }();
    return list;
}

// Factory groups: ids per group, separators "sep.f1", "sep.f2"... between them.
QList<QStringList> factoryGroups(Surface s) {
    if(s == Surface::Item)
        return {{L("open"), L("openNewTab"), L("openNewWindow"), L("pin"), L("editor"), L("terminal"), L("openWith")},
                {L("extractTo"), L("extractHere")}, {L("copyPath")}, {L("extras")}, {L("sendTo"), L("create")},
                {L("cut"), L("copy"), L("paste")}, {L("eject"), L("unTrash"), L("shortcut"), L("delete"), L("rename")}, {L("properties")}};
    return {{L("view"), L("sort"), L("group"), L("refresh")}, {L("paste"), L("terminal")}, {L("selectAll"), L("showHidden")}, {L("extras")},
            {L("create"), L("addNetwork")}, {L("properties")}};
}

unsigned allowedTypeBits(Surface s) { return s == Surface::Item ? (kFile | kFolder | kDrive) : kBackground; }

// Characters that make text lie about what it is: control characters (C0, DEL, C1), format characters (bidi overrides and isolates, zero-width
// joiners, BOM, soft hyphen, tag characters...), line/paragraph separators, lone surrogates and a few blank-looking letters. A label or a command
// holding one can show something other than what it does. `allowLayout`: a line break or a tab (an argument or a shell script may be multi-line).
bool unsafeCodePoint(char32_t cp, bool allowLayout) {
    if(allowLayout && (cp == U'\n' || cp == U'\t')) return false;
    switch(cp) {
    case 0xFEFF: case 0x115F: case 0x1160: case 0x3164: case 0xFFA0: case 0x2800: case 0x17B4: case 0x17B5: case 0x034F: return true;   // blank-looking letters/marks
    default: break;
    }
    switch(QChar::category(cp)) {
    case QChar::Other_Control: case QChar::Other_Format: case QChar::Other_Surrogate: case QChar::Separator_Line: case QChar::Separator_Paragraph:
        return true;
    default:
        return false;
    }
}
bool hasUnsafeChars(const QString& s, bool allowLayout = false) {
    for(int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        char32_t cp = c.unicode();
        if(c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) { cp = QChar::surrogateToUcs4(c, s.at(i + 1)); ++i; }
        else if(c.isSurrogate()) return true;   // unpaired
        if(unsafeCodePoint(cp, allowLayout)) return true;
    }
    return false;
}

QString quoteForDisplay(const QString& s) {
    if(s.isEmpty()) return QStringLiteral("''");
    static const QRegularExpression safe(QStringLiteral("\\A[A-Za-z0-9_@%+=:,./-]+\\z"));
    if(safe.match(s).hasMatch()) return s;
    // Anything that could break the one-line display (a line break, a tab, an escape sequence, an invisible character) is written as an escape
    // in $'...' form, so a displayed command can never be forged by its own content.
    bool escapes = false;
    QString body;
    for(int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        char32_t cp = c.unicode();
        if(c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) { cp = QChar::surrogateToUcs4(c, s.at(i + 1)); ++i; }
        if(cp == U'\n') { body += QStringLiteral("\\n"); escapes = true; }
        else if(cp == U'\t') { body += QStringLiteral("\\t"); escapes = true; }
        else if(cp == U'\r') { body += QStringLiteral("\\r"); escapes = true; }
        else if(cp == U'\\') body += QStringLiteral("\\\\");
        else if(cp == U'\'') body += QStringLiteral("\\'");
        else if(unsafeCodePoint(cp, false) || (cp < 0x20) || cp == 0x7f) { body += QStringLiteral("\\u{%1}").arg(quint32(cp), 4, 16, QLatin1Char('0')); escapes = true; }
        else body += QString::fromUcs4(&cp, 1);
    }
    if(escapes) return QStringLiteral("$'") + body + QLatin1Char('\'');
    QString q = s;
    q.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + q + QLatin1Char('\'');
}

// ---- placeholders ----------------------------------------------------------------------------------------------------------------
// Empty = fine. `whole`: the template is a complete argument (so %F/%N/%U may expand to several).
QString checkTemplate(const QString& t, bool allowMulti, bool allowItemPlaceholders = true) {
    for(int i = 0; i < t.size(); ++i) {
        if(t.at(i) != QLatin1Char('%')) continue;
        if(i + 1 >= t.size()) return tr("«%» solto no fim; use %% para um % literal.");
        const QChar c = t.at(i + 1);
        if(c == QLatin1Char('%')) { ++i; continue; }
        const QString name = QStringLiteral("%") + c;
        if(QStringLiteral("fndpu").contains(c)) {
            if(!allowItemPlaceholders && c != QLatin1Char('d') && c != QLatin1Char('p')) return tr("%1 não pode ser usado aqui.").arg(name);
            ++i;
            continue;
        }
        if(QStringLiteral("FNU").contains(c)) {
            if(!allowMulti || t != name) return tr("%1 expande para vários argumentos e precisa ser um argumento sozinho.").arg(name);
            ++i;
            continue;
        }
        return tr("Marcador desconhecido %1.").arg(name);
    }
    return {};
}

QString expandSingle(const QString& t, const QString& f, const QString& n, const QString& d, const QString& p, const QString& u) {
    QString out;
    for(int i = 0; i < t.size(); ++i) {
        const QChar c = t.at(i);
        if(c != QLatin1Char('%') || i + 1 >= t.size()) { out += c; continue; }
        const QChar k = t.at(++i);
        switch(k.unicode()) {
        case 'f': out += f; break;
        case 'n': out += n; break;
        case 'd': out += d; break;
        case 'p': out += p; break;
        case 'u': out += u; break;
        case '%': out += QLatin1Char('%'); break;
        default: out += QLatin1Char('%'); out += k; break;
        }
    }
    return out;
}

bool lossy(const Item& it) { return it.lossy || it.path.contains(QChar::ReplacementCharacter) || it.name.contains(QChar::ReplacementCharacter); }

// ---- JSON ------------------------------------------------------------------------------------------------------------------------
QString esc(const QString& s) { QString r = s; r.replace(QLatin1Char('~'), QStringLiteral("~0")); r.replace(QLatin1Char('/'), QStringLiteral("~1")); return r; }

QJsonArray toArray(const QStringList& l) { QJsonArray a; for(const auto& s : l) a.append(s); return a; }

QJsonObject entryToJson(const Entry& e) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), e.id);
    o.insert(QStringLiteral("type"), kindId(e.kind));
    if(e.kind == Kind::Builtin && !e.onlyCompatible) o.insert(QStringLiteral("onlyCompatibleFiles"), false);   // only the non-default value is written
    if(e.kind == Kind::Builtin || e.kind == Kind::Separator) return o;
    o.insert(QStringLiteral("label"), e.label);
    if(!e.icon.isEmpty()) o.insert(QStringLiteral("icon"), e.icon);
    o.insert(QStringLiteral("enabled"), e.enabled);
    if(e.kind == Kind::Custom) {
        QJsonObject c;
        c.insert(QStringLiteral("program"), e.command.program);
        c.insert(QStringLiteral("args"), toArray(e.command.args));
        c.insert(QStringLiteral("workDir"), e.command.workDir);
        c.insert(QStringLiteral("terminal"), e.command.inTerminal);
        c.insert(QStringLiteral("wait"), e.command.wait);
        c.insert(QStringLiteral("shell"), e.command.useShell);
        o.insert(QStringLiteral("command"), c);
    }
    QJsonObject f;
    f.insert(QStringLiteral("types"), toArray(e.filter.types));
    f.insert(QStringLiteral("include"), toArray(e.filter.include));
    f.insert(QStringLiteral("exclude"), toArray(e.filter.exclude));
    f.insert(QStringLiteral("minSelected"), e.filter.minSelected);
    f.insert(QStringLiteral("maxSelected"), e.filter.maxSelected);
    QStringList contexts;
    if(e.filter.classic) contexts << QStringLiteral("classic");
    if(e.filter.modern) contexts << QStringLiteral("modern");
    f.insert(QStringLiteral("contexts"), toArray(contexts));
    o.insert(QStringLiteral("filter"), f);
    if(e.kind == Kind::Submenu) {
        QJsonArray ch;
        for(const auto& c : e.children) ch.append(entryToJson(c));
        o.insert(QStringLiteral("children"), ch);
    }
    return o;
}

struct Parser {
    Q_DECLARE_TR_FUNCTIONS(PCManFM::ExplorerMenuConfig::Parser)   // its own context: a bare tr() would reach the namespace helper below
public:
    QList<Problem> errors;
    QList<Problem> warnings;
    int count = 0;

    void err(const QString& ptr, const QString& msg) { errors.push_back({ptr, msg}); }
    void warn(const QString& ptr, const QString& msg) { warnings.push_back({ptr, msg}); }

    bool keys(const QJsonObject& o, const QStringList& allowed, const QString& ptr) {
        bool ok = true;
        for(auto it = o.begin(); it != o.end(); ++it)
            if(!allowed.contains(it.key())) { err(ptr + QLatin1Char('/') + esc(it.key()), tr("Chave desconhecida.")); ok = false; }
        return ok;
    }
    bool str(const QJsonObject& o, const QString& key, const QString& ptr, QString* out, bool required = false) {
        const QJsonValue v = o.value(key);
        if(v.isUndefined()) { if(required) err(ptr + QLatin1Char('/') + key, tr("Campo obrigatório.")); return !required; }
        if(!v.isString()) { err(ptr + QLatin1Char('/') + key, tr("Deve ser um texto.")); return false; }
        *out = v.toString();
        return true;
    }
    bool boolean(const QJsonObject& o, const QString& key, const QString& ptr, bool* out) {
        const QJsonValue v = o.value(key);
        if(v.isUndefined()) return true;
        if(!v.isBool()) { err(ptr + QLatin1Char('/') + key, tr("Deve ser verdadeiro ou falso.")); return false; }
        *out = v.toBool();
        return true;
    }
    bool integer(const QJsonObject& o, const QString& key, const QString& ptr, int* out) {
        const QJsonValue v = o.value(key);
        if(v.isUndefined()) return true;
        const double d = v.toDouble(-1);
        if(!v.isDouble() || d != double(qint64(d)) || d < 0 || d > kMaxSelectionBound) {
            err(ptr + QLatin1Char('/') + key, tr("Deve ser um inteiro entre 0 e %1.").arg(kMaxSelectionBound));
            return false;
        }
        *out = int(d);
        return true;
    }
    bool strings(const QJsonObject& o, const QString& key, const QString& ptr, QStringList* out, int maxItems) {
        const QJsonValue v = o.value(key);
        if(v.isUndefined()) return true;
        if(!v.isArray()) { err(ptr + QLatin1Char('/') + key, tr("Deve ser uma lista de textos.")); return false; }
        const QJsonArray a = v.toArray();
        if(a.size() > maxItems) { err(ptr + QLatin1Char('/') + key, tr("Lista longa demais (máximo %1).").arg(maxItems)); return false; }
        bool ok = true;
        QStringList l;
        for(int i = 0; i < a.size(); ++i) {
            if(!a.at(i).isString()) { err(ptr + QLatin1Char('/') + key + QLatin1Char('/') + QString::number(i), tr("Deve ser um texto.")); ok = false; }
            else l << a.at(i).toString();
        }
        if(ok) *out = l;
        return ok;
    }

    void parseFilter(const QJsonValue& v, const QString& ptr, Filter* f) {
        if(v.isUndefined()) return;
        if(!v.isObject()) { err(ptr, tr("Deve ser um objeto.")); return; }
        const QJsonObject o = v.toObject();
        keys(o, {L("types"), L("include"), L("exclude"), L("minSelected"), L("maxSelected"), L("contexts")}, ptr);
        strings(o, QStringLiteral("types"), ptr, &f->types, 16);
        strings(o, QStringLiteral("include"), ptr, &f->include, kMaxPatterns);
        strings(o, QStringLiteral("exclude"), ptr, &f->exclude, kMaxPatterns);
        integer(o, QStringLiteral("minSelected"), ptr, &f->minSelected);
        integer(o, QStringLiteral("maxSelected"), ptr, &f->maxSelected);
        QStringList contexts;
        if(!o.value(QStringLiteral("contexts")).isUndefined() && strings(o, QStringLiteral("contexts"), ptr, &contexts, 8)) {
            f->classic = f->modern = false;
            for(int i = 0; i < contexts.size(); ++i) {
                if(contexts.at(i) == QLatin1String("classic")) f->classic = true;
                else if(contexts.at(i) == QLatin1String("modern")) f->modern = true;
                else err(ptr + QStringLiteral("/contexts/") + QString::number(i), tr("Contexto desconhecido «%1» (use classic ou modern).").arg(contexts.at(i)));
            }
        }
    }

    void parseCommand(const QJsonValue& v, const QString& ptr, Command* c) {
        if(v.isUndefined()) { err(ptr, tr("Campo obrigatório.")); return; }
        if(!v.isObject()) { err(ptr, tr("Deve ser um objeto.")); return; }
        const QJsonObject o = v.toObject();
        keys(o, {L("program"), L("args"), L("workDir"), L("terminal"), L("wait"), L("shell")}, ptr);
        str(o, QStringLiteral("program"), ptr, &c->program, true);
        strings(o, QStringLiteral("args"), ptr, &c->args, kMaxArgs);
        str(o, QStringLiteral("workDir"), ptr, &c->workDir);
        boolean(o, QStringLiteral("terminal"), ptr, &c->inTerminal);
        boolean(o, QStringLiteral("wait"), ptr, &c->wait);
        boolean(o, QStringLiteral("shell"), ptr, &c->useShell);
        if(c->useShell) warn(ptr + QStringLiteral("/shell"), tr("Executa no shell: o texto do programa é interpretado pelo /bin/sh."));
    }

    void parseEntry(const QJsonValue& v, const QString& ptr, int level, Entry* e) {
        if(++count > kMaxEntries) { if(count == kMaxEntries + 1) err(ptr, tr("Entradas demais (máximo %1).").arg(kMaxEntries)); return; }
        if(!v.isObject()) { err(ptr, tr("Deve ser um objeto.")); return; }
        const QJsonObject o = v.toObject();
        QString type;
        str(o, QStringLiteral("id"), ptr, &e->id, true);
        str(o, QStringLiteral("type"), ptr, &type, true);
        Kind kind = Kind::Custom;
        bool kindOk = true;
        if(type == QLatin1String("builtin")) kind = Kind::Builtin;
        else if(type == QLatin1String("custom")) kind = Kind::Custom;
        else if(type == QLatin1String("submenu")) kind = Kind::Submenu;
        else if(type == QLatin1String("separator")) kind = Kind::Separator;
        else { kindOk = false; if(!type.isEmpty()) err(ptr + QStringLiteral("/type"), tr("Tipo desconhecido «%1» (builtin, custom, submenu, separator).").arg(type)); }
        if(!kindOk) return;
        e->kind = kind;
        switch(kind) {
        case Kind::Builtin:
            // "Editar no editor de texto" has one option; a file without the key (every file written before it existed) means "on"
            if(e->id == QLatin1String(kEditorId)) {
                keys(o, {L("id"), L("type"), L("onlyCompatibleFiles")}, ptr);
                boolean(o, QStringLiteral("onlyCompatibleFiles"), ptr, &e->onlyCompatible);
            } else keys(o, {L("id"), L("type")}, ptr);
            break;
        case Kind::Separator:
            keys(o, {L("id"), L("type")}, ptr);
            break;
        case Kind::Custom:
            keys(o, {L("id"), L("type"), L("label"), L("icon"), L("enabled"), L("command"), L("filter")}, ptr);
            str(o, QStringLiteral("label"), ptr, &e->label, true);
            str(o, QStringLiteral("icon"), ptr, &e->icon);
            boolean(o, QStringLiteral("enabled"), ptr, &e->enabled);
            parseCommand(o.value(QStringLiteral("command")), ptr + QStringLiteral("/command"), &e->command);
            parseFilter(o.value(QStringLiteral("filter")), ptr + QStringLiteral("/filter"), &e->filter);
            break;
        case Kind::Submenu: {
            keys(o, {L("id"), L("type"), L("label"), L("icon"), L("enabled"), L("filter"), L("children")}, ptr);
            str(o, QStringLiteral("label"), ptr, &e->label, true);
            str(o, QStringLiteral("icon"), ptr, &e->icon);
            boolean(o, QStringLiteral("enabled"), ptr, &e->enabled);
            parseFilter(o.value(QStringLiteral("filter")), ptr + QStringLiteral("/filter"), &e->filter);
            if(level + 1 > kMaxSubmenuDepth) { err(ptr, tr("Submenus aninhados demais (máximo %1 níveis).").arg(kMaxSubmenuDepth)); break; }
            const QJsonValue ch = o.value(QStringLiteral("children"));
            if(ch.isUndefined()) break;
            if(!ch.isArray()) { err(ptr + QStringLiteral("/children"), tr("Deve ser uma lista.")); break; }
            const QJsonArray a = ch.toArray();
            for(int i = 0; i < a.size() && count <= kMaxEntries; ++i) {
                Entry child;
                parseEntry(a.at(i), ptr + QStringLiteral("/children/") + QString::number(i), level + 1, &child);
                e->children.push_back(child);
            }
            break;
        }
        }
    }

    void parseList(const QJsonValue& v, const QString& ptr, QList<Entry>* out) {
        if(v.isUndefined()) return;
        if(!v.isArray()) { err(ptr, tr("Deve ser uma lista.")); return; }
        const QJsonArray a = v.toArray();
        for(int i = 0; i < a.size() && count <= kMaxEntries; ++i) {
            Entry e;
            parseEntry(a.at(i), ptr + QLatin1Char('/') + QString::number(i), 0, &e);
            out->push_back(e);
        }
    }
};

// Pre-release draft (schemaVersion 0 or absent): "menu" instead of "menus"; the selection bounds were {"selection":{"min","max"}}.
void migrateEntryV0(QJsonObject* o) {
    QJsonValue fv = o->value(QStringLiteral("filter"));
    if(fv.isObject()) {
        QJsonObject f = fv.toObject();
        const QJsonValue sel = f.value(QStringLiteral("selection"));
        if(sel.isObject()) {
            const QJsonObject s = sel.toObject();
            if(s.contains(QStringLiteral("min"))) f.insert(QStringLiteral("minSelected"), s.value(QStringLiteral("min")));
            if(s.contains(QStringLiteral("max"))) f.insert(QStringLiteral("maxSelected"), s.value(QStringLiteral("max")));
            f.remove(QStringLiteral("selection"));
            o->insert(QStringLiteral("filter"), f);
        }
    }
    const QJsonValue ch = o->value(QStringLiteral("children"));
    if(ch.isArray()) {
        QJsonArray a = ch.toArray();
        for(int i = 0; i < a.size(); ++i) if(a.at(i).isObject()) { QJsonObject c = a.at(i).toObject(); migrateEntryV0(&c); a.replace(i, c); }
        o->insert(QStringLiteral("children"), a);
    }
}
QJsonObject migrateV0(QJsonObject root) {
    if(root.contains(QStringLiteral("menu")) && !root.contains(QStringLiteral("menus"))) {
        root.insert(QStringLiteral("menus"), root.value(QStringLiteral("menu")));
        root.remove(QStringLiteral("menu"));
    }
    QJsonValue mv = root.value(QStringLiteral("menus"));
    if(mv.isObject()) {
        QJsonObject menus = mv.toObject();
        for(const QString& k : menus.keys()) {
            if(!menus.value(k).isArray()) continue;
            QJsonArray a = menus.value(k).toArray();
            for(int i = 0; i < a.size(); ++i) if(a.at(i).isObject()) { QJsonObject o = a.at(i).toObject(); migrateEntryV0(&o); a.replace(i, o); }
            menus.insert(k, a);
        }
        root.insert(QStringLiteral("menus"), menus);
    }
    root.insert(QStringLiteral("schemaVersion"), 1);
    return root;
}

QString plainLabelOf(QString s) { s.remove(QLatin1Char('&')); return s; }

// ---- look-alike labels --------------------------------------------------------------------------------------------------------------
// The label of a custom entry must not read as a standard one («Excluir», «Colar»...): it would let a command pose as the real item. The
// comparison uses a simplified confusable SKELETON (Unicode UTS #39): case, spacing, punctuation, accents, the '&' mnemonic and compatibility
// forms are ignored; capital I, digit 1, '|' and l are one letter, as are O and 0; "rn" reads as m and "vv" as w; Cyrillic, Greek and Armenian
// letters that look Latin become that letter. It is a denylist of RENDERED look-alikes, not a proof: a rare font or script can still produce one
// (docs/fidelity/context-menu-customization.md, «Resíduo»). The command line is always shown in full in the tooltip and in the import review.
char32_t skeletonOf(char32_t cp) {
    // capital letters first (their lower-case twin may look different: Greek Η is H, η is n)
    static const QHash<char32_t, char32_t> upper = {
        {0x0391, U'a'}, {0x0392, U'b'}, {0x0395, U'e'}, {0x0396, U'z'}, {0x0397, U'h'}, {0x0399, U'l'}, {0x039A, U'k'}, {0x039C, U'm'}, {0x039D, U'n'}, {0x039F, U'o'},
        {0x03A1, U'p'}, {0x03A4, U't'}, {0x03A5, U'y'}, {0x03A7, U'x'},
        {0x0410, U'a'}, {0x0412, U'b'}, {0x0415, U'e'}, {0x041A, U'k'}, {0x041C, U'm'}, {0x041D, U'h'}, {0x041E, U'o'}, {0x0420, U'p'}, {0x0421, U'c'}, {0x0422, U't'},
        {0x0425, U'x'}, {0x0406, U'l'}, {0x0408, U'j'}, {0x0405, U's'}, {0x04C0, U'l'},
        {0x054D, U's'}, {0x0555, U'o'}, {0x053C, U'l'}, {0x0548, U'n'}, {0x054F, U't'}, {0x0531, U'u'}, {0x0545, U'j'}};
    static const QHash<char32_t, char32_t> lower = {
        {0x0430, U'a'}, {0x0435, U'e'}, {0x043E, U'o'}, {0x0440, U'p'}, {0x0441, U'c'}, {0x0445, U'x'}, {0x0443, U'y'}, {0x0456, U'i'}, {0x0458, U'j'},
        {0x0455, U's'}, {0x0501, U'd'}, {0x04BB, U'h'}, {0x051B, U'q'}, {0x051D, U'w'}, {0x043A, U'k'}, {0x0442, U't'}, {0x043D, U'h'}, {0x043C, U'm'}, {0x0432, U'b'},
        {0x0433, U'r'}, {0x03BF, U'o'}, {0x03BD, U'v'}, {0x03B1, U'a'}, {0x03B9, U'i'}, {0x03BA, U'k'}, {0x03C1, U'p'}, {0x03C5, U'u'}, {0x03C7, U'x'}, {0x03F2, U'c'},
        {0x03B7, U'n'}, {0x03C0, U'n'}, {0x03C4, U't'}, {0x03C9, U'w'}, {0x03B5, U'e'}, {0x03B3, U'y'}, {0x03BC, U'u'},
        {0x0131, U'i'}, {0x04CF, U'l'}, {0x0570, U'h'}, {0x0578, U'n'}, {0x057C, U'n'}, {0x057D, U'u'}, {0x0585, U'o'}, {0x0581, U'g'}, {0x0575, U'j'}, {0x0566, U'q'},
        {0x0563, U'q'}, {0x056C, U'l'}, {0x0561, U'a'}, {0x0584, U'p'}, {0x0576, U'u'}, {0x0574, U'u'}, {0x057A, U'n'}};
    const auto up = upper.constFind(cp);
    if(up != upper.constEnd()) return up.value();
    if(cp == U'I' || cp == U'|' || cp == U'1') return U'l';   // capital i, pipe and digit one read as a lower-case L
    cp = QChar::toCaseFolded(cp);
    const auto lo = lower.constFind(cp);
    if(lo != lower.constEnd()) cp = lo.value();
    if(cp == U'i') return U'l';   // in capitals (EXCLUIR) the i IS a capital I, which is the same sign as l: i and l are one letter here
    if(cp == U'0') return U'o';
    return cp;
}

QString labelKey(const QString& label) {
    QString s = label;
    s.remove(QLatin1Char('&'));
    s = s.normalized(QString::NormalizationForm_KD);
    QString out;
    for(int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        char32_t cp = c.unicode();
        if(c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) { cp = QChar::surrogateToUcs4(c, s.at(i + 1)); ++i; }
        const QChar::Category cat = QChar::category(cp);
        if(cat == QChar::Mark_NonSpacing || cat == QChar::Mark_SpacingCombining || cat == QChar::Mark_Enclosing) continue;
        cp = skeletonOf(cp);
        if(QChar::isLetterOrNumber(cp)) out += QString::fromUcs4(&cp, 1);
    }
    out.replace(QStringLiteral("rn"), QStringLiteral("m"));
    out.replace(QStringLiteral("vv"), QStringLiteral("w"));
    return out;
}

bool impersonatesStandardLabel(const QString& label) {
    static QSet<QString> keys;
    static bool built = false;
    if(!built) {   // pt-BR source labels, their translations and the English names the system menus use
        const auto add = [&](const QString& l) { const QString k = labelKey(l); if(!k.isEmpty()) keys.insert(k); };
        for(const auto& b : catalog()) {
            add(L(b.label));
            add(QCoreApplication::translate("PCManFM::ExplorerMenuEditor", b.label));
        }
        for(const char* en : {"Open", "Open in new tab", "Open in new window", "Pin to Quick access", "Open in Terminal", "Open with", "Extract All", "Extract here",
                              "Copy as path", "Send to", "New", "Cut", "Copy", "Paste", "Eject", "Restore", "Create shortcut", "Delete", "Rename", "Properties", "View", "Sort by",
                              "Group by", "Refresh", "Select all", "Show hidden files", "Add a network location"})
            add(L(en));
        built = true;
    }
    return keys.contains(labelKey(label));
}

// ---- glob matcher ----------------------------------------------------------------------------------------------------------------
// Linear-ish matcher of our own (wildcardToRegularExpression handed the pattern to a backtracking engine: '*a*a*a*...*z' was a denial of
// service). Syntax: * (any run), ? (one character), [abc] [a-z] [!abc] [^abc] (a class), \x (the literal x); case-insensitive. Matching is the
// classic two-pointer walk that remembers only the LAST star: O(name x pattern), never exponential.
struct Glob {
    enum Kind : quint8 { Lit, Any, Star, Class };
    struct Tok { Kind kind = Lit; char32_t ch = 0; bool negate = false; QList<QPair<char32_t, char32_t>> ranges; };
    QList<Tok> toks;
    bool mime = false;
};

QList<char32_t> foldedCodePoints(const QString& s) {
    QList<char32_t> out;
    out.reserve(s.size());
    for(int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        char32_t cp = c.unicode();
        if(c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) { cp = QChar::surrogateToUcs4(c, s.at(i + 1)); ++i; }
        out.push_back(QChar::toCaseFolded(cp));
    }
    return out;
}

Glob compileGlob(const QString& pattern) {
    Glob g;
    g.mime = pattern.contains(QLatin1Char('/'));
    const QList<char32_t> p = foldedCodePoints(pattern);
    for(int i = 0; i < p.size(); ++i) {
        Glob::Tok t;
        const char32_t c = p.at(i);
        if(c == U'*') {
            if(!g.toks.isEmpty() && g.toks.last().kind == Glob::Star) continue;   // ** == *
            t.kind = Glob::Star;
        } else if(c == U'?') t.kind = Glob::Any;
        else if(c == U'\\' && i + 1 < p.size()) { t.kind = Glob::Lit; t.ch = p.at(++i); }
        else if(c == U'[') {
            int j = i + 1;
            Glob::Tok cls;
            cls.kind = Glob::Class;
            if(j < p.size() && (p.at(j) == U'!' || p.at(j) == U'^')) { cls.negate = true; ++j; }
            bool closed = false;
            bool first = true;
            for(; j < p.size(); ++j) {
                if(p.at(j) == U']' && !first) { closed = true; break; }
                first = false;
                char32_t lo = p.at(j);
                if(lo == U'\\' && j + 1 < p.size()) lo = p.at(++j);
                char32_t hi = lo;
                if(j + 2 < p.size() && p.at(j + 1) == U'-' && p.at(j + 2) != U']') { hi = p.at(j + 2); j += 2; }
                cls.ranges.push_back({lo, hi});
            }
            if(closed) { t = cls; i = j; }
            else { t.kind = Glob::Lit; t.ch = c; }   // no closing ']': a literal '['
        } else { t.kind = Glob::Lit; t.ch = c; }
        g.toks.push_back(t);
    }
    return g;
}

bool tokMatches(const Glob::Tok& t, char32_t c) {
    switch(t.kind) {
    case Glob::Lit: return t.ch == c;
    case Glob::Any: return true;
    case Glob::Class: {
        bool in = false;
        for(const auto& r : t.ranges) if(c >= r.first && c <= r.second) { in = true; break; }
        return in != t.negate;
    }
    default: return false;
    }
}

// `steps`: the work left (one per loop iteration, and one per character folded); null = unlimited. Returns false as soon as it runs out
// (the caller looks at *steps < 0).
bool globMatches(const Glob& g, const QList<char32_t>& s, qint64* steps) {
    const int n = int(s.size()), m = int(g.toks.size());
    const Glob::Tok* toks = g.toks.constData();
    const char32_t* subject = s.constData();
    int i = 0, j = 0, starJ = -1, starI = 0;
    while(i < n) {
        if(steps && --*steps < 0) return false;
        if(j < m && toks[j].kind == Glob::Star) { starJ = j++; starI = i; }
        else if(j < m && tokMatches(toks[j], subject[i])) { ++i; ++j; }
        else if(starJ >= 0) { j = starJ + 1; i = ++starI; }
        else return false;
    }
    while(j < m && toks[j].kind == Glob::Star) ++j;
    return j == m;
}
bool globMatches(const Glob& g, const QString& subject) { return globMatches(g, foldedCodePoints(subject), nullptr); }

// Patterns are compiled once and kept (a plan() asks the same few patterns for every selected item).
const Glob& cachedGlob(const QString& pattern) {
    static thread_local QHash<QString, Glob> cache;
    auto it = cache.constFind(pattern);
    if(it != cache.constEnd()) return it.value();
    if(cache.size() > 512) cache.clear();
    return cache.insert(pattern, compileGlob(pattern)).value();
}

// One selected item with its name (and MIME types) folded ONCE, however many patterns are tried against it.
struct FoldedItem {
    const Item* item = nullptr;
    bool haveName = false, haveMimes = false;
    QList<char32_t> name;
    QList<QList<char32_t>> mimes;
};
// Does any of `globs` match the item? Charges `steps`; on exhaustion it returns false and *steps is negative.
bool anyGlobMatches(const QList<Glob>& globs, FoldedItem& f, qint64* steps) {
    if(*steps < 0) return false;                       // already out of budget: neither fold nor compare anything more
    for(const Glob& g : globs) {
        if(g.mime) {
            if(!f.haveMimes) {
                for(const QString& m : f.item->mimes) { *steps -= m.size(); if(*steps < 0) return false; f.mimes.push_back(foldedCodePoints(m)); }
                f.haveMimes = true;
            }
            for(const auto& m : std::as_const(f.mimes)) { if(globMatches(g, m, steps)) return true; if(*steps < 0) return false; }
        } else {
            if(!f.haveName) { *steps -= f.item->name.size(); if(*steps < 0) return false; f.name = foldedCodePoints(f.item->name); f.haveName = true; }
            if(globMatches(g, f.name, steps)) return true;
        }
        if(*steps < 0) return false;
    }
    return false;
}
QList<Glob> compileAll(const QStringList& patterns) {
    QList<Glob> out;
    for(const QString& pattern : patterns) {
        const QString p = pattern.trimmed();
        if(!p.isEmpty()) out.push_back(cachedGlob(p));   // (a copy: the cache may be cleared by a later pattern)
    }
    return out;
}

QString idFor(const char* prefix) {
    return QString::fromLatin1(prefix) + QString::number(QRandomGenerator::global()->generate64() & 0xffffffffffffULL, 16).rightJustified(12, QLatin1Char('0'));
}

void collectIds(const QList<Entry>& l, QSet<QString>* ids) {
    for(const auto& e : l) { ids->insert(e.id); collectIds(e.children, ids); }
}

void renewIds(Entry* e, QSet<QString>* used) {
    if(e->kind == Kind::Custom || e->kind == Kind::Submenu || e->kind == Kind::Separator) {
        if(used->contains(e->id) || !isValidId(e->id)) {
            QString id;
            do id = e->kind == Kind::Separator ? newSeparatorId() : newCustomId(); while(used->contains(id));
            e->id = id;
        }
        used->insert(e->id);
    }
    for(auto& c : e->children) renewIds(&c, used);
}

void collectCommands(const QList<Entry>& l, const QString& ptr, QList<CommandInfo>* out) {
    for(int i = 0; i < l.size(); ++i) {
        const Entry& e = l.at(i);
        const QString p = ptr + QLatin1Char('/') + QString::number(i);
        if(e.kind == Kind::Custom) {
            CommandInfo ci;
            ci.pointer = p;
            ci.label = e.label;
            ci.commandLine = commandLineForDisplay(e.command);
            ci.interpreter = !e.command.useShell && runsInlineCode(e.command.program, e.command.args);
            ci.shell = e.command.useShell || ci.interpreter;
            ci.terminal = e.command.inTerminal;
            ci.command = e.command;
            ci.filter = e.filter;
            out->push_back(ci);
        }
        if(e.kind == Kind::Submenu) collectCommands(e.children, p + QStringLiteral("/children"), out);
    }
}

}  // namespace

// ---- ids / names -----------------------------------------------------------------------------------------------------------------
QString surfaceId(Surface s) { return s == Surface::Item ? L("item") : L("background"); }
bool surfaceFromId(const QString& id, Surface* out) {
    if(id == QLatin1String("item")) { if(out) *out = Surface::Item; return true; }
    if(id == QLatin1String("background")) { if(out) *out = Surface::Background; return true; }
    return false;
}
QString kindId(Kind k) {
    switch(k) {
    case Kind::Builtin: return L("builtin");
    case Kind::Custom: return L("custom");
    case Kind::Submenu: return L("submenu");
    case Kind::Separator: return L("separator");
    }
    return {};
}
QString targetTypeId(TargetType t) {
    switch(t) {
    case TargetType::File: return L("file");
    case TargetType::Folder: return L("folder");
    case TargetType::Drive: return L("drive");
    case TargetType::Background: return L("background");
    }
    return {};
}
bool targetTypeFromId(const QString& id, TargetType* out) {
    for(TargetType t : {TargetType::File, TargetType::Folder, TargetType::Drive, TargetType::Background})
        if(targetTypeId(t) == id) { if(out) *out = t; return true; }
    return false;
}
QString newCustomId() { return idFor("custom."); }
QString newSeparatorId() { return idFor("sep.u"); }
bool isValidId(const QString& id) {
    static const QRegularExpression re(QStringLiteral("\\A[A-Za-z0-9._:-]{1,64}\\z"));   // \z: '$' would also accept a trailing newline
    return re.match(id).hasMatch();
}
bool isFactorySeparatorId(const QString& id) {
    static const QRegularExpression re(QStringLiteral("\\Asep\\.f[0-9]+\\z"));
    return re.match(id).hasMatch();
}

// ---- equality --------------------------------------------------------------------------------------------------------------------
bool operator==(const Command& a, const Command& b) {
    return a.program == b.program && a.args == b.args && a.workDir == b.workDir && a.inTerminal == b.inTerminal && a.wait == b.wait && a.useShell == b.useShell;
}
bool operator==(const Filter& a, const Filter& b) {
    return a.types == b.types && a.include == b.include && a.exclude == b.exclude && a.minSelected == b.minSelected && a.maxSelected == b.maxSelected
           && a.classic == b.classic && a.modern == b.modern;
}
bool operator==(const Entry& a, const Entry& b) {
    return a.id == b.id && a.kind == b.kind && a.label == b.label && a.icon == b.icon && a.enabled == b.enabled && a.onlyCompatible == b.onlyCompatible
           && a.command == b.command && a.filter == b.filter && a.children == b.children;
}
bool operator==(const Config& a, const Config& b) { return a.schemaVersion == b.schemaVersion && a.item == b.item && a.background == b.background; }

// ---- catalogue -------------------------------------------------------------------------------------------------------------------
const QList<BuiltinInfo>& builtinCatalog() { return catalog(); }
const BuiltinInfo* builtinInfo(Surface surface, const QString& id) {
    for(const auto& b : catalog())
        if(b.surface == surface && id == QLatin1String(b.id)) return &b;
    return nullptr;
}

QList<Entry> defaultLayout(Surface s) {
    QList<Entry> out;
    int n = 0;
    for(const auto& group : factoryGroups(s)) {
        if(n > 0) { Entry sep; sep.kind = Kind::Separator; sep.id = QStringLiteral("sep.f%1").arg(n); out.push_back(sep); }
        ++n;
        for(const auto& id : group) { Entry e; e.kind = Kind::Builtin; e.id = id; out.push_back(e); }
    }
    return out;
}
Config defaultConfig() {
    Config c;
    c.item = defaultLayout(Surface::Item);
    c.background = defaultLayout(Surface::Background);
    return c;
}
bool changesMenu(const Config& c, Surface s) {
    // The editor's "only on compatible files" option is decided where that entry is made (explorercontextmenu.cpp), not by the engine: switching it
    // off alone must not send every right click through the customisation engine.
    const QList<Entry>& have = c.layout(s);
    const QList<Entry> want = defaultLayout(s);
    if(have.size() != want.size()) return true;
    for(qsizetype i = 0; i < have.size(); ++i) {
        if(have.at(i).kind == Kind::Builtin && have.at(i).onlyCompatible != want.at(i).onlyCompatible) {
            Entry a = have.at(i);
            a.onlyCompatible = want.at(i).onlyCompatible;
            if(a != want.at(i)) return true;
        } else if(have.at(i) != want.at(i)) return true;
    }
    return false;
}
bool editorOnlyCompatible(const Config& c) {
    for(const Entry& e : c.item) if(e.kind == Kind::Builtin && e.id == QLatin1String(kEditorId)) return e.onlyCompatible;
    return true;
}
void setEditorOnlyCompatible(Config* c, bool on) {
    for(Entry& e : c->item) if(e.kind == Kind::Builtin && e.id == QLatin1String(kEditorId)) e.onlyCompatible = on;
}
bool isTextEditableMime(const char* mime) {
    if(!mime || !*mime) return false;
    return g_content_type_is_a(mime, "text/plain") || qstrcmp(mime, "application/x-zerosize") == 0;
}
bool filtersByMime(const Config& c, Surface s) {
    std::function<bool(const QList<Entry>&)> any = [&](const QList<Entry>& l) {
        for(const Entry& e : l) {
            if(e.kind == Kind::Custom || e.kind == Kind::Submenu) {
                if(!e.enabled) continue;
                for(const QStringList* list : {&e.filter.include, &e.filter.exclude}) for(const QString& p : *list) if(p.contains(QLatin1Char('/'))) return true;
                if(any(e.children)) return true;
            }
        }
        return false;
    };
    return any(c.layout(s));
}
bool isFactoryOrder(const QList<Entry>& layout, Surface s) {
    QStringList have, want;
    for(const auto& e : layout)
        if(e.kind == Kind::Builtin || (e.kind == Kind::Separator && isFactorySeparatorId(e.id))) have << e.id;
    for(const auto& e : defaultLayout(s)) want << e.id;
    return have == want;
}

// ---- validation ------------------------------------------------------------------------------------------------------------------
QString placeholderHelp() {
    return tr("Marcadores (cada um vira argumentos separados, nunca texto de shell):\n"
              "  %f  caminho do primeiro item\n  %F  caminhos de todos os itens (sozinho no argumento)\n"
              "  %n  nome do primeiro item\n  %N  nomes de todos os itens (sozinho no argumento)\n"
              "      (um nome no começo do argumento é entregue como ./nome, para nunca ser lido como opção, comando ou arquivo de opções)\n"
              "  %d  pasta exibida\n  %p  pasta que contém o primeiro item\n"
              "  %u  URL do primeiro item\n  %U  URLs de todos os itens (sozinho no argumento)\n  %%  um % literal\n"
              "No menu do fundo da pasta, «o item» é a própria pasta.");
}

QString validatePattern(const QString& pattern) {
    if(pattern.trimmed().isEmpty()) return tr("Padrão vazio.");
    const int maxLength = pattern.contains(QLatin1Char('/')) ? kMaxMimePatternLength : kMaxPatternLength;
    if(pattern.size() > maxLength) return tr("Padrão longo demais (máximo %1).").arg(maxLength);
    if(hasUnsafeChars(pattern)) return tr("Caracteres de controle ou invisíveis não são permitidos.");
    int stars = 0, questions = 0, classes = 0;
    for(int i = 0; i < pattern.size(); ++i) {
        const QChar c = pattern.at(i);
        if(c == QLatin1Char('\\')) { ++i; continue; }
        if(c == QLatin1Char('*')) ++stars;
        else if(c == QLatin1Char('?')) ++questions;
        else if(c == QLatin1Char('[')) ++classes;
    }
    if(stars > kMaxGlobStars) return tr("Asteriscos demais no padrão (máximo %1): cada «*» multiplica o trabalho de comparar o nome.").arg(kMaxGlobStars);
    if(questions > kMaxGlobQuestions) return tr("Pontos de interrogação demais no padrão (máximo %1).").arg(kMaxGlobQuestions);
    if(classes > kMaxGlobClasses) return tr("Classes «[...]» demais no padrão (máximo %1).").arg(kMaxGlobClasses);
    if(pattern.contains(QLatin1Char('/'))) {
        static const QRegularExpression mime(QStringLiteral("\\A[A-Za-z0-9!#$&^_.+*?-]+/[A-Za-z0-9!#$&^_.+*?-]+\\z"));
        if(!mime.match(pattern).hasMatch()) return tr("Tipo MIME inválido (exemplos: image/*, text/plain).");
    }
    return {};
}

QString checkCommand(const Command& c) {
    if(c.program.trimmed().isEmpty()) return tr("O programa não pode ficar vazio.");
    if(c.program.contains(QChar(0))) return tr("O programa contém um caractere nulo.");
    if(hasUnsafeChars(c.program, c.useShell)) return tr("O programa contém um caractere de controle ou invisível (por exemplo, de direção de texto), que poderia esconder o que ele faz.");
    if(c.useShell) {
        if(c.program.size() > 4 * kMaxArgLength) return tr("O texto do shell é longo demais.");
    } else {
        if(c.program.size() > kMaxArgLength) return tr("O programa é longo demais.");
        // A relative path with a slash (./x.sh, bin/x) is looked up in the folder the application happens to be in when it is checked, but the
        // command runs in the SHOWN folder: a script planted there would run. Only an absolute path or a bare name (searched in PATH) is accepted.
        if(c.program.contains(QLatin1Char('/')) && !c.program.startsWith(QLatin1Char('/')))
            return tr("O programa deve ser um caminho absoluto (/usr/bin/x) ou só o nome (x, procurado no PATH): um caminho relativo como «%1» dependeria da pasta atual.").arg(c.program.left(40));
        for(int i = 0; i < c.program.size(); ++i) {
            if(c.program.at(i) != QLatin1Char('%')) continue;
            if(i + 1 < c.program.size() && c.program.at(i + 1) == QLatin1Char('%')) { ++i; continue; }
            return tr("O programa não pode conter marcadores (um caminho nunca vira o executável); use %% para um % literal.");
        }
    }
    if(c.args.size() > kMaxArgs) return tr("Argumentos demais (máximo %1).").arg(kMaxArgs);
    for(int i = 0; i < c.args.size(); ++i) {
        const QString& a = c.args.at(i);
        if(a.size() > kMaxArgLength) return tr("Argumento %1 longo demais.").arg(i + 1);
        if(a.contains(QChar(0))) return tr("Argumento %1 contém um caractere nulo.").arg(i + 1);
        if(hasUnsafeChars(a, true)) return tr("O argumento %1 contém um caractere de controle ou invisível (por exemplo, de direção de texto).").arg(i + 1);
        const QString r = checkTemplate(a, true);
        if(!r.isEmpty()) return tr("Argumento %1: %2").arg(i + 1).arg(r);
    }
    if(!c.workDir.isEmpty()) {
        if(c.workDir.size() > kMaxArgLength || hasUnsafeChars(c.workDir)) return tr("Diretório de trabalho inválido.");
        const QString r = checkTemplate(c.workDir, false, false);
        if(!r.isEmpty()) return tr("Diretório de trabalho: %1").arg(r);
        if(!c.workDir.startsWith(QLatin1Char('/')) && !c.workDir.startsWith(QLatin1String("%d")) && !c.workDir.startsWith(QLatin1String("%p")))
            return tr("O diretório de trabalho deve ser um caminho absoluto (ou começar com %d ou %p).");
    }
    return {};
}

QString commandLineForDisplay(const Command& c) {
    QStringList parts;
    if(c.useShell) parts << QStringLiteral("/bin/sh") << QStringLiteral("-c") << quoteForDisplay(c.program) << QStringLiteral("sh");
    else parts << quoteForDisplay(c.program);
    for(const auto& a : c.args) parts << quoteForDisplay(a);
    QString line = parts.join(QLatin1Char(' '));
    if(c.inTerminal) line = tr("[em terminal] ") + line;
    return line;
}

QString describe(const Problem& p) { return p.pointer.isEmpty() ? p.message : p.pointer + QStringLiteral(": ") + p.message; }

QList<Problem> validateEntry(const Entry& e, Surface s, const QString& ptr, int depth) {
    QList<Problem> out;
    const auto add = [&](const QString& sub, const QString& msg) { out.push_back({sub.isEmpty() ? ptr : ptr + QLatin1Char('/') + sub, msg}); };
    if(!isValidId(e.id)) add(QStringLiteral("id"), tr("Identificador inválido (use letras, dígitos e . _ : -, até %1 caracteres).").arg(kMaxId));
    if(e.kind == Kind::Builtin || e.kind == Kind::Separator) {
        if(!e.children.isEmpty()) add(QStringLiteral("children"), tr("Só submenus têm filhos."));
        return out;
    }
    if(builtinInfo(s, e.id)) add(QStringLiteral("id"), tr("O identificador «%1» é reservado a um item padrão.").arg(e.id));
    if(isFactorySeparatorId(e.id)) add(QStringLiteral("id"), tr("O identificador «%1» é reservado a um separador padrão.").arg(e.id));
    if(e.label.trimmed().isEmpty()) add(QStringLiteral("label"), tr("O rótulo não pode ficar vazio."));
    if(e.label.size() > kMaxLabel) add(QStringLiteral("label"), tr("Rótulo longo demais (máximo %1).").arg(kMaxLabel));
    if(hasUnsafeChars(e.label)) add(QStringLiteral("label"), tr("Caracteres de controle ou invisíveis (inclusive os de direção de texto) não são permitidos no rótulo."));
    else if(!e.label.trimmed().isEmpty() && impersonatesStandardLabel(e.label))
        add(QStringLiteral("label"), tr("O rótulo «%1» é igual ao de um item padrão do menu; escolha outro para não confundir quem usa o menu.").arg(plainLabelOf(e.label).trimmed()));
    if(e.icon.size() > kMaxIcon) add(QStringLiteral("icon"), tr("Nome de ícone longo demais."));
    if(!e.icon.isEmpty()) {
        static const QRegularExpression iconRe(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9._-]*\\z"));
        if(!iconRe.match(e.icon).hasMatch()) add(QStringLiteral("icon"), tr("Use o nome de um ícone do tema (letras, dígitos, . _ -)."));
    }
    // filter
    const Filter& f = e.filter;
    for(int i = 0; i < f.types.size(); ++i) {
        TargetType t;
        if(!targetTypeFromId(f.types.at(i), &t)) add(QStringLiteral("filter/types/%1").arg(i), tr("Tipo desconhecido «%1» (file, folder, drive, background).").arg(f.types.at(i)));
        else if(!(allowedTypeBits(s) & typeBit(t))) add(QStringLiteral("filter/types/%1").arg(i), tr("O tipo «%1» não existe neste menu.").arg(f.types.at(i)));
    }
    if(f.include.size() > kMaxPatterns || f.exclude.size() > kMaxPatterns) add(QStringLiteral("filter"), tr("Padrões demais (máximo %1 por lista).").arg(kMaxPatterns));
    for(int i = 0; i < f.include.size() && i < kMaxPatterns; ++i) { const QString r = validatePattern(f.include.at(i)); if(!r.isEmpty()) add(QStringLiteral("filter/include/%1").arg(i), r); }
    for(int i = 0; i < f.exclude.size() && i < kMaxPatterns; ++i) { const QString r = validatePattern(f.exclude.at(i)); if(!r.isEmpty()) add(QStringLiteral("filter/exclude/%1").arg(i), r); }
    if(f.minSelected < 0 || f.minSelected > kMaxSelectionBound) add(QStringLiteral("filter/minSelected"), tr("Fora do intervalo permitido."));
    if(f.maxSelected < 0 || f.maxSelected > kMaxSelectionBound) add(QStringLiteral("filter/maxSelected"), tr("Fora do intervalo permitido."));
    if(f.maxSelected > 0 && f.minSelected > f.maxSelected) add(QStringLiteral("filter/minSelected"), tr("O mínimo é maior que o máximo."));
    if(!f.classic && !f.modern) add(QStringLiteral("filter/contexts"), tr("A entrada não apareceria em nenhum menu (classic/modern)."));

    if(e.kind == Kind::Custom) {
        if(!e.children.isEmpty()) add(QStringLiteral("children"), tr("Só submenus têm filhos."));
        const QString r = checkCommand(e.command);
        if(!r.isEmpty()) add(QStringLiteral("command"), r);
    } else {   // submenu
        const int level = depth + 1;
        if(level > kMaxSubmenuDepth) add(QString(), tr("Submenus aninhados demais (máximo %1 níveis).").arg(kMaxSubmenuDepth));
        for(int i = 0; i < e.children.size(); ++i) {
            const Entry& c = e.children.at(i);
            const QString cp = ptr + QStringLiteral("/children/") + QString::number(i);
            if(c.kind == Kind::Builtin) out.push_back({cp, tr("Itens padrão só podem ficar no nível raiz do menu.")});
            else out += validateEntry(c, s, cp, level);
        }
    }
    return out;
}

QList<Problem> validate(const Config& c) {
    QList<Problem> out;
    if(c.schemaVersion != kSchemaVersion) out.push_back({QStringLiteral("/schemaVersion"), tr("Versão %1 não é a atual (%2).").arg(c.schemaVersion).arg(kSchemaVersion)});
    int total = 0;
    for(Surface s : {Surface::Item, Surface::Background}) {
        const QList<Entry>& list = c.layout(s);
        const QString base = QStringLiteral("/menus/") + surfaceId(s);
        total += countEntries(list);
        QSet<QString> ids;
        QSet<QString> seenBuiltin;
        std::function<void(const QList<Entry>&, const QString&, bool)> walk = [&](const QList<Entry>& l, const QString& p, bool root) {
            for(int i = 0; i < l.size(); ++i) {
                const Entry& e = l.at(i);
                const QString ep = p + QLatin1Char('/') + QString::number(i);
                if(e.kind == Kind::Builtin) {
                    if(!root) continue;   // reported by the parent submenu
                    if(!builtinInfo(s, e.id)) out.push_back({ep + QStringLiteral("/id"), tr("Item padrão desconhecido «%1».").arg(e.id)});
                    else if(seenBuiltin.contains(e.id)) out.push_back({ep + QStringLiteral("/id"), tr("Item padrão «%1» repetido.").arg(e.id)});
                    seenBuiltin.insert(e.id);
                    continue;
                }
                // a custom entry or submenu that carries a divider's id is refused for THAT (validateEntry: «reservado»); it does not also claim the id,
                // or the real divider that comes after it would be reported as the duplicate and the whole file refused
                const bool claimsAnId = e.kind == Kind::Separator || !isFactorySeparatorId(e.id);
                if(claimsAnId && ids.contains(e.id)) out.push_back({ep + QStringLiteral("/id"), tr("Identificador «%1» duplicado.").arg(e.id)});
                if(claimsAnId) ids.insert(e.id);
                if(root) out += validateEntry(e, s, ep, 0);
                if(e.kind == Kind::Submenu) walk(e.children, ep + QStringLiteral("/children"), false);
            }
        };
        // validateEntry already descends into submenus for its own checks; the walk above only adds the cross-entry rules (unique ids)
        walk(list, base, true);
    }
    if(total > kMaxEntries) out.push_back({QStringLiteral("/menus"), tr("Entradas demais (máximo %1).").arg(kMaxEntries)});
    return out;
}

int countEntries(const QList<Entry>& entries) {
    int n = 0;
    for(const auto& e : entries) n += 1 + countEntries(e.children);
    return n;
}
int countCustom(const Config& c) {
    int n = 0;
    std::function<void(const QList<Entry>&)> walk = [&](const QList<Entry>& l) {
        for(const auto& e : l) { if(e.kind == Kind::Custom || e.kind == Kind::Submenu) ++n; walk(e.children); }
    };
    walk(c.item);
    walk(c.background);
    return n;
}

namespace {
// The entry a JSON pointer ("/menus/item/3/children/1/command/args/0") belongs to: the innermost custom entry or submenu on the path. Null when the
// pointer names no entry (the document as a whole). `entryPointer` receives that entry's own pointer.
Entry* entryAtPointer(Config* c, const QString& pointer, QString* entryPointer) {
    const QStringList seg = pointer.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    Surface surface;
    if(seg.size() < 3 || seg.at(0) != QLatin1String("menus") || !surfaceFromId(seg.at(1), &surface)) return nullptr;
    QList<Entry>* list = &c->layout(surface);
    Entry* found = nullptr;
    QString at = QStringLiteral("/menus/") + seg.at(1);
    for(int k = 2; k < seg.size();) {
        bool ok = false;
        const int idx = seg.at(k).toInt(&ok);
        if(!ok || idx < 0 || idx >= list->size()) break;
        found = &(*list)[idx];
        at += QLatin1Char('/') + seg.at(k);
        ++k;
        if(k + 1 < seg.size() && seg.at(k) == QLatin1String("children")) { list = &found->children; at += QStringLiteral("/children"); ++k; }
        else break;
    }
    if(entryPointer) *entryPointer = at;
    return found;
}

// Lenient reading of the stored file (see parseJson): turns each validation problem that belongs to ONE entry into "that entry is disabled".
void disableInvalidEntries(ParseResult* r) {
    const QList<Problem> problems = r->errors;
    r->errors.clear();
    for(const Problem& p : problems) {
        QString entryPointer;
        Entry* e = entryAtPointer(&r->config, p.pointer, &entryPointer);
        if(!e) { r->errors.push_back(p); continue; }                       // the document as a whole: still refused
        if(e->kind == Kind::Builtin || e->kind == Kind::Separator) { r->errors.push_back(p); continue; }   // a standard entry unknown, repeated or nested: someone edited the structure by hand; still refused whole
        if(p.pointer == entryPointer + QStringLiteral("/id")) continue;       // a repeated, malformed or reserved id is renewed by normalize()
        e->enabled = false;
        r->warnings.push_back({entryPointer, tr("Entrada «%1» desativada (corrija-a no editor): %2").arg(plainLabelOf(e->label).trimmed().isEmpty() ? e->id : plainLabelOf(e->label).trimmed(), describe(p))});
    }
}

}  // namespace

// ---- parse / serialise -----------------------------------------------------------------------------------------------------------
ParseResult parseJson(const QByteArray& json, bool lenient) {
    ParseResult r;
    if(json.size() > kMaxFileBytes) {
        r.errors.push_back({QString(), tr("Arquivo grande demais (%1 bytes; máximo %2).").arg(json.size()).arg(kMaxFileBytes)});
        return r;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if(pe.error != QJsonParseError::NoError) {
        r.errors.push_back({QString(), tr("JSON inválido (posição %1): %2").arg(pe.offset).arg(pe.errorString())});
        return r;
    }
    if(!doc.isObject()) { r.errors.push_back({QString(), tr("O documento deve ser um objeto JSON.")}); return r; }
    QJsonObject root = doc.object();
    const QJsonValue vv = root.value(QStringLiteral("schemaVersion"));
    int version = 0;
    if(vv.isUndefined()) r.warnings.push_back({QStringLiteral("/schemaVersion"), tr("Sem versão: tratado como rascunho (versão 0).")});
    else {
        const double d = vv.toDouble(-1);
        if(!vv.isDouble() || d != double(int(d)) || d < 0) { r.errors.push_back({QStringLiteral("/schemaVersion"), tr("Deve ser um inteiro não negativo.")}); return r; }
        version = int(d);
    }
    r.fileVersion = version;
    if(version > kSchemaVersion) {
        r.errors.push_back({QStringLiteral("/schemaVersion"), tr("Versão futura (%1): esta versão do aplicativo entende até a %2.").arg(version).arg(kSchemaVersion)});
        return r;
    }
    if(version < kSchemaVersion) {
        root = migrateV0(root);
        r.migrated = true;
        r.warnings.push_back({QStringLiteral("/schemaVersion"), tr("Documento da versão %1 migrado para a %2.").arg(version).arg(kSchemaVersion)});
    }
    Parser p;
    p.keys(root, {L("schema"), L("schemaVersion"), L("menus")}, QString());
    const QJsonValue sv = root.value(QStringLiteral("schema"));
    if(!sv.isUndefined() && sv.toString() != QLatin1String("explorerqt.context-menu")
       && sv.toString() != QLatin1String("win11-explorer-qt.context-menu"))   // files written (and migrated) by the former name
        p.err(QStringLiteral("/schema"), tr("Esperado «explorerqt.context-menu»."));
    const QJsonValue mv = root.value(QStringLiteral("menus"));
    if(mv.isUndefined()) p.err(QStringLiteral("/menus"), tr("Campo obrigatório."));
    else if(!mv.isObject()) p.err(QStringLiteral("/menus"), tr("Deve ser um objeto."));
    else {
        const QJsonObject menus = mv.toObject();
        p.keys(menus, {L("item"), L("background")}, QStringLiteral("/menus"));
        p.parseList(menus.value(QStringLiteral("item")), QStringLiteral("/menus/item"), &r.config.item);
        p.parseList(menus.value(QStringLiteral("background")), QStringLiteral("/menus/background"), &r.config.background);
    }
    r.config.schemaVersion = kSchemaVersion;
    r.errors = p.errors;
    r.warnings += p.warnings;
    if(r.errors.isEmpty()) {
        r.errors = validate(r.config);
        if(lenient && !r.errors.isEmpty()) disableInvalidEntries(&r);
    }
    return r;
}

QByteArray toJson(const Config& c, ExportScope scope) {
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("explorerqt.context-menu"));
    root.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    QJsonObject menus;
    for(Surface s : {Surface::Item, Surface::Background}) {
        QJsonArray a;
        for(const auto& e : c.layout(s)) {
            if(scope == ExportScope::CustomOnly && (e.kind == Kind::Builtin || (e.kind == Kind::Separator && isFactorySeparatorId(e.id)))) continue;
            a.append(entryToJson(e));
        }
        menus.insert(surfaceId(s), a);
    }
    root.insert(QStringLiteral("menus"), menus);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

// ---- normalise / import ----------------------------------------------------------------------------------------------------------
QStringList normalize(Config* c) {
    QStringList notes;
    c->schemaVersion = kSchemaVersion;
    for(Surface s : {Surface::Item, Surface::Background}) {
        QList<Entry>& root = c->layout(s);
        QSet<QString> seenBuiltin, usedIds;
        const auto labelOf = [&](const QString& id) { const BuiltinInfo* b = builtinInfo(s, id); return b ? QCoreApplication::translate("PCManFM::ExplorerMenuEditor", b->label) : id; };
        std::function<void(QList<Entry>&, bool)> clean = [&](QList<Entry>& list, bool atRoot) {
            for(int i = 0; i < list.size();) {
                Entry& e = list[i];
                if(e.kind == Kind::Builtin) {
                    if(!builtinInfo(s, e.id)) { notes << tr("Item padrão desconhecido «%1» ignorado.").arg(e.id); list.removeAt(i); continue; }
                    if(!atRoot) { notes << tr("«%1» é um item padrão e voltou ao nível raiz.").arg(labelOf(e.id)); list.removeAt(i); continue; }
                    if(seenBuiltin.contains(e.id)) { notes << tr("«%1» estava repetido; a cópia foi ignorada.").arg(labelOf(e.id)); list.removeAt(i); continue; }
                    seenBuiltin.insert(e.id);
                    if(s != Surface::Item || e.id != QLatin1String(kEditorId)) e.onlyCompatible = true;   // the option belongs to the editor alone
                    ++i;
                    continue;
                }
                if(e.kind != Kind::Separator || !isFactorySeparatorId(e.id)) {
                    if(usedIds.contains(e.id) || !isValidId(e.id) || builtinInfo(s, e.id) || isFactorySeparatorId(e.id)) {   // (here e is never a factory divider: a custom entry must not take its id)
                        const QString old = e.id;
                        QString id;
                        do id = e.kind == Kind::Separator ? newSeparatorId() : newCustomId(); while(usedIds.contains(id));
                        e.id = id;
                        notes << tr("Identificador «%1» repetido ou inválido; renovado.").arg(old);
                    }
                    usedIds.insert(e.id);
                } else if(usedIds.contains(e.id)) { list.removeAt(i); continue; }
                else usedIds.insert(e.id);
                if(e.kind == Kind::Submenu) clean(e.children, false);
                else e.children.clear();
                ++i;
            }
        };
        clean(root, true);
        // The factory sequence includes the factory separators: a restored entry goes right after the nearest predecessor (standard entry or
        // factory separator) that this menu still has, so it lands on the correct side of the dividers.
        const QList<Entry> factorySeq = defaultLayout(s);
        QStringList restored;
        for(int fi = 0; fi < factorySeq.size(); ++fi) {
            if(factorySeq.at(fi).kind != Kind::Builtin) continue;
            const QString& id = factorySeq.at(fi).id;
            if(seenBuiltin.contains(id)) continue;
            int at = 0;
            for(int pj = fi - 1; pj >= 0; --pj) {
                int pos = -1;
                for(int k = 0; k < root.size(); ++k) if(root.at(k).kind == factorySeq.at(pj).kind && root.at(k).id == factorySeq.at(pj).id) { pos = k; break; }
                if(pos >= 0) { at = pos + 1; break; }
            }
            Entry e;
            e.kind = Kind::Builtin;
            e.id = id;
            root.insert(at, e);
            seenBuiltin.insert(id);
            restored << plainLabelOf(labelOf(id));
        }
        if(restored.size() == 1) notes << tr("O item padrão «%1» faltava e foi reinserido na posição padrão.").arg(restored.first());
        else if(restored.size() > 1) notes << tr("%1 itens padrão faltavam e foram reinseridos na posição padrão: %2.").arg(restored.size()).arg(restored.join(QStringLiteral(", ")));
    }
    return notes;
}

Config importInto(const Config& current, const Config& imported, ImportMode mode, QStringList* notes) {
    Config out;
    if(mode == ImportMode::Replace) {
        out = imported;
        // A document with NO standard layout at all (the «only custom» export has no standard entry and no factory divider) says nothing about
        // where the dividers and the standard entries go: start from the factory arrangement and put the document's entries after it, instead of
        // losing the dividers (a full export in which the user deliberately removed some dividers keeps them removed).
        for(Surface s : {Surface::Item, Surface::Background}) {
            bool hasLayout = false;
            for(const Entry& e : out.layout(s)) hasLayout = hasLayout || e.kind == Kind::Builtin || (e.kind == Kind::Separator && isFactorySeparatorId(e.id));
            if(hasLayout) continue;
            QList<Entry> merged = defaultLayout(s);
            merged += out.layout(s);
            out.layout(s) = merged;
        }
    } else {
        out = current;
        for(Surface s : {Surface::Item, Surface::Background}) {
            QSet<QString> used;
            collectIds(out.layout(s), &used);
            for(Entry e : imported.layout(s)) {
                if(e.kind == Kind::Builtin || (e.kind == Kind::Separator && isFactorySeparatorId(e.id))) continue;
                renewIds(&e, &used);
                out.layout(s).push_back(e);
            }
        }
    }
    const QStringList n = normalize(&out);
    if(notes) *notes += n;
    return out;
}

// A HEURISTIC, not a guarantee: it only decides whether the review panel marks the command [SHELL] and asks for the «Entendo…» confirmation. It
// cannot know every program that runs text it is given (sed's e command, make, xargs -I..., find -fprint..., any script of the user's own);
// the command is always shown whole in the panel, and that - not this list - is what the user is asked to read.
bool runsInlineCode(const QString& program, const QStringList& args) {
    QString prog = program;
    QStringList rest = args;
    for(int depth = 0; depth < 6; ++depth) {   // env / sudo / nohup... wrap the real program
        const QString base = QFileInfo(prog).fileName().toLower();
        static const QSet<QString> wrappers = {QStringLiteral("env"), QStringLiteral("nohup"), QStringLiteral("setsid"), QStringLiteral("exec"), QStringLiteral("command"),
                                               QStringLiteral("nice"), QStringLiteral("ionice"), QStringLiteral("timeout"), QStringLiteral("sudo"), QStringLiteral("doas"),
                                               QStringLiteral("pkexec"), QStringLiteral("busybox"), QStringLiteral("stdbuf"), QStringLiteral("xargs"), QStringLiteral("time"),
                                               QStringLiteral("flatpak-spawn"), QStringLiteral("chrt"), QStringLiteral("taskset"), QStringLiteral("unshare"), QStringLiteral("nsenter"),
                                               QStringLiteral("chroot"), QStringLiteral("watch")};
        if(!wrappers.contains(base)) break;
        static const QSet<QString> takesValue = {QStringLiteral("-u"), QStringLiteral("-C"), QStringLiteral("-n"), QStringLiteral("-c"), QStringLiteral("-s"), QStringLiteral("-k"),
                                                 QStringLiteral("-g"), QStringLiteral("-h"), QStringLiteral("-p"), QStringLiteral("-r"), QStringLiteral("-U"), QStringLiteral("-I")};
        int i = 0;
        bool needDuration = base == QLatin1String("timeout");
        bool resplit = false;
        for(; i < rest.size(); ++i) {
            const QString& a = rest.at(i);
            if(a == QLatin1String("--")) { ++i; break; }
            if(base == QLatin1String("env")) {   // env -S "sh -c ..." / --split-string=... / -Ssh...: the value is a command line that env splits itself
                QString value;
                int used = 0;
                if(a == QLatin1String("-S") && i + 1 < rest.size()) { value = rest.at(i + 1); used = 2; }
                else if(a.startsWith(QLatin1String("--split-string="))) { value = a.mid(15); used = 1; }
                else if(a.startsWith(QLatin1String("-S")) && a.size() > 2 && !a.startsWith(QLatin1String("--"))) { value = a.mid(2); used = 1; }
                if(used) {
                    const QStringList parts = QProcess::splitCommand(value) + rest.mid(i + used);
                    if(parts.isEmpty()) return false;
                    prog = parts.first();
                    rest = parts.mid(1);
                    resplit = true;
                    break;
                }
            }
            if(a.startsWith(QLatin1Char('-')) && a.size() > 1) { if(takesValue.contains(a) && base != QLatin1String("busybox")) ++i; continue; }
            if(a.contains(QLatin1Char('=')) && base == QLatin1String("env")) continue;
            if(needDuration) { needDuration = false; continue; }
            break;
        }
        if(resplit) continue;
        if(i >= rest.size()) return false;
        prog = rest.at(i);
        rest = rest.mid(i + 1);
    }
    const QString name = QFileInfo(prog).fileName().toLower();
    const auto clusterHas = [&](const QString& arg, const QString& letters) {
        if(!arg.startsWith(QLatin1Char('-')) || arg.startsWith(QLatin1String("--")) || arg.size() < 2) return false;
        for(int i = 1; i < arg.size(); ++i) {
            if(!arg.at(i).isLetter()) return false;
            if(letters.contains(arg.at(i))) return true;
        }
        return false;
    };
    const auto anyCluster = [&](const QString& letters) { for(const QString& a : std::as_const(rest)) if(clusterHas(a, letters)) return true; return false; };
    const auto anyEqual = [&](std::initializer_list<const char*> opts) {
        for(const QString& a : std::as_const(rest)) for(const char* o : opts) if(a == QLatin1String(o)) return true;
        return false;
    };
    const auto anyPrefix = [&](std::initializer_list<const char*> opts) {
        for(const QString& a : std::as_const(rest)) for(const char* o : opts) if(a.startsWith(QLatin1String(o))) return true;
        return false;
    };
    static const QSet<QString> shells = {QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("dash"), QStringLiteral("zsh"), QStringLiteral("ksh"), QStringLiteral("mksh"),
                                         QStringLiteral("ash"), QStringLiteral("csh"), QStringLiteral("tcsh"), QStringLiteral("fish"), QStringLiteral("rbash"), QStringLiteral("yash"),
                                         QStringLiteral("su"), QStringLiteral("runuser"), QStringLiteral("script"), QStringLiteral("flock")};
    if(shells.contains(name)) return anyCluster(QStringLiteral("c")) || anyEqual({"--command"}) || anyPrefix({"--command="});
    static const QRegularExpression python(QStringLiteral("\\Apypy[0-9.]*\\z|\\Apython[0-9.]*\\z"));
    if(python.match(name).hasMatch()) return anyCluster(QStringLiteral("c"));
    if(name == QLatin1String("perl")) return anyCluster(QStringLiteral("eE"));
    if(name == QLatin1String("ruby") || name == QLatin1String("lua") || name == QLatin1String("luajit")) return anyCluster(QStringLiteral("e"));
    if(name == QLatin1String("node") || name == QLatin1String("nodejs") || name == QLatin1String("bun") || name == QLatin1String("deno")) {
        // up to the script name (what follows it belongs to the script): -e/-p, a cluster that holds one (-pe), --eval[=...] / --print[=...]
        for(const QString& a : std::as_const(rest)) {
            if(!a.startsWith(QLatin1Char('-'))) break;
            if(a == QLatin1String("--eval") || a == QLatin1String("--print") || a.startsWith(QLatin1String("--eval=")) || a.startsWith(QLatin1String("--print=")) || clusterHas(a, QStringLiteral("ep"))) return true;
        }
        return false;
    }
    if(name == QLatin1String("php")) return anyCluster(QStringLiteral("r"));
    if(name == QLatin1String("awk") || name == QLatin1String("gawk") || name == QLatin1String("mawk") || name == QLatin1String("nawk")) {
        static const QRegularExpression code(QStringLiteral("system\\s*\\(|getline|\\|&|\\|\\s*\""));
        for(const QString& a : std::as_const(rest)) if(code.match(a).hasMatch()) return true;
        return false;
    }
    if(name == QLatin1String("find")) return anyEqual({"-exec", "-execdir", "-ok", "-okdir"});
    if(name == QLatin1String("ssh")) {   // the first argument that is not an option (or its value) is the host; anything after it is a command run THERE
        static const QSet<QString> sshValue = {QStringLiteral("-p"), QStringLiteral("-l"), QStringLiteral("-i"), QStringLiteral("-o"), QStringLiteral("-F"), QStringLiteral("-J"), QStringLiteral("-L"),
                                               QStringLiteral("-R"), QStringLiteral("-D"), QStringLiteral("-b"), QStringLiteral("-c"), QStringLiteral("-e"), QStringLiteral("-m"), QStringLiteral("-O"),
                                               QStringLiteral("-Q"), QStringLiteral("-S"), QStringLiteral("-W"), QStringLiteral("-w"), QStringLiteral("-B"), QStringLiteral("-E"), QStringLiteral("-I"),
                                               QStringLiteral("-P")};
        int i = 0;
        for(; i < rest.size(); ++i) {
            const QString& a = rest.at(i);
            if(a == QLatin1String("--")) { ++i; break; }
            if(a.startsWith(QLatin1Char('-')) && a.size() > 1) { if(sshValue.contains(a)) ++i; continue; }
            break;
        }
        return i + 1 < rest.size();   // host at i, a command after it
    }
    return false;
}

QList<CommandInfo> commandList(const Config& c) {
    QList<CommandInfo> out;
    collectCommands(c.item, QStringLiteral("/menus/item"), &out);
    collectCommands(c.background, QStringLiteral("/menus/background"), &out);
    return out;
}

// ---- matching --------------------------------------------------------------------------------------------------------------------
bool matchesPattern(const QString& pattern, const Item& item) {
    const QString p = pattern.trimmed();
    if(p.isEmpty()) return false;
    const Glob& g = cachedGlob(p);
    if(g.mime) {
        for(const auto& m : item.mimes)
            if(globMatches(g, m)) return true;
        return false;
    }
    return globMatches(g, item.name);
}

bool matches(const Entry& e, const Context& ctx) {
    if(e.kind == Kind::Builtin || e.kind == Kind::Separator) return true;
    if(!e.enabled) return false;
    const Filter& f = e.filter;
    if(ctx.classic ? !f.classic : !f.modern) return false;
    const int n = ctx.count();
    if(f.minSelected > 0 && n < f.minSelected) return false;
    if(f.maxSelected > 0 && n > f.maxSelected) return false;
    if(ctx.items.isEmpty()) return false;
    unsigned allowed = allowedTypeBits(ctx.surface);
    if(!f.types.isEmpty()) {
        allowed = 0;
        for(const auto& t : f.types) { TargetType tt; if(targetTypeFromId(t, &tt)) allowed |= typeBit(tt); }
        allowed &= allowedTypeBits(ctx.surface);
    }
    for(const Item& it : ctx.items)
        if(!(allowed & typeBit(it.type))) return false;
    if(!f.include.isEmpty() || !f.exclude.isEmpty()) {
        if(ctx.globBudgetExhausted) return false;       // the menu's budget is already spent: hidden at once, nothing compiled, walked or folded again
        // One budget for the whole menu (every entry's filter draws from it) and every name folded once per item, not once per pattern: a hostile
        // filter against a huge selection of long names costs a bounded amount of work, and when it does not fit the entry is HIDDEN (fail closed).
        if(ctx.globStepsLeft < 0) ctx.globStepsLeft = kGlobBaseSteps + kGlobStepsPerItem * qint64(ctx.items.size());
        qint64 steps = ctx.globStepsLeft;
        const QList<Glob> include = compileAll(f.include), exclude = compileAll(f.exclude);
        QList<FoldedItem> folded;
        folded.reserve(ctx.items.size());
        for(const Item& it : ctx.items) { FoldedItem fi; fi.item = &it; folded.push_back(fi); }
        bool result = true;
        if(!f.include.isEmpty()) {
            for(FoldedItem& fi : folded)
                if(!anyGlobMatches(include, fi, &steps)) { result = false; break; }
        }
        if(result && !exclude.isEmpty()) {
            for(FoldedItem& fi : folded) {
                if(anyGlobMatches(exclude, fi, &steps)) { result = false; break; }
                if(steps < 0) break;                    // out of budget: leave now, the entry is hidden below
            }
        }
        if(steps < 0) { ctx.globStepsLeft = 0; ctx.globBudgetExhausted = true; return false; }
        ctx.globStepsLeft = steps;
        if(!result) return false;
    }
    return true;
}

// ---- commands --------------------------------------------------------------------------------------------------------------------
Invocation buildInvocation(const Command& c, const Context& ctx) {
    Invocation inv;
    inv.wait = c.wait;
    inv.inTerminal = c.inTerminal;
    inv.shell = c.useShell;
    const QString bad = checkCommand(c);
    if(!bad.isEmpty()) { inv.error = bad; return inv; }
    const Item first = ctx.items.isEmpty() ? Item() : ctx.items.first();
    const auto fail = [&](const QString& m) { inv.error = m; return inv; };
    const QString parent = first.path.isEmpty() ? QString() : QFileInfo(first.path).absolutePath();
    // Which parts does the command read? A faithful name is required for each of them.
    bool needFirstPath = false, needFirstName = false, needFirstUrl = false, needParent = false, needAllPaths = false, needAllNames = false,
         needAllUrls = false, needFolder = false;
    const auto scan = [&](const QString& t) {
        for(int i = 0; i + 1 < t.size(); ++i) {
            if(t.at(i) != QLatin1Char('%')) continue;
            switch(t.at(i + 1).unicode()) {
            case 'f': needFirstPath = true; break;
            case 'n': needFirstName = true; break;
            case 'u': needFirstUrl = true; break;
            case 'p': needParent = true; break;
            case 'd': needFolder = true; break;
            case 'F': needAllPaths = true; break;
            case 'N': needAllNames = true; break;
            case 'U': needAllUrls = true; break;
            default: break;
            }
            ++i;
        }
    };
    for(const auto& a : c.args) scan(a);
    scan(c.workDir);
    const QString workDirTemplate = c.workDir;
    if((needFirstPath || needFirstName || needFirstUrl || needParent) && ctx.items.isEmpty()) return fail(tr("Não há item selecionado."));
    if((needFirstPath || needFirstName || needFirstUrl || needParent) && lossy(first)) return fail(tr("O nome do item não é UTF-8 válido e não pode ser passado ao comando com segurança."));
    if(needFirstPath && first.path.isEmpty()) return fail(tr("O item não é um arquivo local (%f).") );
    if(needParent && parent.isEmpty()) return fail(tr("O item não é um arquivo local (%p)."));
    if(needFirstUrl && first.url.isEmpty()) return fail(tr("O item não tem URL (%u)."));
    if(needFolder && ctx.folder.isEmpty()) return fail(tr("A pasta atual é desconhecida (%d)."));
    if(needFolder && ctx.folder.contains(QChar::ReplacementCharacter)) return fail(tr("O nome da pasta não é UTF-8 válido e não pode ser passado ao comando com segurança."));
    if(needAllPaths || needAllNames || needAllUrls)
        for(const Item& it : ctx.items) {
            if(lossy(it)) return fail(tr("O nome de um dos itens não é UTF-8 válido e não pode ser passado ao comando com segurança."));
            if(needAllPaths && it.path.isEmpty()) return fail(tr("Um dos itens não é um arquivo local (%F)."));
            if(needAllUrls && it.url.isEmpty()) return fail(tr("Um dos itens não tem URL (%U)."));
        }
    // A file NAME is a path that names the same file with "./" in front, and every name gets it: whatever the name starts with could be read by
    // some program as something else (-rf, --help: an option; +!cmd: an editor command for vim/ex; @file: an options file for gcc/javac/ld).
    // The user's own text owns the start of its argument (--out=%n) and is untouched; paths (%f, %F) start with '/' already.
    const auto dotSlash = [](const QString& name) { return name.contains(QLatin1Char('/')) ? name : QStringLiteral("./") + name; };
    const auto guarded = [](const QString& expanded) { return expanded.startsWith(QLatin1Char('-')) ? QStringLiteral("./") + expanded : expanded; };
    QStringList args;
    for(const QString& a : c.args) {
        if(a == QLatin1String("%F")) { for(const Item& it : ctx.items) args << guarded(it.path); }
        else if(a == QLatin1String("%N")) { for(const Item& it : ctx.items) args << dotSlash(it.name); }
        else if(a == QLatin1String("%U")) { for(const Item& it : ctx.items) args << guarded(it.url); }
        else {
            const QString v = expandSingle(a, first.path, first.name, ctx.folder, parent, first.url);
            args << (a.startsWith(QLatin1String("%n")) ? (first.name.contains(QLatin1Char('/')) ? v : QStringLiteral("./") + v) : (a.startsWith(QLatin1Char('-')) ? v : guarded(v)));
        }
    }
    QString wd;
    if(workDirTemplate.isEmpty()) {
        // The default working folder is the shown one. Its name may not survive a QString (then it would name another folder or none):
        // refused like %d. A shown folder that is not local (trash:///, sftp://, computer:///) has no folder to run in: the home folder is
        // used, never whatever folder the application itself happened to be started from.
        if(ctx.folder.contains(QChar::ReplacementCharacter)) return fail(tr("O nome da pasta não é UTF-8 válido e não pode ser passado ao comando com segurança."));
        wd = ctx.folder.isEmpty() ? QDir::homePath() : ctx.folder;
    } else wd = expandSingle(workDirTemplate, first.path, first.name, ctx.folder, parent, first.url);
    inv.workDir = wd;
    if(c.useShell) {
        inv.program = QStringLiteral("/bin/sh");
        inv.args = QStringList{QStringLiteral("-c"), c.program, QStringLiteral("sh")} + args;
    } else {
        inv.program = c.program;
        inv.args = args;
    }
    return inv;
}

Invocation wrapInTerminal(const Invocation& in, const QString& terminalSetting) {
    Invocation out = in;
    if(!in.error.isEmpty()) return out;
    // The program goes INSIDE the fixed script below ("$0" "$@"), where the shell looks a bare name up in PATH from the shown folder: the caller resolves
    // it to an absolute path first, and here a name that is not one is refused rather than trusted.
    if(!in.program.startsWith(QLatin1Char('/'))) { out.error = tr("O programa «%1» precisa ser um caminho absoluto para rodar no terminal.").arg(in.program); return out; }
    const QStringList parts = QProcess::splitCommand(terminalSetting.trimmed());
    if(parts.isEmpty()) { out.error = tr("Nenhum emulador de terminal está configurado (Preferências > Avançado)."); return out; }
    const QString base = QFileInfo(parts.first()).fileName();
    // How each emulator takes a command VECTOR: "--" (gnome family), "-x" (its -e wants ONE string, which would be re-split and re-interpreted),
    // plain "-e" (xterm and most others take the rest of the line as the vector). lxterminal only has the one-string form: refused.
    const bool dashDash = base.startsWith(QLatin1String("gnome-terminal")) || base == QLatin1String("tilix") || base == QLatin1String("kgx") || base == QLatin1String("ptyxis");
    const bool dashX = base == QLatin1String("xfce4-terminal") || base == QLatin1String("mate-terminal") || base == QLatin1String("terminator");
    if(base == QLatin1String("lxterminal")) {
        out.error = tr("O lxterminal só recebe o comando como um único texto (-e), o que não é seguro com nomes de arquivo. Escolha outro emulador em Preferências > Avançado (xterm, konsole, xfce4-terminal, gnome-terminal...).");
        return out;
    }
    // Fixed script, no user text: it runs "$0" "$@" and waits for Enter so the output stays readable.
    // The closing line is shown in the user's language: the translated text goes into the printf format (its %1 becomes the status), escaped for
    // printf (backslash and percent sign) and for the single quotes around it.
    const QString message = QCoreApplication::translate("PCManFM::ExplorerMenuConfig", "[Concluído, código %1. Pressione Enter para fechar]");
    const auto shellFormat = [](QString text) { text.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('%'), QLatin1String("%%")).replace(QLatin1Char('\''), QLatin1String("'\\''")); return text; };
    const int status = message.indexOf(QLatin1String("%1"));
    const QString format = status < 0 ? shellFormat(message) : shellFormat(message.left(status)) + QLatin1String("%d") + shellFormat(message.mid(status + 2));
    const QString script = QStringLiteral("\"$0\" \"$@\"; s=$?; printf '\\n") + format + QStringLiteral("\\n' \"$s\"; read -r _");
    out.program = parts.first();
    out.args = parts.mid(1);
    out.args << (dashDash ? QStringLiteral("--") : (dashX ? QStringLiteral("-x") : QStringLiteral("-e"))) << QStringLiteral("/bin/sh") << QStringLiteral("-c") << script << in.program;
    out.args += in.args;
    out.shell = false;
    return out;
}

// ---- plan ------------------------------------------------------------------------------------------------------------------------
namespace {
bool buildNode(const Entry& e, const Context& ctx, PlanNode* out) {
    if(e.kind == Kind::Separator) { out->type = PlanNode::Type::Separator; out->id = e.id; return true; }
    if(!matches(e, ctx)) return false;
    out->id = e.id;
    out->entry = e;
    if(e.kind == Kind::Custom) { out->type = PlanNode::Type::Custom; return true; }
    out->type = PlanNode::Type::Submenu;
    out->entry.children.clear();
    for(const Entry& c : e.children) {
        PlanNode child;
        if(c.kind == Kind::Builtin) continue;
        if(buildNode(c, ctx, &child)) out->children.push_back(child);
    }
    // separators: none first/last/doubled; a submenu with nothing to show disappears
    QList<PlanNode> clean;
    for(const auto& n : std::as_const(out->children)) {
        if(n.type == PlanNode::Type::Separator && (clean.isEmpty() || clean.last().type == PlanNode::Type::Separator)) continue;
        clean.push_back(n);
    }
    while(!clean.isEmpty() && clean.last().type == PlanNode::Type::Separator) clean.removeLast();
    out->children = clean;
    return !clean.isEmpty();
}
}  // namespace

QList<PlanNode> plan(const Config& cfg, const Context& ctx, const QStringList& base, QStringList* warnings) {
    Config copy = cfg;
    const QStringList notes = normalize(&copy);
    if(warnings) *warnings += notes;
    const QList<Entry>& layout = copy.layout(ctx.surface);
    const auto baseNode = [](const QString& id) {
        PlanNode n;
        if(id == QLatin1String(kSeparatorMarker)) { n.type = PlanNode::Type::Separator; n.id = QStringLiteral("sep.base"); }
        else if(id == QLatin1String(kExtrasId)) { n.type = PlanNode::Type::Extras; n.id = id; }
        else { n.type = PlanNode::Type::Builtin; n.id = id; }
        return n;
    };
    QSet<QString> present;
    for(const auto& id : base) if(id != QLatin1String(kSeparatorMarker)) present.insert(id);
    QList<PlanNode> out;
    if(isFactoryOrder(layout, ctx.surface)) {
        for(const auto& id : base) out.push_back(baseNode(id));
        int cursor = 0;
        for(const Entry& e : layout) {
            if(e.kind == Kind::Builtin) {
                for(int i = 0; i < out.size(); ++i)
                    if(out.at(i).type != PlanNode::Type::Separator && out.at(i).id == e.id) { cursor = i + 1; break; }
                continue;
            }
            if(e.kind == Kind::Separator && isFactorySeparatorId(e.id)) {
                // The factory divider that follows the entry the cursor is behind: whatever comes next in the layout belongs AFTER it. (When the
                // menu has no divider there - the group before it is empty for this selection - the cursor simply stays.)
                if(cursor < out.size() && out.at(cursor).type == PlanNode::Type::Separator) ++cursor;
                continue;
            }
            PlanNode n;
            if(buildNode(e, ctx, &n)) out.insert(cursor++, n);
        }
    } else {
        QSet<QString> emitted;
        for(const Entry& e : layout) {
            if(e.kind == Kind::Builtin) {
                if(!present.contains(e.id)) continue;
                emitted.insert(e.id);
                out.push_back(baseNode(e.id));
                continue;
            }
            PlanNode n;
            if(buildNode(e, ctx, &n)) out.push_back(n);
        }
        for(const auto& id : base)   // cannot happen after normalize(): defence in depth
            if(id != QLatin1String(kSeparatorMarker) && !emitted.contains(id)) {
                out.push_back(baseNode(id));
                if(warnings) *warnings += tr("«%1» não estava na ordem e foi anexado ao fim.").arg(id);
            }
    }
    if(ctx.globBudgetExhausted && warnings) *warnings += tr("Os filtros de algumas entradas personalizadas pedem trabalho demais para esta seleção; elas foram ocultadas neste menu.");
    QList<PlanNode> clean;
    for(const auto& n : std::as_const(out)) {
        if(n.type == PlanNode::Type::Separator && (clean.isEmpty() || clean.last().type == PlanNode::Type::Separator)) continue;
        clean.push_back(n);
    }
    while(!clean.isEmpty() && clean.last().type == PlanNode::Type::Separator) clean.removeLast();
    return clean;
}

}  // namespace ExplorerMenuConfig
}  // namespace PCManFM
