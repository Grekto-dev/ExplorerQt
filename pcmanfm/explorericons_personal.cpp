// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons_personal.h"
#include "explorericons.h"

#include <QDebug>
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
#include <QRectF>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>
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
    {"videos",    {"folder-videos", nullptr}},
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

// ---- SVG passivo: allowlist fechada. Nada do que o usuário escreve chega ao Qt; só o XML reserializado. ----
// Limites (decididos pela medição do pacote real, com folga): ver docs/fidelity/icons.md.
constexpr int kMaxElements = 1536, kMaxDepth = 16, kMaxPerKind = 128, kMaxPrimitivesPerFilter = 32,
              kMaxRefSites = 512, kMaxCost = 20000, kMaxListNumbers = 24;
constexpr double kMaxStdDeviation = 64;

enum class Kind { None, Gradient, Filter, Mask, Clip };

bool isGradient(const QString& name) {
    return name == u"linearGradient" || name == u"radialGradient";
}

Kind kindOf(const QString& element) {
    if(isGradient(element)) return Kind::Gradient;
    if(element == u"filter") return Kind::Filter;
    if(element == u"mask") return Kind::Mask;
    if(element == u"clipPath") return Kind::Clip;
    return Kind::None;
}

bool isShape(const QString& element) {
    static const QSet<QString> shapes{u"path"_s, u"rect"_s, u"circle"_s, u"ellipse"_s, u"line"_s, u"polygon"_s, u"polyline"_s};
    return shapes.contains(element);
}

bool isPrimitive(const QString& element) {
    static const QSet<QString> primitives{u"feGaussianBlur"_s, u"feOffset"_s, u"feColorMatrix"_s, u"feFlood"_s,
        u"feComposite"_s, u"feMerge"_s, u"feBlend"_s};
    return primitives.contains(element);
}

bool allowedChild(const QString& parent, const QString& element) {
    if(parent == u"svg" || parent == u"g")
        return isShape(element) || element == u"g" || (parent == u"svg" && element == u"defs")
            || element == u"mask" || element == u"clipPath"; // mask/clipPath are never rendered in place
    if(parent == u"defs") return kindOf(element) != Kind::None;
    if(parent == u"mask") return isShape(element) || element == u"g";
    if(parent == u"clipPath") return isShape(element);
    if(parent == u"filter") return isPrimitive(element);
    if(parent == u"feMerge") return element == u"feMergeNode";
    return isGradient(parent) && element == u"stop";
}

bool boundedNumbers(const QString& value) {
    static const QRegularExpression number(uR"([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)"_s);
    auto matches = number.globalMatch(value);
    int count = 0;
    while(matches.hasNext()) {
        bool ok = false;
        const double n = matches.next().capturedView().toDouble(&ok);
        if(!ok || !std::isfinite(n) || std::abs(n) > 32768 || ++count > 4096) return false;
    }
    return true;
}

bool numberInRange(const QString& value, double lo, double hi) {
    bool ok = false;
    const double n = value.toDouble(&ok);
    return ok && std::isfinite(n) && n >= lo && n <= hi;
}

// `style` is never forwarded: only these declarations survive, with closed values.
bool cleanStyle(const QString& value, QString& out) {
    static const QHash<QString, QStringList> allowed{
        {u"mask-type"_s, {u"alpha"_s, u"luminance"_s}},
        {u"mix-blend-mode"_s, {u"normal"_s, u"multiply"_s, u"soft-light"_s, u"passthrough"_s}},
    };
    QStringList kept;
    const auto declarations = value.split(u';', Qt::SkipEmptyParts);
    if(declarations.size() > 4) return false;
    for(const auto& declaration : declarations) {
        const int colon = declaration.indexOf(u':');
        if(colon < 0) return false;
        const QString key = declaration.left(colon).trimmed(), val = declaration.mid(colon + 1).trimmed();
        if(!allowed.value(key).contains(val)) return false;
        kept << key + u':' + val;
    }
    out = kept.join(u';');
    return !out.isEmpty();
}

