// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerlibrariespage.h"
#include "explorerquickaccess.h"
#include "explorerbounded.h"
#include "application.h"
#include "explorerbreadcrumb.h"
#include "explorerfiledialog.h"
#include "explorericons.h"
#include "explorermessagebox.h"
#include "explorertextfit.h"
#include "settings.h"

#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <atomic>
#include <functional>
#include <memory>

namespace PCManFM {

namespace {

// A flat list whose rows are reordered by dragging. The list runs the drag and the move itself: Qt's own drag of an item view removes the
// dragged row once the drop answers "move" (seen with a real pointer on X11: the row moved and then vanished). The data of a drag carries
// its own format, so nothing dragged from elsewhere moves a row.
constexpr auto kRowMime = "application/x-explorerqt-library-row";

class ReorderList final : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
    std::function<void()> moved;
protected:
    void startDrag(Qt::DropActions) override {
        QTreeWidgetItem* item = currentItem();
        QMimeData* data = item ? model()->mimeData(selectedIndexes()) : nullptr;
        if(!data) return;
        data->setData(QLatin1String(kRowMime), item->data(0, Qt::UserRole).toString().toUtf8());
        auto* drag = new QDrag(this);
        drag->setMimeData(data);
        drag->exec(Qt::MoveAction);
    }
    void dragEnterEvent(QDragEnterEvent* event) override {
        if(!event->mimeData()->hasFormat(QLatin1String(kRowMime))) { event->ignore(); return; }
        setState(DraggingState);
        event->accept();
    }
    void dragMoveEvent(QDragMoveEvent* event) override {
        if(!event->mimeData()->hasFormat(QLatin1String(kRowMime))) { event->ignore(); return; }
        QTreeWidget::dragMoveEvent(event);   // the insertion line and the auto scroll
        event->accept();
    }
    void dropEvent(QDropEvent* event) override {
        const QString key = QString::fromUtf8(event->mimeData()->data(QLatin1String(kRowMime)));
        QTreeWidgetItem* dragged = nullptr;
        for(int r = 0; r < topLevelItemCount(); ++r)
            if(topLevelItem(r)->data(0, Qt::UserRole).toString() == key) dragged = topLevelItem(r);
        setState(NoState);
        viewport()->update();
        if(!dragged) { event->ignore(); return; }
        const QPoint pos = event->position().toPoint();
        QTreeWidgetItem* target = itemAt(pos);
        int to = topLevelItemCount();
        if(target) to = indexOfTopLevelItem(target) + (pos.y() > visualItemRect(target).center().y() ? 1 : 0);
        const int from = indexOfTopLevelItem(dragged);
        if(to > from) --to;
        event->accept();
        if(to == from) return;
        takeTopLevelItem(from);
        insertTopLevelItem(to, dragged);
        setCurrentItem(dragged);
        if(moved) moved();
    }
};

// The read-only field of the location: a path longer than the field is cut in the middle, the tool tip has it whole.
class PathField final : public QLineEdit {
public:
    using QLineEdit::QLineEdit;
    void setPath(const QString& path) {
        setProperty("textFitFullText", path);
        setToolTip(Qt::mightBeRichText(path) ? path.toHtmlEscaped() : path);
        elide();
    }
protected:
    void resizeEvent(QResizeEvent* event) override { QLineEdit::resizeEvent(event); elide(); }
    void changeEvent(QEvent* event) override {
        QLineEdit::changeEvent(event);
        if(event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) elide();
    }
private:
    void elide() {
        const QString path = property("textFitFullText").toString();
        QStyleOptionFrame option;
        initStyleOption(&option);
        const int room = style()->subElementRect(QStyle::SE_LineEditContents, &option, this).width() - 8;
        setText(fontMetrics().elidedText(path, Qt::ElideMiddle, qMax(0, room)));
        setCursorPosition(0);
    }
};

}  // namespace

