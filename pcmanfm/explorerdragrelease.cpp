// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdragrelease.h"
#include "explorerdragdrop.h"
#include <QAbstractNativeEventFilter>
#include <QDrag>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>
#include <private/qdnd_p.h>              // the running QDrag, whoever started it
#include <private/qhighdpiscaling_p.h>
#include <xcb/xcb.h>
#include <iterator>
#include <memory>

namespace PCManFM {
namespace ExplorerDnd {
namespace {

// pauses before the position is said again; after the last one the guard is silent until the pointer moves (while a release is held, the
// last pause repeats until the deadline)
constexpr int kRepeatMs[] = {2, 5, 10, 20, 40, 80, 160, 320};
constexpr int kRepeats = int(std::size(kRepeatMs));
constexpr int kHeldPauseMs = 40;

class ReleaseGuard final : public QObject, public QAbstractNativeEventFilter {
public:
    explicit ReleaseGuard(QObject* parent, xcb_connection_t* connection) : QObject(parent), c_(connection) {
        status_ = atom("XdndStatus");
        aware_ = atom("XdndAware");
        repeat_.setSingleShot(true);
        deadline_.setSingleShot(true);
        connect(&repeat_, &QTimer::timeout, this, [this] { sayAgain(); });
        connect(&deadline_, &QTimer::timeout, this, [this] { deadlinePassed(); });
    }

    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override {
        if(!active_ || type != "xcb_generic_event_t") return false;
        auto* event = static_cast<xcb_generic_event_t*>(message);
        if((event->response_type & ~0x80) != XCB_CLIENT_MESSAGE) return false;
        auto* m = reinterpret_cast<xcb_client_message_event_t*>(event);
        if(m->type != status_) return false;
        statusTarget_ = m->data.data32[0];   // (0: some programs name no window; Qt takes that as the current one)
        accepted_ = m->data.data32[1] & 1;
        sameAnswer_ = QRect();
        if(!(m->data.data32[1] & 2))   // "do not tell me again while the pointer stays in this rectangle" (native root coordinates)
            sameAnswer_ = QRect(int(m->data.data32[2] >> 16), int(m->data.data32[2] & 0xffff), int(m->data.data32[3] >> 16), int(m->data.data32[3] & 0xffff));
        waiting_ = false;
        if(held_ && !accepted_) ++refusals_;
        // (Qt has not read this answer yet: everything below runs from a timer)
        if(unsent_) repeat_.start(0);
        else if(!accepted_) repeatLater();
        else if(held_) repeat_.start(0);
        else repeat_.stop();
        if(held_ && sinceRelease_.elapsed() >= kRefusedMs && (refusals_ >= 2 || refusalCovers())) deadline_.start(0);
        return false;
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        const QEvent::Type type = event->type();
        if(type == QEvent::Show && watched->isWindowType() && QByteArrayView(watched->metaObject()->className()) == "QShapedPixmapWindow") {
            // Qt shows its drag image just BEFORE it installs its own event filter: one turn later ours is the newer one and sees events first
            QMetaObject::invokeMethod(this, [this] { begin(); }, Qt::QueuedConnection);
            return false;
        }
        if(!active_ || !watched->isWindowType()) return false;
        // The window the drag came from is going away. Its widgets (the QDrag among them) die with it, and a drag still running over them
        // crashes or keeps a process without windows alive: a held release is decided now, a drag with the button still down is cancelled.
        if((type == QEvent::Close || type == QEvent::Hide) && watched == (source_ ? source_.data() : window_.data())) {
            if(held_) finish();
            else { end(); QDrag::cancel(); }
            return false;
        }
        if(type == QEvent::KeyPress || type == QEvent::KeyRelease) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            // Once the button is up the action is settled: a Shift pressed now must not turn a copy into a move (Qt tells the target of
            // every modifier change). Escape still reaches Qt and cancels.
            if(held_) return key != Qt::Key_Escape;
            if(key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta || key == Qt::Key_AltGr) {
                // Qt says the position again with the new action, unless it is still waiting: then it says nothing, and we have to.
                if(waiting_) unsent_ = true;
                else waiting_ = true;
                step_ = 0;
            }
            return false;
        }
        if(type != QEvent::MouseMove && type != QEvent::MouseButtonRelease && type != QEvent::MouseButtonPress) return false;
        if(!saying_ && !QDragManager::self()->object()) { end(); return false; }   // the drag ended some other way (Esc is Qt's own, ...)
        switch(type) {
        case QEvent::MouseMove: {
            auto* move = static_cast<QMouseEvent*>(event);
            if(!saying_) {
                if(held_) return true;   // the drop stays where the button was released
                window_ = static_cast<QWindow*>(watched);
                if(move->globalPosition() != position_) {
                    position_ = move->globalPosition();
                    step_ = 0;
                    rest_.start();
                    if(waiting_) unsent_ = true;   // Qt says nothing while it waits for an answer
                }
            }
            if(!waiting_) { waiting_ = true; unsent_ = false; }
            return false;
        }
        case QEvent::MouseButtonRelease:
            return released(static_cast<QWindow*>(watched), static_cast<QMouseEvent*>(event));
        case QEvent::MouseButtonPress:
            if(held_) finish();   // the user went on: decide now
            return false;
        default:
            return false;
        }
    }

private:
    xcb_atom_t atom(const char* name) const {
        auto* reply = xcb_intern_atom_reply(c_, xcb_intern_atom(c_, 0, uint16_t(qstrlen(name)), name), nullptr);
        const xcb_atom_t a = reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
        free(reply);
        return a;
    }

