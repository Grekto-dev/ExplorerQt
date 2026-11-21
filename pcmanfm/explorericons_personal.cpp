// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons_personal.h"
#include "explorericons.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QTemporaryDir>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <cmath>
#include <memory>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM::Folder11Personal {
namespace {
using namespace Qt::StringLiterals;

// Closed lists for both filesystem input and Qt output; never enumerate the pack.
struct Role {
    const char* stem;
    const char* aliases[2];
};
constexpr Role kRoles[] = {
    {"folder",    {"inode-directory", nullptr}},
    {"downloads", {"folder-download", "folder-downloads"}},
    {"music",     {"folder-music", nullptr}},
    {"pictures",  {"folder-pictures", nullptr}},
};
constexpr qsizetype kSvgLimit = 128 * 1024;
constexpr int kRasterSizes[] = {16, 20, 24, 32, 40, 48, 64, 96, 128, 192, 256, 512};

QByteArray readSvg(int dir, const QByteArray& name) {
    // Read through the same descriptor we checked. O_NONBLOCK avoids blocking on a FIFO.
    const int fd = ::openat(dir, name.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if(fd < 0) return {};
    const auto close = qScopeGuard([fd] { ::close(fd); });
    struct stat st{};
    if(::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > kSvgLimit) return {};
    QFile file;
    if(!file.open(fd, QIODevice::ReadOnly, QFileDevice::DontCloseHandle)) return {};
    const auto bytes = file.read(kSvgLimit + 1);
    return bytes.size() <= kSvgLimit && file.error() == QFileDevice::NoError ? bytes : QByteArray{};
}

bool isGradient(const QString& name) {
    return name == u"linearGradient" || name == u"radialGradient";
}

bool allowedChild(const QString& parent, const QString& element) {
    static const QSet<QString> shapes{u"path"_s, u"rect"_s, u"circle"_s, u"ellipse"_s, u"line"_s, u"polygon"_s, u"polyline"_s};
    if(parent == u"svg" || parent == u"g")
        return shapes.contains(element) || element == u"g" || (parent == u"svg" && element == u"defs");
    if(parent == u"defs") return isGradient(element);
    return isGradient(parent) && element == u"stop";
}

bool boundedNumbers(const QString& value) {
    static const QRegularExpression number(uR"([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)"_s);
    auto matches = number.globalMatch(value);
    while(matches.hasNext()) {
        bool ok = false;
        const double n = matches.next().capturedView().toDouble(&ok);
        if(!ok || !std::isfinite(n) || std::abs(n) > 32768) return false;
    }
    return true;
}

bool allowedAttribute(const QString& name, const QString& value, QSet<QString>& references) {
    static const QSet<QString> geometry{u"x"_s, u"y"_s, u"width"_s, u"height"_s, u"cx"_s, u"cy"_s, u"r"_s, u"rx"_s, u"ry"_s,
        u"fx"_s, u"fy"_s, u"x1"_s, u"x2"_s, u"y1"_s, u"y2"_s, u"offset"_s, u"stroke-width"_s, u"stroke-miterlimit"_s};
    static const QSet<QString> opacities{u"opacity"_s, u"fill-opacity"_s, u"stroke-opacity"_s, u"stop-opacity"_s};
    static const QHash<QString, QStringList> keywords{
        {u"fill-rule"_s, {u"nonzero"_s, u"evenodd"_s}}, {u"stroke-linecap"_s, {u"butt"_s, u"round"_s, u"square"_s}},
        {u"stroke-linejoin"_s, {u"miter"_s, u"round"_s, u"bevel"_s}},
        {u"gradientUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"spreadMethod"_s, {u"pad"_s, u"reflect"_s, u"repeat"_s}}, {u"version"_s, {u"1.0"_s, u"1.1"_s, u"1.2"_s}},
    };
    static const QRegularExpression ref(uR"(\Aurl\(#([A-Za-z_][A-Za-z0-9_.-]{0,63})\)\z)"_s);
    static const QRegularExpression length(uR"(\A[+\-0-9.eE]+(?:%|px)?\z)"_s);
    static const QRegularExpression numericList(uR"(\A[0-9.eE+,\-\s]+\z)"_s);
    static const QRegularExpression pathData(uR"(\A[0-9.eE+,\-\sMmZzLlHhVvCcSsQqTtAa]+\z)"_s);
    static const QRegularExpression transform(uR"(\A(?:\s*(?:matrix|translate|scale|rotate|skewX|skewY)\s*\([0-9.eE+,\-\s]+\)\s*,?)+\s*\z)"_s);
    if(value.isEmpty()) return false;
    if(name == u"fill" || name == u"stroke" || name == u"stop-color") {
        const auto match = ref.match(value);
        if(name != u"stop-color" && match.hasMatch()) {
            references.insert(match.captured(1));
            return true;
        }
        return value == u"none" || QColor::isValidColorName(value);
    }
    if(opacities.contains(name)) {
        bool ok = false;
        const double n = value.toDouble(&ok);
        return ok && std::isfinite(n) && n >= 0 && n <= 1;
    }
    const QRegularExpression* format = nullptr;
    if(geometry.contains(name)) format = &length;
    else if(name == u"viewBox" || name == u"points") format = &numericList;
    else if(name == u"d") format = &pathData;
    else if(name == u"transform" || name == u"gradientTransform") format = &transform;
    return format ? format->match(value).hasMatch() && boundedNumbers(value) : keywords.value(name).contains(value);
}

// QtSvg sees only reserialized markup; no user-provided CSS, URI or filename reaches the renderer.
QByteArray passiveSvg(const QByteArray& source) {
    if(source.isEmpty()) return {};
    static const QRegularExpression id(uR"(\A[A-Za-z_][A-Za-z0-9_.-]{0,63}\z)"_s);
    const auto svgNs = u"http://www.w3.org/2000/svg"_s;
    QXmlStreamReader reader(source);
    QByteArray safe;
    QXmlStreamWriter writer(&safe);
    QStringList parents;
    QSet<QString> gradients, references;
    int elements = 0;
    while(!reader.atEnd()) {
        switch(reader.readNext()) {
        case QXmlStreamReader::StartElement: {
            if(reader.namespaceUri() != svgNs || ++elements > 512 || parents.size() >= 16) return {};
            const QString element = reader.name().toString();
            if(parents.isEmpty()) {
                if(elements != 1 || element != u"svg") return {};
            } else if(!allowedChild(parents.last(), element)) return {};
            parents.append(element);
            writer.writeStartElement(element);
            if(elements == 1) writer.writeDefaultNamespace(svgNs);
            for(const auto& attribute : reader.attributes()) {
                if(!attribute.namespaceUri().isEmpty()) return {};
                const QString name = attribute.name().toString();
                const QString value = attribute.value().toString().trimmed();
                if(name == u"id") {
                    if(!id.match(value).hasMatch()) return {};
                    if(!isGradient(element)) continue; // Only gradients may be referenced.
                    if(gradients.contains(value)) return {};
                    gradients.insert(value);
                } else if(!allowedAttribute(name, value, references)) return {};
                writer.writeAttribute(name, value);
            }
            break;
        }
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            parents.removeLast();
            break;
        case QXmlStreamReader::DTD:
        case QXmlStreamReader::ProcessingInstruction:
        case QXmlStreamReader::EntityReference:
            return {};
        case QXmlStreamReader::Characters:
            if(!reader.isWhitespace()) return {};
            break;
        default:
            break;
        }
    }
    return !reader.hasError() && gradients.contains(references) ? safe : QByteArray{};
}

QImage rasterize(QSvgRenderer& renderer, int side) {
    QImage raster(side, side, QImage::Format_ARGB32_Premultiplied);
    raster.fill(Qt::transparent);
    const QSize fitted = renderer.defaultSize().scaled(side, side, Qt::KeepAspectRatio);
    QPainter painter(&raster);
    renderer.render(&painter, QRectF((side - fitted.width()) / 2.0, (side - fitted.height()) / 2.0, fitted.width(), fitted.height()));
    return raster;
}

bool usableRaster(const QImage& raster) {
    // Reject opaque plates and require some ink with 3:1 contrast on both selection surfaces.
    const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    const double light = linear(0xe6 / 255.0), dark = linear(0x50 / 255.0);
    const QImage pixels = raster.convertToFormat(QImage::Format_ARGB32);
    const int side = raster.width(), area = side * side;
    int clear = 0, lightInk = 0, darkInk = 0;
    for(int y = 0; y < side; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(pixels.constScanLine(y));
        for(int x = 0; x < side; ++x) {
            const QRgb p = row[x];
            if(qAlpha(p) < 16) ++clear;
            if(qAlpha(p) < 192) continue;
            const double a = qAlpha(p) / 255.0;
            const auto against = [&](int bg) {
                const auto channel = [&](int v) { return linear((a * v + (1.0 - a) * bg) / 255.0); };
                return 0.2126 * channel(qRed(p)) + 0.7152 * channel(qGreen(p)) + 0.0722 * channel(qBlue(p));
            };
            if((light + 0.05) >= 3.0 * (against(0xe6) + 0.05)) ++lightInk;
            if((against(0x50) + 0.05) >= 3.0 * (dark + 0.05)) ++darkInk;
        }
    }
    return clear >= area / 8 && lightInk >= qMax(3, area / 64) && darkInk >= qMax(3, area / 64);
}

struct Theme {
    std::unique_ptr<QTemporaryDir> root;
    QString name;
    QSet<QString> overrides;
};

bool writeIndex(const Theme& theme, bool dark) {
    QStringList directories;
    QString sections;
    for(const int size : kRasterSizes) {
        const QString n = QString::number(size);
        directories << n;
        sections += u"\n["_s + n + u"]\nSize="_s + n + u"\nType=Fixed\nContext=Places\n"_s;
    }
    const QString name = dark ? theme.name + u"-dark"_s : theme.name;
    QFile index(theme.root->filePath(name + u"/index.theme"_s));
    const QByteArray data = (u"[Icon Theme]\nName="_s + name + u"\nInherits="_s + ExplorerIcons::themeName(dark)
                             + u"\nDirectories="_s + directories.join(u',') + u'\n' + sections).toUtf8();
    return index.open(QIODevice::WriteOnly) && index.write(data) == data.size() && index.flush();
}

Theme loadTheme() {
    const QString configPath = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if(!configPath.startsWith(u'/')) return {};
    constexpr int dirFlags = O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW;
    const int config = ::open(QFile::encodeName(configPath).constData(), dirFlags);
    if(config < 0) return {};
    const auto closeConfig = qScopeGuard([config] { ::close(config); });
    const int app = ::openat(config, "win11-explorer-qt", dirFlags);
    if(app < 0) return {};
    const auto closeApp = qScopeGuard([app] { ::close(app); });
    const int pack = ::openat(app, "folder11-personal", dirFlags);
    if(pack < 0) return {};
    const auto closePack = qScopeGuard([pack] { ::close(pack); });

    Theme theme;
    for(const auto& role : kRoles) {
        const QByteArray stem(role.stem);
        const auto svg = passiveSvg(readSvg(pack, stem + ".svg"));
        QSvgRenderer base;
        if(svg.isEmpty() || !base.load(svg) || base.defaultSize().isEmpty() || !usableRaster(rasterize(base, 16))) continue;
        if(!theme.root) {
            theme.root = std::make_unique<QTemporaryDir>(QDir::tempPath() + u"/grekto-folder11-personal-XXXXXX"_s);
            if(!theme.root->isValid()) return {};
            theme.name = QFileInfo(theme.root->path()).fileName();
        }
        QStringList names{QString::fromLatin1(role.stem)};
        for(const char* alias : role.aliases) if(alias) names << QString::fromLatin1(alias);
        for(const int size : kRasterSizes) {
            QImage raster;
            if(size == 16 || size == 24 || size == 32) {
                const auto variant = passiveSvg(readSvg(pack, stem + '-' + QByteArray::number(size) + ".svg"));
                QSvgRenderer small;
                if(!variant.isEmpty() && small.load(variant) && !small.defaultSize().isEmpty()) {
                    raster = rasterize(small, size);
                    if(!usableRaster(raster)) raster = {};
                }
            }
            if(raster.isNull()) raster = rasterize(base, size);
            for(const auto& suffix : {QString(), u"-dark"_s}) {
                const QString dir = theme.root->filePath(theme.name + suffix + u'/' + QString::number(size));
                if(!QDir().mkpath(dir)) return {};
                for(const auto& name : names) if(!raster.save(dir + u'/' + name + u".png"_s, "PNG")) return {};
            }
        }
        for(const auto& name : names) theme.overrides.insert(name);
    }
    if(theme.root && (!writeIndex(theme, false) || !writeIndex(theme, true))) return {};
    return theme;
}

const Theme& personalTheme() {
    // Read once per launch; switching schemes cannot reopen or reinterpret user SVGs.
    static const Theme theme = loadTheme();
    return theme;
}
}

QString themePath() {
    const auto& theme = personalTheme();
    return theme.root ? theme.root->path() : QString{};
}

QString themeName(bool dark) {
    const auto& name = personalTheme().name;
    return dark ? name + u"-dark"_s : name;
}

bool overrides(const QString& name) {
    return personalTheme().overrides.contains(name);
}
}