ExplorerLibrariesPage::ExplorerLibrariesPage(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("librariesPage"));
    base_ = pending_ = ExplorerLibraries::instance()->state();

    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Pastas do painel esquerdo. As mudanças valem somente no ExplorerQt: nenhum arquivo é movido e as pastas do sistema não mudam."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* listRow = new QHBoxLayout;
    auto* list = new ReorderList(this);
    list_ = list;
    list->moved = [this] { onDragged(); };
    list_->setObjectName(QStringLiteral("librariesList"));
    list_->setAccessibleName(tr("Bibliotecas"));
    list_->setColumnCount(2);
    list_->setHeaderLabels({tr("Biblioteca"), tr("Local")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->setIconSize(QSize(16, 16));
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setDragDropMode(QAbstractItemView::InternalMove);
    list_->setDefaultDropAction(Qt::MoveAction);
    list_->setTextElideMode(Qt::ElideMiddle);
    list_->header()->setSectionsMovable(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    list_->header()->setStretchLastSection(true);
    listRow->addWidget(list_, 1);
    auto* moveColumn = new QVBoxLayout;
    up_ = new QPushButton(tr("Mover para ci&ma"), this);
    up_->setObjectName(QStringLiteral("libraryUp"));
    down_ = new QPushButton(tr("Mover para &baixo"), this);
    down_->setObjectName(QStringLiteral("libraryDown"));
    moveColumn->addWidget(up_);
    moveColumn->addWidget(down_);
    moveColumn->addStretch(1);
    listRow->addLayout(moveColumn);
    layout->addLayout(listRow, 1);

    auto* group = new QGroupBox(tr("Biblioteca selecionada"), this);
    auto* grid = new QGridLayout(group);
    auto* pathLabel = new QLabel(tr("Local:"), group);
    path_ = new PathField(group);
    path_->setObjectName(QStringLiteral("libraryPath"));
    path_->setReadOnly(true);
    pathLabel->setBuddy(path_);
    auto* browse = new QPushButton(tr("&Local..."), group);
    browse->setObjectName(QStringLiteral("libraryBrowse"));
    grid->addWidget(pathLabel, 0, 0);
    grid->addWidget(path_, 0, 1);
    grid->addWidget(browse, 0, 2, 1, 2);
    auto* iconLabel = new QLabel(tr("Ícone:"), group);
    preview_ = new QLabel(group);
    preview_->setObjectName(QStringLiteral("libraryIconPreview"));
    preview_->setFixedSize(32, 32);
    auto* pick = new QPushButton(tr("&Ícone..."), group);
    pick->setObjectName(QStringLiteral("libraryIcon"));
    iconDefault_ = new QPushButton(tr("Ícone &padrão"), group);
    iconDefault_->setObjectName(QStringLiteral("libraryIconDefault"));
    grid->addWidget(iconLabel, 1, 0);
    grid->addWidget(preview_, 1, 1);
    grid->addWidget(pick, 1, 2);
    grid->addWidget(iconDefault_, 1, 3);
    restoreItem_ = new QPushButton(tr("Restaurar es&ta biblioteca"), group);
    restoreItem_->setObjectName(QStringLiteral("libraryRestoreItem"));
    grid->addWidget(restoreItem_, 2, 1, Qt::AlignLeft);
    grid->setColumnStretch(1, 1);
    layout->addWidget(group);

    auto* bottom = new QHBoxLayout;
    bottom->addStretch(1);
    auto* restoreEverything = new QPushButton(tr("&Restaurar padrão"), this);
    restoreEverything->setObjectName(QStringLiteral("libraryRestoreAll"));
    bottom->addWidget(restoreEverything);
    layout->addLayout(bottom);

    for(QPushButton* b : findChildren<QPushButton*>()) b->setAutoDefault(false);   // Enter in the window stays with OK

    connect(list_, &QTreeWidget::currentItemChanged, this, [this] { if(!filling_) syncDetails(); });
    connect(list_, &QTreeWidget::itemChanged, this, &ExplorerLibrariesPage::onItemChanged);
    connect(up_, &QPushButton::clicked, this, [this] { move(-1); });
    connect(down_, &QPushButton::clicked, this, [this] { move(1); });
    connect(browse, &QPushButton::clicked, this, &ExplorerLibrariesPage::chooseFolder);
    connect(pick, &QPushButton::clicked, this, &ExplorerLibrariesPage::chooseIcon);
    connect(iconDefault_, &QPushButton::clicked, this, &ExplorerLibrariesPage::defaultIcon);
    connect(restoreItem_, &QPushButton::clicked, this, &ExplorerLibrariesPage::restoreItem);
    connect(restoreEverything, &QPushButton::clicked, this, &ExplorerLibrariesPage::askRestoreAll);
    connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] {
        const State current = ExplorerLibraries::instance()->state();
        pending_ = merged(base_, pending_, current);
        base_ = current;
        rebuild();
    });
    connect(ExplorerQuickAccess::instance(), &ExplorerQuickAccess::hiddenChanged, this, &ExplorerLibrariesPage::rebuild);

    rebuild();
    // six rows and the header, without a scroll bar
    list_->setMinimumHeight(list_->header()->sizeHint().height() + ExplorerLibraries::kCount * qMax(list_->sizeHintForRow(0), 20) + 2 * list_->frameWidth() + 2);
}

