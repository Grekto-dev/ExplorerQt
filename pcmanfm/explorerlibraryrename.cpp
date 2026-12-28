// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerlibraryrename.h"
#include "exploreranimation.h"

#include <QAbstractScrollArea>
#include <QCoreApplication>
#include <QEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QTimer>
#include <QToolTip>

namespace PCManFM {

void ExplorerLibraryRename::start(QAbstractScrollArea* view, ExplorerLibraries::Id id, Place place) {
    if(!view || !ExplorerLibraries::keepsChoices()) return;
    const auto open = view->viewport()->findChildren<QLineEdit*>(QStringLiteral("libraryRenameEditor"), Qt::FindDirectChildrenOnly);
    for(QLineEdit* other : open) if(auto* editor = dynamic_cast<ExplorerLibraryRename*>(other)) editor->finish(true, false);
    if(place().isEmpty()) return;
    auto* editor = new ExplorerLibraryRename(view, id, std::move(place));
    editor->show();
    editor->follow();
    editor->setFocus(Qt::ShortcutFocusReason);
    editor->selectAll();
}

ExplorerLibraryRename::ExplorerLibraryRename(QAbstractScrollArea* view, ExplorerLibraries::Id id, Place place)
    : QLineEdit(view->viewport()), view_(view), id_(id), place_(std::move(place)) {
    setObjectName(QStringLiteral("libraryRenameEditor"));
    setAccessibleName(QCoreApplication::translate("PCManFM::ExplorerLibrariesPage", "Nome:"));
    setMaxLength(ExplorerLibraries::kMaxNameLength);
    // the Windows label editor (as the one of This PC): a plain box with a thin border, readable in both themes whatever sheet the window has
    const bool dark = ExplorerAnimation::darkMode();
    setStyleSheet(QStringLiteral("QLineEdit#libraryRenameEditor { background:%1; color:%2; border:1px solid %3; border-radius:2px;"
                                 " padding:0 3px; margin:0; min-height:0; selection-background-color:#0067c0; selection-color:#ffffff; }")
                      .arg(dark ? QStringLiteral("#2d2d2d") : QStringLiteral("#ffffff"), dark ? QStringLiteral("#ffffff") : QStringLiteral("#000000"),
                           dark ? QStringLiteral("#9a9a9a") : QStringLiteral("#767676")));
    setText(ExplorerLibraries::name(id));
    setModified(false);
    connect(this, &QLineEdit::textEdited, this, [this] { showProblem(); });
    view->viewport()->installEventFilter(this);
}

ExplorerLibraryRename::~ExplorerLibraryRename() {
    done_ = true;
    delete warning_.data();   // null already when the window took it first
}

void ExplorerLibraryRename::follow() {
    if(done_) return;
    const QRect box = place_();
    if(box.isEmpty()) { finish(false, true); return; }
    if(geometry() != box) setGeometry(box);
    if(warning_ && warning_->isVisible()) {
        const QPoint below = mapTo(window(), QPoint(0, height() + 2));
        warning_->move(qBound(0, below.x(), qMax(0, window()->width() - warning_->width())), below.y());
    }
}

void ExplorerLibraryRename::showProblem() {
    const QString problem = ExplorerLibraries::nameProblem(ExplorerLibraries::instance()->state(), id_, text());
    setAccessibleDescription(problem);
    if(problem.isEmpty()) {
        if(warning_) warning_->hide();
        return;
    }
    if(!warning_) {
        warning_ = new QLabel(window());
        warning_->setObjectName(QStringLiteral("libraryRenameWarning"));
        warning_->setTextFormat(Qt::PlainText);
        warning_->setWordWrap(true);
        warning_->setPalette(QToolTip::palette());
        warning_->setAutoFillBackground(true);
        warning_->setFrameShape(QFrame::Box);
        warning_->setMargin(6);
    }
    warning_->setFont(font());
    warning_->setText(problem);
    const int wide = qMin(320, window()->width());
    warning_->resize(wide, warning_->heightForWidth(wide));
    warning_->show();
    warning_->raise();
    follow();
}

// `keep`: take what was typed, when something was typed and it is a name that may be used.
void ExplorerLibraryRename::finish(bool keep, bool giveFocusBack) {
    if(done_) return;
    done_ = true;
    if(keep && isModified()) {
        ExplorerLibraries* libraries = ExplorerLibraries::instance();
        ExplorerLibraries::State next = libraries->state();
        if(ExplorerLibraries::nameProblem(next, id_, text()).isEmpty()) {
            ExplorerLibraries::setName(next, id_, text());
            if(next != libraries->state()) libraries->apply(next);
        }
    }
    delete warning_.data();
    if(view_) {
        view_->viewport()->removeEventFilter(this);
        if(giveFocusBack && hasFocus()) view_->setFocus(Qt::OtherFocusReason);
    }
    hide();
    deleteLater();
}

bool ExplorerLibraryRename::event(QEvent* e) {
    if(e->type() == QEvent::ShortcutOverride) {   // the keys of the editor are not shortcuts of the window or the dialog behind it
        const int key = static_cast<QKeyEvent*>(e)->key();
        if(key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape || key == Qt::Key_F2) { e->accept(); return true; }
    }
    return QLineEdit::event(e);
}

bool ExplorerLibraryRename::eventFilter(QObject* watched, QEvent* e) {
    if(view_ && watched == view_->viewport() && (e->type() == QEvent::Paint || e->type() == QEvent::Resize))
        QTimer::singleShot(0, this, [this] { follow(); });   // not while the view is painting
    return QLineEdit::eventFilter(watched, e);
}

void ExplorerLibraryRename::keyPressEvent(QKeyEvent* e) {
    switch(e->key()) {
    case Qt::Key_Return: case Qt::Key_Enter:   // a refused name stays, the warning says why
        e->accept();
        if(!isModified() || ExplorerLibraries::nameProblem(ExplorerLibraries::instance()->state(), id_, text()).isEmpty()) finish(true, true);
        else showProblem();
        return;
    case Qt::Key_Escape: e->accept(); finish(false, true); return;
    case Qt::Key_F2: case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_PageUp: case Qt::Key_PageDown: e->accept(); return;   // not the view's
    default: QLineEdit::keyPressEvent(e);
    }
}

void ExplorerLibraryRename::focusOutEvent(QFocusEvent* e) {
    QLineEdit::focusOutEvent(e);
    // its own context menu and a look at another window leave the editor where it is
    if(e->reason() != Qt::PopupFocusReason && e->reason() != Qt::ActiveWindowFocusReason) finish(true, false);
}

}  // namespace PCManFM