    void begin() {
        const QDrag* drag = QDragManager::self()->object();
        if(!drag || !drag->mimeData() || !(drag->mimeData()->hasUrls() || drag->mimeData()->hasText())) return;   // (a torn-off tab is not data for others)
        end();
        active_ = true;
        if(const auto* widget = qobject_cast<const QWidget*>(drag->source())) source_ = widget->window()->windowHandle();
        waiting_ = true;   // unknown: Qt has already spoken to the window under the pointer
        rest_.start();
        qApp->installNativeEventFilter(this);
        qApp->installEventFilter(this);   // (again: moves it ahead of Qt's drag filter)
    }

    void end() {
        repeat_.stop();
        deadline_.stop();
        if(active_) qApp->removeNativeEventFilter(this);
        active_ = held_ = accepted_ = waiting_ = unsent_ = false;
        refusals_ = 0;
        statusTarget_ = target_ = XCB_NONE;
        sameAnswer_ = QRect();
        position_ = QPointF(-1e9, -1e9);
        step_ = 0;
        release_.reset();
        receiver_.clear();
        window_.clear();
        source_.clear();
    }

    QPoint nativePosition() const {
        return window_ ? QHighDpi::toNativePixels(position_.toPoint(), window_.data()) : position_.toPoint();
    }

    // the answer we hold is the target's answer for where the pointer is now
    bool answerIsCurrent() const {
        if(!statusFromTarget()) return false;
        return (!waiting_ && !unsent_) || (sameAnswer_.isValid() && sameAnswer_.contains(nativePosition()));
    }

    bool statusFromTarget() const { return statusTarget_ == XCB_NONE || statusTarget_ == target_; }

    // a "no" that the program will not revise while the pointer stays where it is: Qt says nothing more, so waiting longer is useless
    bool refusalCovers() const {
        return !accepted_ && statusFromTarget() && sameAnswer_.isValid() && sameAnswer_.contains(nativePosition());
    }

    bool takesDrops(xcb_window_t w) const {
        auto* property = xcb_get_property_reply(c_, xcb_get_property(c_, 0, w, aware_, XCB_GET_PROPERTY_TYPE_ANY, 0, 0), nullptr);
        const bool aware = property && property->type != XCB_NONE;
        free(property);
        return aware;
    }

    // topmost first, looking inside what is not a target itself (`p` in the coordinates of `parent`)
    xcb_window_t searchChildren(xcb_window_t parent, const QPoint& p, const QList<xcb_window_t>& skip, int depth) const {
        auto* tree = xcb_query_tree_reply(c_, xcb_query_tree(c_, parent), nullptr);
        if(!tree) return XCB_NONE;
        const xcb_window_t* children = xcb_query_tree_children(tree);
        xcb_window_t found = XCB_NONE;
        for(int i = xcb_query_tree_children_length(tree) - 1; i >= 0 && !found; --i) {
            const xcb_window_t child = children[i];
            if(skip.contains(child)) continue;
            auto* g = xcb_get_geometry_reply(c_, xcb_get_geometry(c_, child), nullptr);
            const QRect rect = g ? QRect(g->x, g->y, g->width, g->height) : QRect();
            free(g);
            if(!rect.contains(p)) continue;
            auto* a = xcb_get_window_attributes_reply(c_, xcb_get_window_attributes(c_, child), nullptr);
            const bool viewable = a && a->map_state == XCB_MAP_STATE_VIEWABLE;
            free(a);
            if(!viewable) continue;
            if(takesDrops(child)) found = child;
            else if(depth > 0) found = searchChildren(child, p - rect.topLeft(), skip, depth - 1);
        }
        free(tree);
        return found;
    }