QString ExplorerLibrariesPage::pathIn(const State& state, Id id) const {
    const QString custom = state.libraries[id].path;
    return custom.isEmpty() ? ExplorerLibraries::defaultPath(id) : custom;
}

bool ExplorerLibrariesPage::isHiddenPlace(const QString& place) const {
    return ExplorerQuickAccess::instance()->isHidden(place);
}

bool ExplorerLibrariesPage::shownIn(const State& state, Id id) const {
    if(state.libraries[id].shown) return *state.libraries[id].shown;
    const QString place = ExplorerLibraries::placeOf(pathIn(state, id));
    return unhide_.contains(place) || !isHiddenPlace(place);
}

ExplorerLibrariesPage::Id ExplorerLibrariesPage::currentId() const {
    const QTreeWidgetItem* item = list_->currentItem();
    const int id = item ? ExplorerLibraries::idOfKey(item->data(0, Qt::UserRole).toString()) : -1;
    return id < 0 ? pending_.order.constFirst() : Id(id);
}

// Three-way: what was edited here wins, everything else follows what is in use now.
ExplorerLibrariesPage::State ExplorerLibrariesPage::merged(const State& base, const State& edited, const State& current) {
    State out = current;
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const auto& was = base.libraries[i];
        const auto& mine = edited.libraries[i];
        if(mine.path != was.path) out.libraries[i].path = mine.path;
        if(mine.shown != was.shown) out.libraries[i].shown = mine.shown;
        if(mine.icon != was.icon) { out.libraries[i].icon = mine.icon; out.libraries[i].iconData = mine.iconData; }
    }
    if(edited.order != base.order) out.order = edited.order;
    return out;
}

void ExplorerLibrariesPage::rebuild() {
    const Id selected = list_->currentItem() ? currentId() : pending_.order.constFirst();
    filling_ = true;
    list_->clear();
    for(const Id id : std::as_const(pending_.order)) {
        auto* item = new QTreeWidgetItem(list_);
        item->setData(0, Qt::UserRole, QLatin1String(ExplorerLibraries::key(id)));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable | Qt::ItemIsDragEnabled | Qt::ItemNeverHasChildren);
        item->setText(0, ExplorerLibraries::name(id));
        const QIcon custom = ExplorerLibraries::iconOf(pending_.libraries[id]);
        item->setIcon(0, custom.isNull() ? ExplorerIcons::icon(QLatin1String(ExplorerLibraries::key(id))) : custom);
        item->setCheckState(0, shownIn(pending_, id) ? Qt::Checked : Qt::Unchecked);
        const QString dir = QDir::toNativeSeparators(pathIn(pending_, id));
        item->setText(1, dir);
        item->setToolTip(1, Qt::mightBeRichText(dir) ? dir.toHtmlEscaped() : dir);   // a path is never read as mark-up
        item->setData(1, kTextFitElidableRole, true);   // a long path is cut in the middle; the tip and the field below have it whole
        if(id == selected) list_->setCurrentItem(item);
    }
    filling_ = false;
    syncDetails();
}

