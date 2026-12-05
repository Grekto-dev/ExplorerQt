// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerneterrors.h"

#include <libfm-qt6/mountoperation.h>

#include "explorerdialogchrome.h"
#include "explorersafetext.h"

#include <QAbstractButton>
#include <QCoreApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QIconEngine>
#include <QTimer>
#include <QPixmap>
#include <gio/gio.h>

namespace PCManFM {
namespace ExplorerNetErrors {

namespace {
using Spec = ExplorerMessageBoxSpec;

struct Verdict {
    Kind kind = Kind::Generic;
    const char* windowsCode = nullptr;   // "0x80070043" / "0x80070035" for the network box
};

constexpr const char* kNameNotFound = "0x80070043";    // ERROR_BAD_NET_NAME: measured for \\servidor-inexistente\x (M-D)
constexpr const char* kPathNotFound = "0x80070035";    // ERROR_BAD_NETPATH: the code of "O caminho da rede não foi encontrado." (text measured, code inferred)

Verdict classify(const Input& in) {
    const bool remote = isRemoteScheme(in.scheme);
    const bool navigate = in.operation == Operation::Navigate;
    if(in.domain == Domain::Resolver) {
        switch(in.code) {
        case G_RESOLVER_ERROR_NOT_FOUND: return {Kind::NetworkError, kNameNotFound};
        case G_RESOLVER_ERROR_TEMPORARY_FAILURE: return {Kind::NetworkError, kPathNotFound};
        default: return {Kind::Generic, nullptr};
        }
    }
    if(in.domain != Domain::Gio) return {Kind::Generic, nullptr};
    switch(in.code) {
    case G_IO_ERROR_CANCELLED:
    case G_IO_ERROR_FAILED_HANDLED:
        return {Kind::None, nullptr};
    case G_IO_ERROR_PERMISSION_DENIED:
        return {navigate ? Kind::NoPermission : Kind::Generic, nullptr};
    case G_IO_ERROR_NOT_FOUND:
        if(remote) return {Kind::NetworkError, kNameNotFound};
        return {navigate ? Kind::PathNotFound : Kind::Unavailable, nullptr};
    case G_IO_ERROR_NOT_DIRECTORY:
    case G_IO_ERROR_INVALID_FILENAME:
    case G_IO_ERROR_FILENAME_TOO_LONG:
    case G_IO_ERROR_INVALID_ARGUMENT:
        if(remote) return {Kind::NetworkError, kNameNotFound};
        return {navigate ? Kind::PathNotFound : Kind::Generic, nullptr};
    case G_IO_ERROR_HOST_NOT_FOUND:
        return {Kind::NetworkError, kNameNotFound};
    case G_IO_ERROR_TIMED_OUT:
    case G_IO_ERROR_HOST_UNREACHABLE:
    case G_IO_ERROR_NETWORK_UNREACHABLE:
    case G_IO_ERROR_CONNECTION_REFUSED:
    case G_IO_ERROR_NOT_CONNECTED:
    case G_IO_ERROR_BROKEN_PIPE:
    case G_IO_ERROR_PROXY_FAILED:
    case G_IO_ERROR_PROXY_AUTH_FAILED:
    case G_IO_ERROR_PROXY_NEED_AUTH:
    case G_IO_ERROR_PROXY_NOT_ALLOWED:
        return {Kind::NetworkError, kPathNotFound};
    case G_IO_ERROR_NOT_MOUNTED:
        return remote ? Verdict{Kind::NetworkError, kPathNotFound} : Verdict{Kind::Unavailable, nullptr};
    case G_IO_ERROR_BUSY:
        return {in.operation == Operation::Eject ? Kind::DeviceInUse : Kind::FolderInUse, nullptr};
    case G_IO_ERROR_FAILED:
        if(remote) return {Kind::NetworkError, kPathNotFound};
        return {Kind::Generic, nullptr};
    default:
        return {Kind::Generic, nullptr};
    }
}

QString shownName(const Input& in) {
    if(!in.typedText.isEmpty()) return in.typedText;   // Windows echoes what was typed
    return in.location.isEmpty() ? in.name : in.location;
}

QString baseTitle() { return QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Gerenciador de Arquivos"); }
}  // namespace

bool isRemoteScheme(const QString& scheme) {
    static const QStringList remote = {QStringLiteral("smb"), QStringLiteral("cifs"), QStringLiteral("sftp"), QStringLiteral("ssh"), QStringLiteral("ftp"),
                                       QStringLiteral("ftps"), QStringLiteral("dav"), QStringLiteral("davs"), QStringLiteral("http"), QStringLiteral("https"),
                                       QStringLiteral("nfs"), QStringLiteral("afp"), QStringLiteral("network")};
    return remote.contains(scheme.toLower());
}

Domain domainOf(quint32 quark) {
    if(quark == G_IO_ERROR) return Domain::Gio;
    if(quark == G_RESOLVER_ERROR) return Domain::Resolver;
    return Domain::Other;
}

QString kindName(Kind kind) {
    switch(kind) {
    case Kind::None: return QStringLiteral("None");
    case Kind::PathNotFound: return QStringLiteral("PathNotFound");
    case Kind::NoPermission: return QStringLiteral("NoPermission");
    case Kind::NetworkError: return QStringLiteral("NetworkError");
    case Kind::FolderInUse: return QStringLiteral("FolderInUse");
    case Kind::DeviceInUse: return QStringLiteral("DeviceInUse");
    case Kind::Unavailable: return QStringLiteral("Unavailable");
    case Kind::Generic: return QStringLiteral("Generic");
    }
    return QString();
}

BoxSpec boxFor(const Input& raw) {
    // What the user typed and the names the servers give are attacker-controlled text: bidi / control characters are neutralised (the box shows
    // them as plain text, see present()).
    Input in = raw;
    in.typedText = ExplorerSafeText::safeName(in.typedText);
    in.location = ExplorerSafeText::safeName(in.location);
    in.name = ExplorerSafeText::safeName(in.name);
    in.message = ExplorerSafeText::safeName(in.message);
    const Verdict v = classify(in);
    BoxSpec b;
    b.kind = v.kind;
    if(v.kind == Kind::None) return b;
    const QString shown = shownName(in);
    // Windows' "OK" (one button, default and Esc).
    auto okButton = [] { return ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "OK"), ButtonSpec::Action::Dismiss, true, true, false}; };
    switch(v.kind) {
    case Kind::PathNotFound:
        // MEASURED (M-D): title, text, one OK, Esc closes; the texts is the echo of what was typed, straight quotes.
        b.failsNavigation = true;
        b.severity = Spec::Severity::Critical;
        b.title = baseTitle();
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "O sistema não pode localizar '%1'. Verifique a ortografia e tente novamente.").arg(shown);
        b.maxTextWidth = 600;   // Windows keeps it on ONE line (527 px frame); Selawik is ~8 % wider than Segoe UI, so the column is wider than the profile's 480
        b.buttons = {okButton()};
        // Not measured: GIO codes other than NOT_FOUND that stand for "that is not a folder I can open" (not a directory, invalid name) reuse it.
        b.inferred = in.code != G_IO_ERROR_NOT_FOUND && in.code != G_IO_ERROR_INVALID_FILENAME && in.code != G_IO_ERROR_INVALID_ARGUMENT;
        break;
    case Kind::NoPermission:
        // MEASURED (w11-ref/1-pasta-sem-acesso): title = the folder's name, TaskDialog instruction + text, Continue (default, shield) / Cancel.
        b.failsNavigation = true;
        b.severity = Spec::Severity::Warning;
        b.instruction = true;
        b.title = in.name.isEmpty() ? shown : in.name;
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "No momento, você não tem permissão para acessar esta pasta.");
        b.informative = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Clique em Continuar para obter acesso permanente a esta pasta.");
        b.buttons = {ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Continuar"), ButtonSpec::Action::Dismiss, true, false, true},
                     ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Cancelar"), ButtonSpec::Action::Dismiss, false, true, false}};
        b.minButtonWidth = 87;
        b.maxTextWidth = 280;   // the 352 px frame: the instruction wraps after "permissão" and the text after "permanente a" (measured)
        break;
    case Kind::NetworkError:
        // MEASURED (M-D): "Erro de rede", instruction, text, "Código de erro: 0x80070043 / O nome da rede não foi encontrado.", Diagnosticar / Cancel.
        b.failsNavigation = true;
        b.instruction = true;
        b.title = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Erro de rede");
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "O sistema não pode acessar %1").arg(shown);
        b.informative = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Verifique a ortografia do nome. Caso contrário, pode ocorrer um problema na rede. Para tentar identificar e resolver problemas de rede, clique em Diagnosticar.");
        b.windowsCode = QString::fromLatin1(v.windowsCode);
        b.detailsCollapsed = true;
        b.details = {QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Código de erro: %1").arg(b.windowsCode),
                     qstrcmp(v.windowsCode, kNameNotFound) == 0 ? QCoreApplication::translate("PCManFM::ExplorerNetErrors", "O nome da rede não foi encontrado.") : QCoreApplication::translate("PCManFM::ExplorerNetErrors", "O caminho da rede não foi encontrado.")};
        b.buttons = {ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Diagnosticar"), ButtonSpec::Action::Dismiss, true, false, false},
                     ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Cancelar"), ButtonSpec::Action::Dismiss, false, true, false}};
        b.minButtonWidth = 80;
        // The 0x80070043 pairing is measured (unknown host); the code of the other network failures is inferred (the text is the measured one of
        // "Restaurando Conexões de Rede").
        b.inferred = qstrcmp(v.windowsCode, kNameNotFound) != 0 || in.code != G_IO_ERROR_HOST_NOT_FOUND;
        break;
    case Kind::FolderInUse:
        // Text MEASURED (M-C, "Pasta em Uso" when renaming); applying it to opening a folder is inferred.
        b.failsNavigation = true;
        b.inferred = true;
        b.profile = Spec::Profile::Confirm;
        b.appearance = Spec::Appearance::FollowApp;
        b.severity = Spec::Severity::Warning;
        b.title = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Pasta em Uso");
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "A ação não pode ser concluída porque o arquivo ou a pasta está aberto em outro programa.");
        b.informative = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Feche o arquivo ou a pasta e tente novamente.");
        b.details = {in.name.isEmpty() ? shown : in.name};
        b.buttons = {ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Tentar novamente"), ButtonSpec::Action::Retry, true, false, false},
                     ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Cancelar"), ButtonSpec::Action::Dismiss, false, true, false}};
        b.minButtonWidth = 105;
        break;
    case Kind::DeviceInUse:
        // FROM MEMORY (inventory, msg-mount-error-fm): not measured (the only optical drive of the VM is the system media).
        b.inferred = true;
        b.profile = Spec::Profile::Confirm;
        b.appearance = Spec::Appearance::FollowApp;
        b.severity = Spec::Severity::Warning;
        b.title = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Problema ao Ejetar Dispositivo de Armazenamento em Massa USB");
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Este dispositivo está em uso no momento. Feche todos os programas ou janelas que possam estar usando o dispositivo e tente novamente.");
        b.buttons = {ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Tentar novamente"), ButtonSpec::Action::Retry, true, false, false},
                     ButtonSpec{QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Cancelar"), ButtonSpec::Action::Dismiss, false, true, false}};
        b.minButtonWidth = 105;
        break;
    case Kind::Unavailable:
        // The classic Windows "Local não disponível" for a drive that is not ready; wording INFERRED (the measured box is the permission one).
        b.failsNavigation = true;
        b.inferred = true;
        b.severity = Spec::Severity::Critical;
        b.title = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Local não disponível");
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "%1 não está acessível.").arg(shown);
        b.buttons = {okButton()};
        break;
    case Kind::Generic:
    default:
        // No measured equivalent: the Windows wording "O Windows não pode acessar" with GIO's own words as the detail.
        b.inferred = true;
        b.severity = Spec::Severity::Critical;
        b.title = baseTitle();
        b.text = QCoreApplication::translate("PCManFM::ExplorerNetErrors", "O sistema não pode acessar '%1'.").arg(shown);
        b.informative = in.message;
        b.buttons = {okButton()};
        break;
    }
    if(b.kind == Kind::NetworkError || b.kind == Kind::NoPermission) {
        b.profile = Spec::Profile::Shell;
        b.appearance = Spec::Appearance::Light;
    }
    if(in.operation != Operation::Navigate) b.failsNavigation = false;   // a failed mount / eject rolls no tab back
    b.key = kindName(b.kind) + QLatin1Char('\n') + b.title + QLatin1Char('\n') + b.text;
    return b;
}

// ---- the shield -------------------------------------------------------------------------------------------------------------------
namespace {
class ShieldEngine final : public QIconEngine {
public:
    QIconEngine* clone() const override { return new ShieldEngine; }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        // Measured (02b-dblclick-dialog.png, 16 x 14 px): top-left blue #1fa3e5, top-right yellow #ffd400, bottom-left yellow #ffcc00,
        // bottom-right blue #0f8ddc; the outline is the shield: flat top, straight sides, a point at the bottom.
        const qreal w = rect.width(), h = rect.height();
        const QPointF o(rect.x(), rect.y());
        auto pt = [&](qreal x, qreal y) { return o + QPointF(x * w / 16.0, y * h / 16.0); };
        QPainterPath shield;
        shield.moveTo(pt(8, 0.6));
        shield.cubicTo(pt(6, 1.8), pt(3.8, 2.4), pt(1.6, 2.4));
        shield.lineTo(pt(1.6, 8));
        shield.cubicTo(pt(1.6, 11.6), pt(4.6, 14), pt(8, 15.4));
        shield.cubicTo(pt(11.4, 14), pt(14.4, 11.6), pt(14.4, 8));
        shield.lineTo(pt(14.4, 2.4));
        shield.cubicTo(pt(12.2, 2.4), pt(10, 1.8), pt(8, 0.6));
        shield.closeSubpath();
        p->setClipPath(shield);
        const bool dim = mode == QIcon::Disabled;
        const QColor blueA(0x1f, 0xa3, 0xe5), blueB(0x0f, 0x8d, 0xdc), yellowA(0xff, 0xd4, 0x00), yellowB(0xff, 0xcc, 0x00);
        auto tone = [&](QColor c) { if(dim) { const int g = qGray(c.rgb()); c = QColor(g, g, g); } return c; };
        const QPointF mid = pt(8, 8);
        p->fillRect(QRectF(o, mid), tone(blueA));
        p->fillRect(QRectF(QPointF(mid.x(), o.y()), QPointF(o.x() + w, mid.y())), tone(yellowA));
        p->fillRect(QRectF(QPointF(o.x(), mid.y()), QPointF(mid.x(), o.y() + h)), tone(yellowB));
        p->fillRect(QRectF(mid, QPointF(o.x() + w, o.y() + h)), tone(blueB));
        p->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }
};
}  // namespace

