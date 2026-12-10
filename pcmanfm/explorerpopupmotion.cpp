// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerpopupmotion.h"
#include <QApplication>
#include <QEasingCurve>
#include <QEvent>
#include <QGuiApplication>
#include <QHash>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QScreen>
#include <QVariantAnimation>
#include <QWidget>
#include <qpa/qplatformnativeinterface.h>
#include <xcb/xcb.h>
#undef signals   // gio.h names a struct member "signals"
#include <gio/gio.h>

namespace PCManFM {
namespace ExplorerPopupMotion {
namespace {

namespace P = ExplorerAnimationPolicy;
constexpr const char* kKindProperty = "explorerPopupKind";
constexpr const char* kCompanionProperty = "explorerPopupCompanion";   // a window that fades with the popup (the menu's shadow)

// GSettings enable-animations, read once and then followed by the "changed" signal (no polling). Schemas that do not exist are skipped
// (g_settings_new on a missing schema aborts the process).
struct SystemSwitch {
    GSettings* settings[2] = {nullptr, nullptr};
    bool value[2] = {true, true};
    bool ready = false;
    bool enabled() const { return value[0] && value[1]; }
};
SystemSwitch& systemSwitch() { static SystemSwitch s; return s; }

void onSettingChanged(GSettings* settings, gchar*, gpointer index) {
    systemSwitch().value[GPOINTER_TO_INT(index)] = g_settings_get_boolean(settings, "enable-animations");
}

bool systemAnimations() {
    SystemSwitch& s = systemSwitch();
    if(!s.ready) {
        s.ready = true;
        static const char* const schemas[2] = {"org.cinnamon.desktop.interface", "org.gnome.desktop.interface"};
        GSettingsSchemaSource* source = g_settings_schema_source_get_default();
        for(int i = 0; i < 2 && source; ++i) {
            GSettingsSchema* schema = g_settings_schema_source_lookup(source, schemas[i], TRUE);
            if(!schema) continue;
            const bool hasKey = g_settings_schema_has_key(schema, "enable-animations");
            g_settings_schema_unref(schema);
            if(!hasKey) continue;
            s.settings[i] = g_settings_new(schemas[i]);   // lives as long as the process: it carries the signal
            s.value[i] = g_settings_get_boolean(s.settings[i], "enable-animations");
            g_signal_connect(s.settings[i], "changed::enable-animations", G_CALLBACK(onSettingChanged), GINT_TO_POINTER(i));
        }
    }
    return s.enabled();
}

// Qt's xcb plugin follows the _NET_WM_CM_S<n> selection owner through XFixes events: asking it costs no X round trip.
bool compositorRunning(const QWidget* popup) {
    QPlatformNativeInterface* native = QGuiApplication::platformNativeInterface();
    QScreen* screen = popup && popup->screen() ? popup->screen() : QGuiApplication::primaryScreen();
    return native && screen && native->nativeResourceForScreen(QByteArrayLiteral("compositingenabled"), screen) != nullptr;
}

// Qt's xcb plugin queues the property change and writes it out only when something else flushes the connection (a repaint, the
// event loop going idle): during a fade nothing else happens, so without this the compositor saw 0 and then 1 (measured in Xephyr).
void flushX() {
    if(auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>())
        if(xcb_connection_t* connection = x11->connection()) xcb_flush(connection);
}

void setOpacity(QWidget* popup, double opacity) {
    bool changed = false;
    if(popup->windowOpacity() != opacity) { popup->setWindowOpacity(opacity); changed = true; }
    if(auto* companion = qobject_cast<QWidget*>(popup->property(kCompanionProperty).value<QObject*>()))
        if(companion->windowOpacity() != opacity) { companion->setWindowOpacity(opacity); changed = true; }
    if(changed) flushX();
}

// The picture of a command-bar menu that fades out after the menu itself has closed: the menu hides at once (its action has already run,
// keys and clicks go to the window below), this window only shows the last frame and lets every input event through.
class PopupGhost final : public QWidget {
public:
    PopupGhost(const QPixmap& picture, const QRect& geometry, bool translucent)
        : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint),
          picture_(picture) {
        setObjectName(QStringLiteral("explorerPopupGhost"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TranslucentBackground, translucent);
        setFocusPolicy(Qt::NoFocus);
        setGeometry(geometry);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawPixmap(0, 0, picture_);
    }
private:
    QPixmap picture_;
};

class Engine final : public QObject {
public:
    Engine() : QObject(qApp) {
        // Qt's own menu/tool-tip effects grab the screen and blend on a 1 ms timer; the fades below replace them.
        for(Qt::UIEffect e : {Qt::UI_AnimateMenu, Qt::UI_FadeMenu, Qt::UI_AnimateTooltip, Qt::UI_FadeTooltip}) QApplication::setEffectEnabled(e, false);
    }
    static Engine* instance() {
        static QPointer<Engine> engine;
        if(!engine && qApp) engine = new Engine;
        return engine;
    }

