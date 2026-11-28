// SPDX-License-Identifier: GPL-2.0-or-later
// Stand-in for <LayerShellQt/window.h>: the part of the LayerShellQt API that pcmanfm/desktopwindow.cpp calls (see shell.h).
#pragma once
#include <QFlags>
#include <QObject>
#include <QString>

class QScreen;
class QWindow;

namespace LayerShellQt {
class Window : public QObject {
public:
    enum Anchor { AnchorNone = 0, AnchorTop = 1, AnchorBottom = 2, AnchorLeft = 4, AnchorRight = 8 };
    Q_DECLARE_FLAGS(Anchors, Anchor)
    enum KeyboardInteractivity { KeyboardInteractivityNone = 0, KeyboardInteractivityExclusive, KeyboardInteractivityOnDemand };
    enum class Layer { LayerBackground = 0, LayerBottom, LayerTop, LayerOverlay };
    static Window* get(QWindow* window);
    void setLayer(Layer layer);
    void setAnchors(Anchors anchors);
    void setKeyboardInteractivity(KeyboardInteractivity interactivity);
    void setExclusiveZone(int zone);
    void setScope(const QString& scope);
    void setWantsToBeOnActiveScreen(bool wantsToBeOnActiveScreen);
    void setScreen(QScreen* screen);
};
Q_DECLARE_OPERATORS_FOR_FLAGS(Window::Anchors)
}  // namespace LayerShellQt