QIcon shieldIcon() { return QIcon(new ShieldEngine); }

// ---- the "Ver detalhes" expander ---------------------------------------------------------------------------------------------------------
// The footer's left corner of the measured "Erro de rede" box (M-D): a chevron and "Ver detalhes" / "Ocultar detalhes"; the box opens collapsed
// (520 x 164) and grows to 520 x 229 with "Código de erro: ..." and its description. The engine has no expander, so the box rebuilds itself with
// or without the lines (setDataLines) and this button, a child of the panel, follows the footer.
namespace {
class DetailsToggle final : public QAbstractButton {
public:
    DetailsToggle(const QString& show, const QString& hide, ExplorerMessageBoxPanel* panel) : QAbstractButton(panel), show_(show), hide_(hide), panel_(panel) {
        setObjectName(QStringLiteral("explorerMsgDetailsToggle"));
        setCheckable(true);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::ArrowCursor);
        setAttribute(Qt::WA_Hover);
        setAccessibleName(show);
        sync(false);
        panel->installEventFilter(this);
    }
    void sync(bool expanded) {
        setChecked(expanded);
        setText(expanded ? hide_ : show_);
        const QFontMetrics fm(font());
        setFixedSize(kPad + kChevron + kGap + std::max(fm.horizontalAdvance(show_), fm.horizontalAdvance(hide_)) + kPad, std::max(fm.height() + 8, 22));
        place();
        update();
    }
    void place() {
        const QRect footer = panel_->footerRect();
        move(footer.x() + 4, footer.y() + (footer.height() - height()) / 2 + 1);
        show();
        raise();
    }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == panel_ && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest)) place();
        return QAbstractButton::eventFilter(watched, event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor ink = panel_->chrome()->theme().text;
        const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
        p.setPen(QPen(ink, 1.3));
        const qreal cx = kPad + kChevron / 2.0, cy = height() / 2.0;
        const qreal d = checked_() ? 1.5 : -1.5;   // "v" closed, "^" open
        p.drawPolyline(QPolygonF({QPointF(cx - 4, cy + d), QPointF(cx, cy - d), QPointF(cx + 4, cy + d)}));
        p.setPen(ink);
        p.drawText(QRectF(kPad + kChevron + kGap, 0, width() - kPad - kChevron - kGap, height()), Qt::AlignLeft | Qt::AlignVCenter, text());
        if(hasFocus()) {
            p.setRenderHint(QPainter::Antialiasing, false);
            p.setPen(QPen(panel_->chrome()->theme().msgFocusDots, 1.0 / dpr, Qt::DotLine));
            p.drawRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5));
        }
    }
    void focusInEvent(QFocusEvent* e) override { QAbstractButton::focusInEvent(e); update(); }
    void focusOutEvent(QFocusEvent* e) override { QAbstractButton::focusOutEvent(e); update(); }