    void attach(QWidget* popup, Kind kind) {
        popup->setProperty(kKindProperty, int(kind));   // also read by the menus that cascade from this one (cascadeKind)
        // A kind that never moves (the context menus) is not watched at all: it costs what a plain QMenu costs.
        if(!P::animates(kind) || popup->property("explorerPopupMotion").toBool()) return;
        popup->setProperty("explorerPopupMotion", true);
        popup->installEventFilter(this);
        if(auto* menu = qobject_cast<QMenu*>(popup)) {
            // aboutToHide comes from QMenu::hideEvent, i.e. only for a live menu (never from ~QWidget after ~QMenu has run).
            QPointer<QMenu> guard(menu);
            connect(menu, &QMenu::aboutToHide, this, [this, guard] { if(guard) fadeOut(guard); });
        }
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Show) {
            // Sent before the native window is mapped: the opacity is on the window before the compositor ever shows it.
            if(auto* w = qobject_cast<QWidget*>(watched); w && w->isWindow()) fadeIn(w);
        } else if(event->type() == QEvent::Hide) {
            stop(watched);
        }
        return false;
    }

private:
    Kind kindOf(const QWidget* popup) const {
        const auto kind = Kind(popup->property(kKindProperty).toInt());
        // The new popup is not on Qt's popup stack yet when its Show arrives: any active popup is the one it cascades from.
        QWidget* active = QApplication::activePopupWidget();
        if(!active || active == popup || !qobject_cast<const QMenu*>(popup)) return kind;
        const QVariant parent = active->property(kKindProperty);   // a popup the app never classified counts as a plain menu
        return P::cascadeKind(parent.isValid() ? Kind(parent.toInt()) : Kind::Menu, kind);
    }

    void stop(QObject* popup) {
        if(QPointer<QVariantAnimation> fade = fades_.take(popup); fade) delete fade.data();
    }

    void fadeIn(QWidget* popup) {
        stop(popup);
        double from = 0.0;
        if(QPointer<QWidget> ghost = ghosts_.take(popup); ghost) {
            from = ghost->windowOpacity();   // re-opened while its exit fade runs: carry on from what is on screen, no flash
            delete ghost.data();
        }
        const P::Motion motion = P::motionFor(kindOf(popup));
        if(motion.openMs <= 0 || !enabled(popup)) {
            setOpacity(popup, 1.0);
            return;
        }
        setOpacity(popup, from);
        auto* fade = new QVariantAnimation(popup);
        fade->setObjectName(QStringLiteral("explorerPopupFade"));
        fade->setStartValue(from);
        fade->setEndValue(1.0);
        fade->setDuration(motion.openMs);
        fade->setEasingCurve(QEasingCurve::OutCubic);   // = ExplorerAnimationPolicy::easeOut
        QWidget* target = popup;
        connect(fade, &QVariantAnimation::valueChanged, popup, [target](const QVariant& v) { setOpacity(target, v.toDouble()); });
        connect(fade, &QAbstractAnimation::finished, popup, [this, target] { setOpacity(target, 1.0); fades_.remove(target); });
        fades_.insert(popup, fade);
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    }

    void fadeOut(QMenu* menu) {
        stop(menu);
        if(Kind(menu->property(kKindProperty).toInt()) != Kind::CommandMenu || kindOf(menu) != Kind::CommandMenu) return;
        const P::Motion motion = P::motionFor(Kind::CommandMenu);
        const double from = menu->windowOpacity();
        if(motion.closeMs <= 0 || from <= 0.0 || !enabled(menu) || menu->size().isEmpty()) return;
        auto* ghost = new PopupGhost(menu->grab(), menu->geometry(), menu->testAttribute(Qt::WA_TranslucentBackground));
        ghost->setWindowOpacity(from);
        auto* fade = new QVariantAnimation(ghost);
        fade->setObjectName(QStringLiteral("explorerPopupFadeOut"));
        fade->setStartValue(from);
        fade->setEndValue(0.0);
        fade->setDuration(int(motion.closeMs * from + 0.5));   // a menu closed half-way through its opening fades out from there
        fade->setEasingCurve(QEasingCurve::OutCubic);
        connect(fade, &QVariantAnimation::valueChanged, ghost, [ghost](const QVariant& v) { ghost->setWindowOpacity(v.toDouble()); flushX(); });
        QObject* key = menu;   // only compared, never dereferenced (the menu may be gone by then)
        connect(fade, &QAbstractAnimation::finished, ghost, [this, ghost, key] {
            if(ghosts_.value(key) == ghost) ghosts_.remove(key);
            ghost->hide();
            ghost->deleteLater();
        });
        ghosts_.insert(menu, ghost);
        ghost->show();
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    }

    QHash<QObject*, QPointer<QVariantAnimation>> fades_;   // at most one entry per visible popup
    QHash<QObject*, QPointer<QWidget>> ghosts_;            // at most one entry per command menu fading out
};

}   // namespace

bool enabled(const QWidget* popup) {
    P::Environment env;
    env.override = qEnvironmentVariable("EXPLORER_ANIMATIONS");
    if(env.override == QLatin1String("0") || env.override == QLatin1String("1")) return P::popupAnimationsEnabled(env);
    env.platform = QGuiApplication::platformName();
    if(env.platform != QLatin1String("xcb")) return false;
    env.compositor = compositorRunning(popup);
    env.systemAnimations = env.compositor && systemAnimations();
    return P::popupAnimationsEnabled(env);
}

void attach(QWidget* popup, Kind kind) {
    if(!popup) return;
    if(Engine* engine = Engine::instance()) engine->attach(popup, kind);
}

}   // namespace ExplorerPopupMotion
}   // namespace PCManFM