struct Refs {
    QSet<QString> gradient, filter, mask, clip;
};

// `element` decides which attributes are legal where; references are recorded by kind for later id/type checks.
bool allowedAttribute(const QString& element, const QString& name, const QString& value, Refs& refs) {
    static const QSet<QString> geometry{u"x"_s, u"y"_s, u"width"_s, u"height"_s, u"cx"_s, u"cy"_s, u"r"_s, u"rx"_s, u"ry"_s,
        u"fx"_s, u"fy"_s, u"x1"_s, u"x2"_s, u"y1"_s, u"y2"_s, u"offset"_s, u"stroke-width"_s, u"stroke-miterlimit"_s};
    static const QSet<QString> opacities{u"opacity"_s, u"fill-opacity"_s, u"stroke-opacity"_s, u"stop-opacity"_s,
        u"flood-opacity"_s};
    static const QHash<QString, QStringList> keywords{
        {u"fill-rule"_s, {u"nonzero"_s, u"evenodd"_s}}, {u"clip-rule"_s, {u"nonzero"_s, u"evenodd"_s}},
        {u"stroke-linecap"_s, {u"butt"_s, u"round"_s, u"square"_s}},
        {u"stroke-linejoin"_s, {u"miter"_s, u"round"_s, u"bevel"_s}},
        {u"gradientUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"filterUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"primitiveUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"maskUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"maskContentUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"clipPathUnits"_s, {u"userSpaceOnUse"_s, u"objectBoundingBox"_s}},
        {u"color-interpolation-filters"_s, {u"sRGB"_s, u"linearRGB"_s, u"auto"_s}},
        {u"spreadMethod"_s, {u"pad"_s, u"reflect"_s, u"repeat"_s}}, {u"version"_s, {u"1.0"_s, u"1.1"_s, u"1.2"_s}},
        {u"type"_s, {u"matrix"_s, u"saturate"_s, u"hueRotate"_s, u"luminanceToAlpha"_s}},
        {u"mode"_s, {u"normal"_s, u"multiply"_s, u"screen"_s, u"darken"_s, u"lighten"_s, u"soft-light"_s}},
    };
    static const QRegularExpression ref(uR"(\Aurl\(#([A-Za-z_][A-Za-z0-9_./-]{0,63})\)\z)"_s);
    static const QRegularExpression length(uR"(\A[+\-0-9.eE]+(?:%|px)?\z)"_s);
    static const QRegularExpression numericList(uR"(\A[0-9.eE+,\-\s]+\z)"_s);
    static const QRegularExpression pathData(uR"(\A[0-9.eE+,\-\sMmZzLlHhVvCcSsQqTtAa]+\z)"_s);
    static const QRegularExpression transform(uR"(\A(?:\s*(?:matrix|translate|scale|rotate|skewX|skewY)\s*\([0-9.eE+,\-\s]+\)\s*,?)+\s*\z)"_s);
    static const QRegularExpression resultName(uR"(\A[A-Za-z_][A-Za-z0-9_.-]{0,63}\z)"_s);
    const bool fe = element.startsWith(u"fe");
    const bool drawable = isShape(element) || element == u"g";
    if(value.isEmpty()) return false;
    // References: only url(#id) in the attribute that owns that kind of target.
    if(name == u"filter" || name == u"mask" || name == u"clip-path") {
        const auto match = ref.match(value);
        if(!drawable || !match.hasMatch()) return false;
        (name == u"filter" ? refs.filter : name == u"mask" ? refs.mask : refs.clip).insert(match.captured(1));
        return true;
    }
    if(name == u"fill" || name == u"stroke" || name == u"stop-color" || name == u"flood-color") {
        if(name == u"flood-color" && element != u"feFlood") return false;
        if(name == u"stop-color" && element != u"stop") return false;
        const auto match = ref.match(value);
        if(name != u"stop-color" && name != u"flood-color" && match.hasMatch()) {
            refs.gradient.insert(match.captured(1));
            return true;
        }
        return value == u"none" || QColor::isValidColorName(value);
    }
    if(name == u"style") return false; // handled by cleanStyle() before getting here
    // Primitive-only attributes.
    if(name == u"in" || name == u"in2" || name == u"result") return fe && resultName.match(value).hasMatch();
    if(name == u"stdDeviation") return element == u"feGaussianBlur" && numberInRange(value, 0, kMaxStdDeviation);
    if(name == u"dx" || name == u"dy") return element == u"feOffset" && numberInRange(value, -32768, 32768);
    if(name == u"operator") {
        static const QStringList compositeOps{u"over"_s, u"in"_s, u"out"_s, u"atop"_s, u"xor"_s, u"arithmetic"_s};
        return element == u"feComposite" && compositeOps.contains(value);
    }
    if(name == u"k1" || name == u"k2" || name == u"k3" || name == u"k4")
        return element == u"feComposite" && numberInRange(value, -64, 64);
    if(name == u"values") {
        if(element != u"feColorMatrix" || !numericList.match(value).hasMatch() || !boundedNumbers(value)) return false;
        return value.split(QRegularExpression(uR"([\s,]+)"_s), Qt::SkipEmptyParts).size() <= kMaxListNumbers;
    }
    if(name == u"type" || name == u"mode") {
        if(name == u"type" && element != u"feColorMatrix") return false;
        if(name == u"mode" && element != u"feBlend") return false;
        return keywords.value(name).contains(value);
    }
    if(opacities.contains(name)) {
        if(name == u"flood-opacity" && element != u"feFlood") return false;
        return numberInRange(value, 0, 1);
    }
    if(name == u"filterUnits" || name == u"primitiveUnits") return element == u"filter" && keywords.value(name).contains(value);
    if(name == u"maskUnits" || name == u"maskContentUnits") return element == u"mask" && keywords.value(name).contains(value);
    if(name == u"clipPathUnits") return element == u"clipPath" && keywords.value(name).contains(value);
    if(name == u"color-interpolation-filters") return (element == u"filter" || fe) && keywords.value(name).contains(value);
    const QRegularExpression* format = nullptr;
    if(geometry.contains(name)) format = &length;
    else if(name == u"viewBox" || name == u"points") format = &numericList;
    else if(name == u"d") format = &pathData;
    else if(name == u"transform" || name == u"gradientTransform") format = &transform;
    return format ? format->match(value).hasMatch() && boundedNumbers(value) : keywords.value(name).contains(value);
}

struct Reject {
    QString* reason;
    QByteArray operator()(const QString& why) const {
        if(reason) *reason = why;
        return {};
    }
};

// Reserializes only what passed the allowlist. On failure returns empty and sets *reason (pt-BR).
QByteArray passiveSvg(const QByteArray& source, QString* reasonOut = nullptr) {
    const Reject fail{reasonOut};
    if(source.isEmpty()) return fail(u"arquivo vazio ou ilegível"_s);
    static const QRegularExpression id(uR"(\A[A-Za-z_][A-Za-z0-9_./-]{0,63}\z)"_s);
    const auto svgNs = u"http://www.w3.org/2000/svg"_s;
    QXmlStreamReader reader(source);
    QByteArray safe;
    QXmlStreamWriter writer(&safe);
    struct Frame { QString name, id; int elements = 0; Refs refs; };
    QList<Frame> stack;
    QHash<QString, Kind> kinds;                  // id -> kind
    QHash<QString, QStringList> edges;           // container id -> reference SITES (duplicates kept: cost multiplies)
    QHash<QString, int> weight;                  // container id -> own element count
    QSet<QString> filterResults;
    Refs allRefs;                                // every site, for id/type checks
    QStringList rootSites;                       // document-level mask/clip/filter use sites
    int rootElements = 0, elements = 0, primitives = 0, refSites = 0;
    QHash<Kind, int> perKind;
    struct ClipInfo { int children = 0; bool simpleRect = false; double x = 0, y = 0, w = 0, h = 0; bool transformed = false; };
    QHash<QString, ClipInfo> clips;
    QRectF viewBox;
    while(!reader.atEnd()) {
        switch(reader.readNext()) {
        case QXmlStreamReader::StartElement: {
            if(reader.namespaceUri() != svgNs) return fail(u"elemento fora do namespace SVG"_s);
            if(++elements > kMaxElements) return fail(u"elementos demais"_s);
            if(stack.size() >= kMaxDepth) return fail(u"aninhamento profundo demais"_s);
            const QString element = reader.name().toString();
            // Measured with rsvg-convert as reference: QtSvg 6.8.3 drops feMorphology and the art diverges badly.
            if(element == u"feMorphology" || element == u"feImage" || element == u"feTurbulence" || element == u"feDisplacementMap"
               || element == u"feConvolveMatrix" || element == u"feTile" || element == u"feComponentTransfer" || element == u"feDiffuseLighting"
               || element == u"feSpecularLighting" || element == u"feDropShadow")
                return fail(u"primitiva <"_s + element + u"> não é renderizada de forma equivalente pelo Qt 6.8.3 (ou é insegura): arte recusada"_s);
            if(stack.isEmpty()) {
                if(elements != 1 || element != u"svg") return fail(u"raiz não é <svg>"_s);
            } else if(!allowedChild(stack.last().name, element))
                return fail(u"elemento não permitido: <"_s + element + u'>');
            const Kind kind = kindOf(element);
            Frame frame{element, {}, 0, {}};
            writer.writeStartElement(element);
            if(elements == 1) writer.writeDefaultNamespace(svgNs);
            QString containerId; // enclosing mask/clipPath id (or empty for the document)
            for(int i = stack.size() - 1; i >= 0; --i)
                if(const Kind k = kinds.value(stack[i].id, Kind::None); !stack[i].id.isEmpty() && (k == Kind::Mask || k == Kind::Clip)) {
                    containerId = stack[i].id;
                    break;
                }
            Refs refs;
            bool transformed = false;
            QHash<QString, QString> attrs;
            for(const auto& attribute : reader.attributes()) {
                if(!attribute.namespaceUri().isEmpty()) return fail(u"atributo com namespace (xlink/xml) não permitido"_s);
                const QString name = attribute.name().toString();
                const QString value = attribute.value().toString().trimmed();
                if(attrs.contains(name)) return fail(u"atributo repetido"_s);
                attrs.insert(name, value);
                if(name == u"id") {
                    if(!id.match(value).hasMatch()) return fail(u"id inválido"_s);
                    if(kind == Kind::None) continue; // Only referenceable kinds keep an id.
                    if(kinds.contains(value)) return fail(u"id duplicado"_s);
                    if(++perKind[kind] > kMaxPerKind) return fail(u"definições demais"_s);
                    kinds.insert(value, kind);
                    frame.id = value;
                } else if(name == u"style") {
                    QString clean;
                    if(!cleanStyle(value, clean)) return fail(u"style com declaração fora da allowlist (url/@import/CSS)"_s);
                    writer.writeAttribute(name, clean);
                    continue;
                } else if(!allowedAttribute(element, name, value, refs)) {
                    return fail(u"atributo/valor não permitido: "_s + element + u'@' + name);
                }
                if(name == u"transform") transformed = true;
                writer.writeAttribute(name, value);
            }
            // viewBox of the root, needed to prove clipPaths redundant.
            if(stack.isEmpty()) {
                QStringList v = attrs.value(u"viewBox"_s).split(QRegularExpression(uR"([\s,]+)"_s), Qt::SkipEmptyParts);
                if(v.size() != 4) return fail(u"viewBox ausente ou inválido"_s);
                viewBox = QRectF(v[0].toDouble(), v[1].toDouble(), v[2].toDouble(), v[3].toDouble());
                if(viewBox.width() <= 0 || viewBox.height() <= 0) return fail(u"viewBox vazio"_s);
            }
            // Filter primitives: `in`/`in2` must name SourceGraphic/SourceAlpha or an earlier result of the same filter.
            if(element == u"filter") filterResults.clear(), primitives = 0;
            if(isPrimitive(element)) {
                if(++primitives > kMaxPrimitivesPerFilter) return fail(u"primitivas de filtro demais"_s);
                for(const char* key : {"in", "in2"}) {
                    const QString v = attrs.value(QString::fromLatin1(key));
                    if(!v.isEmpty() && v != u"SourceGraphic" && v != u"SourceAlpha" && !filterResults.contains(v))
                        return fail(u"filtro referencia entrada inexistente (BackgroundImage/FillPaint/futuro)"_s);
                }
                if(element == u"feComposite" && attrs.value(u"operator"_s) != u"arithmetic"_s
                   && (attrs.contains(u"k1"_s) || attrs.contains(u"k2"_s) || attrs.contains(u"k3"_s) || attrs.contains(u"k4"_s)))
                    return fail(u"k1..k4 só com operator=arithmetic"_s);
                if(attrs.contains(u"result"_s)) filterResults.insert(attrs.value(u"result"_s));
            }
            if(element == u"feMergeNode") {
                const QString v = attrs.value(u"in"_s);
                if(v != u"SourceGraphic" && v != u"SourceAlpha" && !filterResults.contains(v)) return fail(u"feMergeNode com entrada inexistente"_s);
            }
            // Clip proof bookkeeping.
            if(element == u"clipPath" || (!stack.isEmpty() && kinds.value(stack.last().id, Kind::None) == Kind::Clip)) {
                if(element == u"clipPath") clips[frame.id] = {};
                else {
                    ClipInfo& c = clips[stack.last().id];
                    ++c.children;
                    c.transformed |= transformed;
                    if(element == u"rect" && c.children == 1) {
                        c.simpleRect = true;
                        c.x = attrs.value(u"x"_s, u"0"_s).toDouble();
                        c.y = attrs.value(u"y"_s, u"0"_s).toDouble();
                        c.w = attrs.value(u"width"_s).toDouble();
                        c.h = attrs.value(u"height"_s).toDouble();
                        if(attrs.value(u"x"_s).endsWith(u'%') || attrs.value(u"width"_s).endsWith(u'%')) c.simpleRect = false;
                    }
                }
            }
            refSites += refs.gradient.size() + refs.filter.size() + refs.mask.size() + refs.clip.size();
            if(refSites > kMaxRefSites) return fail(u"referências demais"_s);
            frame.refs = refs;
            // Edges: where do these references live? Inside a mask/clip container, or in the document.
            allRefs.gradient += refs.gradient, allRefs.filter += refs.filter, allRefs.mask += refs.mask, allRefs.clip += refs.clip;
            const QStringList sites = QStringList(refs.gradient.values()) + refs.filter.values() + refs.mask.values() + refs.clip.values();
            if(containerId.isEmpty() && !(kind == Kind::Mask || kind == Kind::Clip)) {
                rootSites += QStringList(refs.filter.values()) + refs.mask.values() + refs.clip.values();
                if(!(element == u"svg" || element == u"defs" || kind != Kind::None || element.startsWith(u"fe") || element == u"stop")) ++rootElements;
            } else {
                const QString owner = (kind == Kind::Mask || kind == Kind::Clip) ? frame.id : containerId;
                edges[owner] += sites;
                weight[owner] += 1;
            }
            // Type-check each reference now; targets may be declared later so defer to the end (below).
            stack.append(frame);
            break;
        }
        case QXmlStreamReader::EndElement:
            writer.writeEndElement();
            stack.removeLast();
            break;
        case QXmlStreamReader::DTD:
        case QXmlStreamReader::ProcessingInstruction:
        case QXmlStreamReader::EntityReference:
            return fail(u"DTD/entidade/instrução de processamento"_s);
        case QXmlStreamReader::Characters:
            if(!reader.isWhitespace()) return fail(u"texto dentro do SVG"_s);
            break;
        default:
            break;
        }
    }
    if(reader.hasError() || elements == 0) return fail(u"XML malformado"_s);
    // Every reference points at a declared id of the matching kind (fill->gradient, filter->filter, mask->mask, clip-path->clipPath).
    struct Check { const QSet<QString>* ids; Kind kind; };
    for(const Check& c : {Check{&allRefs.gradient, Kind::Gradient}, Check{&allRefs.filter, Kind::Filter},
                          Check{&allRefs.mask, Kind::Mask}, Check{&allRefs.clip, Kind::Clip}})
        for(const auto& r : *c.ids) if(kinds.value(r, Kind::None) != c.kind) return fail(u"referência a id inexistente ou de tipo errado: #"_s + r);
    // Cycles and exponential expansion: cost(c) = own elements + sum(cost(target)); a cycle or a huge cost rejects the art.
    QHash<QString, int> state; // 0 = new, 1 = visiting, 2 = done
    QHash<QString, qint64> cost;
    std::function<bool(const QString&)> visit = [&](const QString& node) -> bool {
        if(state.value(node) == 2) return true;
        if(state.value(node) == 1) return false; // cycle
        state[node] = 1;
        qint64 total = weight.value(node, 1);
        for(const auto& target : edges.value(node)) {
            if(!visit(target)) return false;
            total += cost.value(target, 1);
            if(total > kMaxCost) { cost[node] = total; state[node] = 2; return true; }
        }
        cost[node] = total;
        state[node] = 2;
        return true;
    };
    for(auto it = edges.cbegin(); it != edges.cend(); ++it)
        if(!visit(it.key())) return fail(u"ciclo de referências (mask/clipPath)"_s);
    qint64 render = rootElements;
    for(const auto& target : rootSites) {
        if(!visit(target)) return fail(u"ciclo de referências"_s);
        render += cost.value(target, 1);
    }
    for(auto it = cost.cbegin(); it != cost.cend(); ++it) if(it.value() > kMaxCost) return fail(u"expansão de referências excessiva"_s);
    if(render > kMaxCost) return fail(u"expansão de referências excessiva"_s);
    // Qt 6.8.3 QtSvg ignores clip-path (measured against rsvg): only provably redundant clips are accepted.
    for(auto it = clips.cbegin(); it != clips.cend(); ++it) {
        const ClipInfo& c = it.value();
        const bool covers = c.simpleRect && c.children == 1 && !c.transformed && c.x <= viewBox.left() + 1e-6
            && c.y <= viewBox.top() + 1e-6 && c.x + c.w >= viewBox.right() - 1e-3 && c.y + c.h >= viewBox.bottom() - 1e-3;
        if(!covers) return fail(u"Qt 6.8.3 ignora clip-path e este recorte não é redundante: arte degradaria"_s);
    }
    return safe;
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
        QString why;
        const auto svg = passiveSvg(readSvg(pack, stem + ".svg"), &why);
        if(svg.isEmpty() && !why.isEmpty() && why != u"arquivo vazio ou ilegível"_s)
            qInfo().noquote() << "Folder11 pessoal:" << QString::fromLatin1(stem) + u".svg recusado:"_s << why;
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

Theme& currentTheme() {
    // Read once per launch; switching schemes cannot reopen or reinterpret user SVGs. Only an explicit reload()
    // (the Folder11 install/remove buttons) re-reads the pack.
    static Theme theme = loadTheme();
    return theme;
}

std::vector<Theme>& retiredThemes() {
    // A replaced theme's PNG directory stays on disk until exit: QIcons created from it may still be alive in views.
    static std::vector<Theme> retired;
    return retired;
}

const Theme& personalTheme() {
    return currentTheme();
}
}

void reload() {
    Theme fresh = loadTheme();
    Theme& current = currentTheme();
    if(current.root) retiredThemes().push_back(std::move(current));
    current = std::move(fresh);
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

QByteArray validatedSvg(const QByteArray& source, QString* reason) {
    return passiveSvg(source, reason);
}
}