private:
    bool checked_() const { return isChecked(); }
    static constexpr int kPad = 8, kChevron = 10, kGap = 8;
    QString show_, hide_;
    ExplorerMessageBoxPanel* panel_;
};
}  // namespace

// ---- widgets ----------------------------------------------------------------------------------------------------------------------
ExplorerMessageBox* createBox(const BoxSpec& s, QWidget* parent, std::function<void()> onRetry) {
    auto* box = new ExplorerMessageBox(parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowModality(Qt::NonModal);   // one per tab, never blocking the window (D-04: never nest an event loop in a job callback)
    box->setProfile(s.profile);
    box->setAppearance(s.appearance);
    box->setSeverity(s.severity);
    box->setTitle(s.title);
    box->setTextFormat(Qt::PlainText);       // names from remote shares are not rich text
    box->setText(s.text);
    box->setInformativeText(s.informative);
    box->setInstruction(s.instruction);
    const bool collapsible = s.detailsCollapsed && !s.details.isEmpty();
    if(!s.details.isEmpty() && !collapsible) box->setDataLines(s.details);
    if(s.minButtonWidth > 0) box->setMinimumButtonWidth(s.minButtonWidth);
    if(s.maxTextWidth > 0) box->setMaxTextWidth(s.maxTextWidth);
    int retryId = -1;
    for(const ButtonSpec& b : s.buttons) {
        const int id = box->addButton(b.text, b.isEscape ? ExplorerMessageBox::Role::Reject : ExplorerMessageBox::Role::Accept);
        if(b.isDefault) box->setDefaultButton(id);
        if(b.isEscape) box->setEscapeButton(id);
        if(b.shield) box->setButtonIcon(id, shieldIcon());
        if(b.action == ButtonSpec::Action::Retry) retryId = id;
    }
    if(collapsible) {
        box->ensureBuilt();
        auto* toggle = new DetailsToggle(QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Ver detalhes"), QCoreApplication::translate("PCManFM::ExplorerNetErrors", "Ocultar detalhes"), box->panel());
        QObject::connect(toggle, &QAbstractButton::clicked, box, [box, toggle, lines = s.details](bool open) {
            box->setDataLines(open ? lines : QStringList());
            box->ensureBuilt();
            toggle->sync(open);
        });
    }
    if(retryId >= 0 && onRetry)
        QObject::connect(box, &QDialog::finished, box, [retryId, onRetry](int result) { if(result == retryId) QTimer::singleShot(0, onRetry); });
    return box;
}

Presenter::Presenter(QWidget* owner) : QObject(owner), owner_(owner) {}

void Presenter::closeBox() {
    if(box_) { box_->close(); box_->deleteLater(); }   // close() answers the Esc button; no Retry action is attached to it
    box_.clear();
    key_.clear();
}

BoxSpec Presenter::report(const Input& input, std::function<void()> onRetry) {
    const BoxSpec spec = boxFor(input);
    if(spec.kind == Kind::None || !owner_) return spec;
    if(box_ && box_->isVisible() && key_ == spec.key) return spec;   // the same error again: nothing new to say
    closeBox();
    box_ = createBox(spec, owner_, std::move(onRetry));
    key_ = spec.key;
    ++shown_;
    box_->show();
    return spec;
}

void reportOperation(Fm::MountOperation* op, Presenter* presenter, Operation operation, const QString& name) {
    QObject::connect(op, &Fm::MountOperation::finished, presenter, [presenter, operation, name](GError* error) {
        if(!error) return;
        Input in;
        in.operation = operation;
        in.domain = domainOf(error->domain);
        in.code = error->code;
        in.name = name;
        in.message = QString::fromUtf8(error->message);
        presenter->report(in);
    });
}

}  // namespace ExplorerNetErrors
}  // namespace PCManFM