void ExplorerLibrariesPage::syncDetails() {
    if(!list_->currentItem()) return;
    const Id id = currentId();
    const auto& library = pending_.libraries[id];
    const int row = int(pending_.order.indexOf(id));
    up_->setEnabled(row > 0);
    down_->setEnabled(row >= 0 && row < pending_.order.size() - 1);
    static_cast<PathField*>(path_)->setPath(pathIn(pending_, id));
    QIcon icon = ExplorerLibraries::iconOf(library);
    if(icon.isNull()) icon = ExplorerIcons::icon(QLatin1String(ExplorerLibraries::key(id)));
    preview_->setPixmap(icon.pixmap(preview_->size(), devicePixelRatioF()));
    iconDefault_->setEnabled(!library.icon.isEmpty());
    restoreItem_->setEnabled(library != ExplorerLibraries::Library() || !shownIn(pending_, id));
}

void ExplorerLibrariesPage::onItemChanged(QTreeWidgetItem* item, int column) {
    if(filling_ || column != 0) return;
    const int found = ExplorerLibraries::idOfKey(item->data(0, Qt::UserRole).toString());
    if(found < 0) return;
    const Id id = Id(found);
    const bool checked = item->checkState(0) == Qt::Checked;
    if(checked == shownIn(pending_, id)) return;
    pending_.libraries[id].shown = checked;
    // back to what it was before the editing: not a change
    State before = base_;
    before.libraries[id].path = pending_.libraries[id].path;
    if(!base_.libraries[id].shown && shownIn(before, id) == checked) pending_.libraries[id].shown.reset();
    syncDetails();
}

void ExplorerLibrariesPage::onDragged() {
    QList<Id> order;
    for(int r = 0; r < list_->topLevelItemCount(); ++r) {
        const int id = ExplorerLibraries::idOfKey(list_->topLevelItem(r)->data(0, Qt::UserRole).toString());
        if(id >= 0) order << Id(id);
    }
    pending_.order = order;
    syncDetails();
}

void ExplorerLibrariesPage::move(int delta) {
    const Id id = currentId();
    const int from = int(pending_.order.indexOf(id));
    const int to = from + delta;
    if(from < 0 || to < 0 || to >= pending_.order.size()) return;
    pending_.order.move(from, to);
    rebuild();
}

void ExplorerLibrariesPage::chooseFolder() {
    const Id id = currentId();
    // The chooser starts in the current folder; in the personal folder when that one is gone or does not answer. The folder is one the
    // user chose (it may be on a dead mount): the question is asked off the GUI thread and waited for a moment only.
    QString start = pathIn(pending_, id);
    auto there = std::make_shared<std::atomic<bool>>(false);
    if(!explorerRunBounded([there, start] { there->store(QFileInfo(start).isDir()); }, 250) || !there->load()) start = QDir::homePath();
    const QString chosen = ExplorerFileDialog::getExistingDirectory(this, tr("Escolher o local de %1").arg(ExplorerLibraries::name(id)), start);
    if(chosen.isEmpty() || !QDir::isAbsolutePath(chosen)) return;
    const QString clean = QDir::cleanPath(chosen);
    pending_.libraries[id].path = clean == ExplorerLibraries::defaultPath(id) ? QString() : clean;
    rebuild();
}