    // The window of ANOTHER program that takes drops at `p` (native root coordinates), found as Qt finds it; 0 = ours, or none.
    xcb_window_t otherProgramAt(const QPoint& p) const {
        const xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(c_)).data->root;
        xcb_window_t window = root, found = XCB_NONE;
        for(int depth = 0; depth < 32 && !found; ++depth) {
            auto* t = xcb_translate_coordinates_reply(c_, xcb_translate_coordinates(c_, root, window, int16_t(p.x()), int16_t(p.y())), nullptr);
            const xcb_window_t child = t ? t->child : xcb_window_t(XCB_NONE);
            free(t);
            if(!child) break;
            if(takesDrops(child)) found = child;
            window = child;
        }
        QList<xcb_window_t> own, images;
        const auto windows = QGuiApplication::allWindows();
        for(const QWindow* w : windows) {
            if(!w->handle()) continue;
            own << xcb_window_t(w->winId());
            if(QByteArrayView(w->metaObject()->className()) == "QShapedPixmapWindow") images << xcb_window_t(w->winId());
        }
        // Nothing on the way, or our own drag image: something that takes no drops lies on top (a compositor's overlay window), look beneath it
        if(!found || images.contains(found)) found = searchChildren(root, p, images, 6);
        return own.contains(found) ? xcb_window_t(XCB_NONE) : found;
    }

    bool released(QWindow* watched, const QMouseEvent* event) {
        if(held_) return true;
        window_ = watched;
        const QPointF position = event->globalPosition();
        if(position != position_) { position_ = position; if(waiting_) unsent_ = true; step_ = 0; rest_.start(); }
        Session::instance().dropped();   // the card goes at once, and it is not in the way of the look-up below
        target_ = otherProgramAt(nativePosition());
        const bool decided = !target_ || (answerIsCurrent() && (accepted_ || (rest_.elapsed() >= kRefusedMs && (step_ >= kRepeats || refusalCovers()))));
        if(decided) { end(); return false; }   // Qt drops or cancels right now, as before
        held_ = true;
        refusals_ = 0;
        receiver_ = watched;
        release_.reset(event->clone());
        step_ = 0;
        sinceRelease_.start();
        deadline_.start(kRefusedMs);
        repeat_.start(0);
        return true;
    }

    void repeatLater() {
        if(step_ < kRepeats) repeat_.start(held_ ? qMin(kRepeatMs[step_++], kHeldPauseMs) : kRepeatMs[step_++]);
        else if(held_) repeat_.start(kHeldPauseMs);
    }

    void deadlinePassed() {
        if(!held_) return;
        const qint64 left = kSilentMs - sinceRelease_.elapsed();
        // One "no" can be the answer to the first position of a program that is still thinking: a second one, or the long deadline, decides.
        if(refusals_ < 2 && left > 0 && !refusalCovers()) { deadline_.start(int(left)); return; }
        finish();
    }

    void sayAgain() {
        if(!active_) return;
        if(!QDragManager::self()->object() || !window_) { if(held_) finish(); else end(); return; }
        if(held_ && accepted_ && answerIsCurrent()) { finish(); return; }
        const QPointF local = window_->mapFromGlobal(position_);
        QMouseEvent move(QEvent::MouseMove, local, local, position_, Qt::NoButton, Qt::LeftButton,
                         held_ && release_ ? release_->modifiers() : QGuiApplication::keyboardModifiers());
        saying_ = true;
        QCoreApplication::sendEvent(window_, &move);   // Qt's drag filter turns it into an XdndPosition (unless it is still waiting)
        saying_ = false;
    }

    // Let Qt see the release now: it drops if the last answer was yes, cancels otherwise.
    void finish() {
        if(!held_) return;
        std::unique_ptr<QMouseEvent> release = std::move(release_);
        const QPointer<QObject> receiver = receiver_;
        end();
        if(receiver && release) QCoreApplication::sendEvent(receiver, release.get());
        else QDrag::cancel();
    }

    xcb_connection_t* c_;
    xcb_atom_t status_ = XCB_ATOM_NONE, aware_ = XCB_ATOM_NONE;
    QTimer repeat_, deadline_;
    QElapsedTimer rest_, sinceRelease_;
    QPointer<QWindow> window_;              // receives the drag's mouse events
    QPointer<QWindow> source_;              // the window of the widget that started the drag
    QPointer<QObject> receiver_;            // of the held release
    std::unique_ptr<QMouseEvent> release_;  // the held release
    QPointF position_{-1e9, -1e9};
    QRect sameAnswer_;
    xcb_window_t statusTarget_ = XCB_NONE, target_ = XCB_NONE;
    int step_ = 0;
    int refusals_ = 0;       // "no" answers since the release was held
    bool active_ = false;    // a drag with data for other programs is running
    bool held_ = false;      // ... and its release is waiting for the answer
    bool saying_ = false;    // the mouse move being delivered is our own repeat
    bool waiting_ = false;   // a position is out and not answered
    bool unsent_ = false;    // the pointer moved while Qt was waiting: the last position is not the current one
    bool accepted_ = false;
};

}  // namespace

void installReleaseGuard(QObject* application) {
    auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if(!application || !x11 || !x11->connection()) return;
    application->installEventFilter(new ReleaseGuard(application, x11->connection()));
}

}  // namespace ExplorerDnd
}  // namespace PCManFM
