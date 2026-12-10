// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "portalconvert.h"

#include "../pcmanfm/explorerportaloptin.h"

#include <QDBusMetaType>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QMimeType>
#include <QRegularExpression>
#include <QSet>

namespace PortalConvert {

namespace {
constexpr int kMaxFilters = 64;
constexpr int kMaxSpecs = 256;
constexpr int kMaxText = 512;           // title / labels / names, in characters
constexpr int kMaxPathBytes = 4096;
constexpr int kMaxFiles = 4096;

QString clean(const QString& s, int maxChars)
{
    QString out;
    out.reserve(qMin<int>(s.size(), maxChars));
    for(const QChar c : s) {
        if(out.size() >= maxChars) {
            break;
        }
        const ushort u = c.unicode();
        // control characters (C0, DEL, C1), line/paragraph separators and bidi overrides/isolates become a blank
        if(u < 0x20 || (u >= 0x7f && u < 0xa0) || u == 0x2028 || u == 0x2029 || (u >= 0x202a && u <= 0x202e) || (u >= 0x2066 && u <= 0x2069)) {
            out += QLatin1Char(' ');
        } else {
            out += c;
        }
    }
    return out.trimmed();
}

// `ay` (NUL terminated by the portal's convention) -> valid UTF-8 absolute path, else empty.
QString pathFromBytes(const QByteArray& raw)
{
    QByteArray b = raw;
    const int nul = b.indexOf('\0');
    if(nul >= 0) {
        b.truncate(nul);
    }
    if(b.isEmpty() || b.size() > kMaxPathBytes || !b.startsWith('/')) {
        return {};
    }
    QStringDecoder dec(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString s = dec(b);
    if(dec.hasError()) {
        return {};
    }
    return isSafePath(s) ? s : QString();
}

QByteArray bytesOf(const QVariant& v)
{
    if(v.metaType().id() == QMetaType::QByteArray) {
        return v.toByteArray();
    }
    return qdbus_cast<QByteArray>(v);
}

bool validGlob(const QString& g)
{
    if(g.isEmpty() || g.size() > 128) {
        return false;
    }
    for(const QChar c : g) {
        const ushort u = c.unicode();
        if(u <= 0x20 || u == 0x7f || c == QLatin1Char(';') || c == QLatin1Char('(') || c == QLatin1Char(')') || c.isSurrogate()) {
            return false;
        }
    }
    return true;
}
}  // namespace

void registerDBusTypes()
{
    qDBusRegisterMetaType<FilterSpec>();
    qDBusRegisterMetaType<QList<FilterSpec>>();
    qDBusRegisterMetaType<Filter>();
    qDBusRegisterMetaType<QList<Filter>>();
}

bool isSafeComponent(const QString& name)
{
    if(name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..") || name.contains(QLatin1Char('/')) || name.contains(QChar(0))) {
        return false;
    }
    if(name.toUtf8().size() > 255) {
        return false;
    }
    for(const QChar c : name) {
        if(c.unicode() < 0x20 || c.unicode() == 0x7f) {
            return false;
        }
    }
    return true;
}

bool isSafePath(const QString& path)
{
    if(path.isEmpty() || !path.startsWith(QLatin1Char('/')) || path.contains(QChar(0))) {
        return false;
    }
    for(int i = 0; i < path.size(); ++i) {
        const QChar c = path.at(i);
        if(c == QChar(0xfffd)) {  // what a decoder leaves where the bytes were not UTF-8
            return false;
        }
        if(c.isHighSurrogate()) {
            if(i + 1 >= path.size() || !path.at(i + 1).isLowSurrogate()) {
                return false;
            }
            ++i;
        } else if(c.isLowSurrogate()) {
            return false;
        }
    }
    return path.toUtf8().size() <= kMaxPathBytes;
}

QString fileUri(const QString& path)
{
    if(!isSafePath(path)) {
        return {};
    }
    const QByteArray bytes = path.toUtf8();
    QByteArray out("file://");
    static const char hex[] = "0123456789ABCDEF";
    for(const uchar b : bytes) {
        const bool plain = (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') || b == '-' || b == '.' || b == '_' || b == '~' || b == '/';
        if(plain) {
            out += char(b);
        } else {
            out += '%';
            out += hex[b >> 4];
            out += hex[b & 15];
        }
    }
    return QString::fromLatin1(out);
}

Options parseOptions(Kind kind, const QString& parentWindow, const QString& title, const QVariantMap& options)
{
    Options o;
    o.kind = kind;
    o.title = clean(title, kMaxText);
    o.acceptLabel = clean(options.value(QStringLiteral("accept_label")).toString(), 64);
    o.multiple = options.value(QStringLiteral("multiple")).toBool();
    o.directory = options.value(QStringLiteral("directory")).toBool();

    static const QRegularExpression x11(QStringLiteral("^x11:(?:0[xX])?([0-9A-Fa-f]{1,16})$"));
    const QRegularExpressionMatch m = x11.match(parentWindow);
    if(m.hasMatch()) {
        bool ok = false;
        o.parentXid = m.captured(1).toULongLong(&ok, 16);
        if(!ok || o.parentXid > 0xFFFFFFFFull) {   // an X11 window id has 32 bits; the CLI refuses more (exit 2) and the request would fail
            o.parentXid = 0;
        }
    }

    if(options.contains(QStringLiteral("choices"))) {
        // a(ssa(ss)s): only "is there any" matters (phase 1 delegates them)
        const QVariant v = options.value(QStringLiteral("choices"));
        const QDBusArgument arg = qvariant_cast<QDBusArgument>(v);
        if(arg.currentType() == QDBusArgument::ArrayType) {
            QDBusArgument a = arg;
            a.beginArray();
            o.hasChoices = !a.atEnd();
        } else {
            o.hasChoices = true;  // not the expected shape: do not guess, let the reference backend deal with it
        }
    }

    const QString name = options.value(QStringLiteral("current_name")).toString();
    if(isSafeComponent(name)) {
        o.currentName = name;
    }
    o.currentFolder = pathFromBytes(bytesOf(options.value(QStringLiteral("current_folder"))));
    o.currentFile = pathFromBytes(bytesOf(options.value(QStringLiteral("current_file"))));

    if(options.contains(QStringLiteral("filters"))) {
        const QList<Filter> all = qdbus_cast<QList<Filter>>(options.value(QStringLiteral("filters")));
        for(const Filter& f : all) {
            if(o.filters.size() >= kMaxFilters) {
                break;
            }
            Filter c;
            c.name = f.name;
            c.specs = f.specs.mid(0, kMaxSpecs);
            o.filters << c;
        }
    }
    if(options.contains(QStringLiteral("current_filter"))) {
        const Filter f = qdbus_cast<Filter>(options.value(QStringLiteral("current_filter")));
        if(!f.name.isEmpty() || !f.specs.isEmpty()) {
            o.currentFilter = f;
            o.hasCurrentFilter = true;
        }
    }
    if(kind == Kind::SaveFiles) {
        const QList<QByteArray> raw = qdbus_cast<QList<QByteArray>>(options.value(QStringLiteral("files")));
        for(const QByteArray& r : raw) {
            QByteArray b = r;
            const int nul = b.indexOf('\0');
            if(nul >= 0) {
                b.truncate(nul);
            }
            QStringDecoder dec(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
            const QString s = dec(b);
            if(!dec.hasError() && isSafeComponent(s) && o.saveFilesNames.size() < kMaxFiles) {
                o.saveFilesNames << s;
            }
        }
    }
    return o;
}

QList<CliFilter> toCliFilters(const QList<Filter>& filters)
{
    QList<CliFilter> out;
    static QMimeDatabase db;
    for(const Filter& f : filters) {
        QStringList patterns;
        for(const FilterSpec& s : f.specs) {
            if(s.kind == 0) {
                if(validGlob(s.value) && !patterns.contains(s.value)) {
                    patterns << s.value;
                }
            } else if(s.kind == 1) {
                QStringList mimes;
                if(s.value.endsWith(QLatin1String("/*")) && s.value.size() <= 64) {
                    const QString prefix = s.value.left(s.value.size() - 1);
                    const auto all = db.allMimeTypes();
                    for(const QMimeType& t : all) {
                        if(t.name().startsWith(prefix)) {
                            mimes << t.name();
                        }
                    }
                } else {
                    mimes << s.value;
                }
                for(const QString& mname : std::as_const(mimes)) {
                    const QMimeType t = db.mimeTypeForName(mname);
                    if(!t.isValid()) {
                        continue;
                    }
                    const QStringList globs = t.globPatterns();
                    for(const QString& g : globs) {
                        if(validGlob(g) && !patterns.contains(g) && patterns.size() < 512) {
                            patterns << g;
                        }
                    }
                }
            }
        }
        if(patterns.isEmpty()) {
            continue;  // nothing the dialog could match: leave this entry out (the dialog always offers "All files")
        }
        QString name = clean(f.name, 120);
        name.replace(QLatin1Char(';'), QLatin1Char(','));
        if(name.isEmpty()) {
            name = patterns.first();
        }
        CliFilter c;
        c.source = f;
        c.label = name + QLatin1String(" (") + patterns.join(QLatin1Char(' ')) + QLatin1Char(')');
        out << c;
    }
    return out;
}

QString joinCliFilters(const QList<CliFilter>& filters)
{
    QStringList labels;
    for(const CliFilter& f : filters) {
        labels << f.label;
    }
    return labels.join(QLatin1String(";;"));
}

bool matchFilter(const QList<CliFilter>& filters, const QString& cliFilter, Filter* out)
{
    for(const CliFilter& f : filters) {
        if(f.label == cliFilter) {
            *out = f.source;
            return true;
        }
    }
    return false;
}

QString rememberKeyFor(const QString& appId)
{
    static const QRegularExpression plain(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9._-]{0,79}\\z"));
    return plain.match(appId).hasMatch() ? appId : QStringLiteral("portal");
}

QStringList buildArguments(const Options& o, const QList<CliFilter>& cliFilters, bool passParent, const QString& profile, const QString& rememberKey)
{
    QStringList a;
    if(ExplorerPortalOptIn::isValidProfileName(profile)) {   // the same rule that wrote it: defence in depth, the value ends in the CLI's argv
        a << QStringLiteral("--profile") << profile;
    }
    QString mode = QStringLiteral("open");
    if(o.kind == Kind::SaveFiles || o.directory) {
        mode = QStringLiteral("folder");
    } else if(o.kind == Kind::Save) {
        mode = QStringLiteral("save");
    } else if(o.multiple) {
        mode = QStringLiteral("open-multiple");  // design 4.1 / explorerfdcli.h: a mode of its own, not a flag
    }
    a << QStringLiteral("--file-dialog") << mode;
    if(!rememberKey.isEmpty() && rememberKeyFor(rememberKey) == rememberKey) {   // defence in depth: the value ends in the CLI's argv
        a << QStringLiteral("--remember-key") << rememberKey;
    }
    if(!o.title.isEmpty()) {
        a << QStringLiteral("--title") << o.title;
    }
    QString dir = o.currentFolder;
    QString name = o.currentName;
    if(o.kind == Kind::Save && !o.currentFile.isEmpty()) {  // like the reference backend: the file to preselect wins
        const int slash = o.currentFile.lastIndexOf(QLatin1Char('/'));
        const QString base = o.currentFile.mid(slash + 1);
        if(isSafeComponent(base)) {
            dir = slash > 0 ? o.currentFile.left(slash) : QStringLiteral("/");
            name = base;
        }
    }
    if(!dir.isEmpty()) {
        a << QStringLiteral("--dir") << dir;
    }
    if(!name.isEmpty() && o.kind == Kind::Save) {
        a << QStringLiteral("--name") << name;
    }
    if(!o.directory && o.kind != Kind::SaveFiles && !cliFilters.isEmpty()) {
        a << QStringLiteral("--filter") << joinCliFilters(cliFilters);
        Filter cur;
        if(o.hasCurrentFilter) {
            for(const CliFilter& f : cliFilters) {
                if(f.source == o.currentFilter || f.source.name == o.currentFilter.name) {
                    a << QStringLiteral("--selected-filter") << f.label;
                    break;
                }
            }
        }
    }
    if(!o.acceptLabel.isEmpty()) {
        a << QStringLiteral("--accept-label") << o.acceptLabel;
    }
    if(passParent && o.parentXid) {
        a << QStringLiteral("--parent-xid") << QString::number(o.parentXid);
    }
    a << QStringLiteral("--json");
    return a;
}

CliResult parseCliOutput(const QByteArray& json, bool multiple)
{
    CliResult r;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if(pe.error != QJsonParseError::NoError || !doc.isObject()) {
        r.error = QStringLiteral("not-json");
        return r;
    }
    const QJsonObject o = doc.object();
    if(!o.value(QStringLiteral("accepted")).isBool()) {
        r.error = QStringLiteral("no-accepted");
        return r;
    }
    r.accepted = o.value(QStringLiteral("accepted")).toBool();
    r.filter = o.value(QStringLiteral("filter")).toString();
    if(!r.accepted) {
        r.ok = true;
        return r;
    }
    const QJsonValue files = o.value(QStringLiteral("files"));
    if(!files.isArray()) {
        r.error = QStringLiteral("no-files");
        return r;
    }
    const QJsonArray arr = files.toArray();
    if(arr.isEmpty() || arr.size() > kMaxFiles || (!multiple && arr.size() != 1)) {
        r.error = QStringLiteral("file-count");
        return r;
    }
    QSet<QString> seen;
    for(const QJsonValue& v : arr) {
        if(!v.isString() || !isSafePath(v.toString())) {
            r.error = QStringLiteral("unsafe-path");
            r.files.clear();
            return r;
        }
        if(!seen.contains(v.toString())) {
            seen.insert(v.toString());
            r.files << v.toString();
        }
    }
    r.ok = true;
    return r;
}

}  // namespace PortalConvert

QDBusArgument& operator<<(QDBusArgument& a, const PortalConvert::FilterSpec& s)
{
    a.beginStructure();
    a << s.kind << s.value;
    a.endStructure();
    return a;
}

const QDBusArgument& operator>>(const QDBusArgument& a, PortalConvert::FilterSpec& s)
{
    a.beginStructure();
    a >> s.kind >> s.value;
    a.endStructure();
    return a;
}

QDBusArgument& operator<<(QDBusArgument& a, const PortalConvert::Filter& f)
{
    a.beginStructure();
    a << f.name << f.specs;
    a.endStructure();
    return a;
}

const QDBusArgument& operator>>(const QDBusArgument& a, PortalConvert::Filter& f)
{
    a.beginStructure();
    a >> f.name >> f.specs;
    a.endStructure();
    return a;
}