void ExplorerLibrariesPage::chooseIcon() {
    const Id id = currentId();
    const QString file = ExplorerFileDialog::getOpenFileName(this, tr("Escolher um ícone"), QDir::homePath(),
                                                             tr("Ícones (*.svg *.png *.ico)") + QStringLiteral(";;") + tr("Todos os arquivos (*)"));
    if(file.isEmpty()) return;
    QString error;
    if(!ExplorerLibraries::readIcon(file, pending_.libraries[id], &error)) {
        auto* box = new ExplorerMessageBox(ExplorerMessageBox::Severity::Warning, tr("Ícone recusado"), error, QMessageBox::Ok, this);
        box->setObjectName(QStringLiteral("libraryIconError"));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setWindowModality(Qt::ApplicationModal);
        box->show();
        return;
    }
    rebuild();
}

void ExplorerLibrariesPage::defaultIcon() {
    auto& library = pending_.libraries[currentId()];
    library.icon.clear();
    library.iconData.clear();
    rebuild();
}

void ExplorerLibrariesPage::restoreItem() {
    const Id id = currentId();
    pending_.libraries[id] = ExplorerLibraries::Library();
    const QString place = ExplorerLibraries::placeOf(ExplorerLibraries::defaultPath(id));
    if(isHiddenPlace(place) && !unhide_.contains(place)) unhide_ << place;
    rebuild();
}

void ExplorerLibrariesPage::askRestoreAll() {
    auto* box = new ExplorerMessageBox(this);
    box->setObjectName(QStringLiteral("libraryRestoreBox"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setSeverity(ExplorerMessageBox::Severity::Warning);
    box->setTitle(tr("Restaurar padrão"));
    box->setTextFormat(Qt::PlainText);
    box->setText(tr("Restaurar o local, a visibilidade, a ordem e os ícones de todas as bibliotecas?"));
    box->setInformativeText(tr("A mudança vale ao clicar em OK ou Aplicar. Nenhum arquivo é movido ou apagado."));
    const int yes = box->addButton(tr("Restaurar"), ExplorerMessageBox::Role::Accept);
    const int no = box->addButton(tr("Cancelar"), ExplorerMessageBox::Role::Reject);
    box->setDefaultButton(no);
    box->setEscapeButton(no);
    connect(box, &QDialog::finished, this, [this, yes](int id) { if(id == yes) restoreAll(); });
    box->setWindowModality(Qt::ApplicationModal);
    box->show();
}

void ExplorerLibrariesPage::restoreAll() {
    pending_ = State();
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const QString place = ExplorerLibraries::placeOf(ExplorerLibraries::defaultPath(Id(i)));
        if(isHiddenPlace(place) && !unhide_.contains(place)) unhide_ << place;
    }
    rebuild();
}

void ExplorerLibrariesPage::apply() {
    if(pending_ == base_ && unhide_.isEmpty()) return;   // nothing edited: nothing is written
    auto* libraries = ExplorerLibraries::instance();
    const State current = libraries->state();
    State next = merged(base_, pending_, current);
    // a moved library keeps what the list showed, even where the old or the new place had been unpinned on the pane
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const Id id = Id(i);
        if(next.libraries[i].shown || next.libraries[i].path == current.libraries[i].path) continue;
        const QString newPlace = ExplorerLibraries::placeOf(pathIn(next, id));
        const bool wasHidden = isHiddenPlace(ExplorerLibraries::placeOf(pathIn(current, id)));
        if(wasHidden != isHiddenPlace(newPlace) && !unhide_.contains(newPlace)) next.libraries[i].shown = !wasHidden;
    }
    const QStringList unhide = unhide_;
    unhide_.clear();
    libraries->apply(next, unhide);
    base_ = pending_ = libraries->state();
    rebuild();
}

void ExplorerLibrariesPage::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    // the standard icons follow the colour scheme
    if(list_ && !filling_ && event->type() == QEvent::PaletteChange) syncDetails();
}

}  // namespace PCManFM
