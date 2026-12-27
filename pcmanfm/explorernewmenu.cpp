// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorernewmenu.h"
#include "explorerfileicon.h"
#include "explorercontextmenu.h"
#include "explorerfiledialog.h"
#include "explorermessagebox.h"
#include "explorerrenameprompts.h"
#include <libfm-qt6/core/templates.h>
#include <libfm-qt6/folderview.h>
#include <QAction>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM {
namespace ExplorerNewMenu {

namespace {
// lupdate sees these literals through Tx::tr (Q_DECLARE_TR_FUNCTIONS with an explicit context).
struct Tx {
    Q_DECLARE_TR_FUNCTIONS(ExplorerNewMenu)
};

namespace R = ExplorerRename;

// Writable = the rows can create something. A local folder answers access(2) (one call when the menu opens); elsewhere (GVfs) the attempt
// itself tells, with the app's box.
bool writable(const Fm::FilePath& dir) {
    if(!dir) return false;
    if(!dir.isNative()) return true;
    const auto local = dir.localPath();
    return local && ::access(local.get(), W_OK | X_OK) == 0;
}

QIcon rowIcon(const char* role) { return ExplorerContextMenu::modernRowIcon(QString::fromLatin1(role)); }

// The fill of one "Novo" menu (no Q_OBJECT: found by dynamic type among the menu's children).
class Filler final : public QObject {
public:
    Filler(QMenu* menu, Target target, QAction* folder, QAction* text)
        : QObject(menu), menu_(menu), target_(std::move(target)), folder_(folder), text_(text) {
        setObjectName(QStringLiteral("explorerNewMenuFiller"));
        menu->setProperty("explorerNewMenu", true);
        connect(menu, &QMenu::aboutToShow, this, [this] { run(); });
    }
    static Filler* of(const QMenu* menu) {
        if(!menu) return nullptr;
        for(QObject* c : menu->children()) if(auto* f = dynamic_cast<Filler*>(c)) return f;
        return nullptr;
    }
    void run() {
        if(!built_) build();
        // the window's own actions get their .ui text back on a language change (retranslateUi): the Windows labels again
        if(folder_) folder_->setText(Tx::tr("&Pasta"));
        if(text_) text_->setText(Tx::tr("Documento de Texto"));
        syncTemplates();
        const bool canWrite = writable(target_.dir ? target_.dir() : Fm::FilePath());
        for(QAction* a : std::as_const(own_)) a->setEnabled(canWrite);   // the reused window actions keep the window's own rule
        for(QAction* a : std::as_const(templateRows_)) a->setEnabled(canWrite);
    }

private:
    QAction* row(QAction* reuse, const char* name, const QString& text, const char* icon, Item item) {
        QAction* a = reuse ? reuse : new QAction(menu_);
        if(!reuse) {
            a->setObjectName(QString::fromLatin1(name));
            own_ << a;
            const Target t = target_;
            // The context is the ACTION (QMenu::removeAction disconnects the menu's receivers, see makeAction in explorercontextmenu.cpp).
            QObject::connect(a, &QAction::triggered, a, [t, item] {
                const Fm::FilePath dir = t.dir ? t.dir() : Fm::FilePath();
                if(dir) create(item, t.view ? t.view() : nullptr, dir, t.dialogParent ? t.dialogParent() : nullptr);
            });
        }
        a->setProperty("explorerNewItem", QString::fromLatin1(name));
        a->setText(text);
        a->setIcon(rowIcon(icon));
        return a;
    }
    void build() {
        built_ = true;
        QAction* folder = row(folder_, "explorerNewFolder", Tx::tr("&Pasta"), "folder", Item::Folder);
        QAction* shortcut = row(nullptr, "explorerNewShortcut", Tx::tr("&Atalho"), "shortcut", Item::Shortcut);
        QAction* bitmap = row(nullptr, "explorerNewBitmap", Tx::tr("Imagem de bitmap"), "image", Item::Bitmap);
        QAction* text = row(text_, "explorerNewText", Tx::tr("Documento de Texto"), "text-document", Item::TextDocument);
        QAction* zip = row(nullptr, "explorerNewZip", Tx::tr("Pasta compactada"), "folder-zip", Item::ZipFolder);
        // Rows the menu already holds (the command bar's two window actions) stay where they are; everything is put in the Windows order.
        const QList<QAction*> order{folder, shortcut, nullptr, bitmap, text, zip};
        for(QAction* a : menu_->actions()) if(!order.contains(a)) menu_->removeAction(a);
        QAction* before = nullptr;
        for(auto it = order.crbegin(); it != order.crend(); ++it) {
            QAction* a = *it;
            if(!a) { a = new QAction(menu_); a->setSeparator(true); a->setObjectName(QStringLiteral("explorerNewSeparator")); }
            if(menu_->actions().contains(a)) menu_->removeAction(a);
            before ? menu_->insertAction(before, a) : menu_->addAction(a);
            before = a;
        }
    }
    void syncTemplates() {
        if(!templates_) {
            templates_ = Fm::Templates::globalInstance();   // shared with libfm's own menus: the folder is scanned once per process
            const auto changed = [this] {
                if(pending_) return;
                pending_ = true;
                QTimer::singleShot(0, this, [this] { pending_ = false; if(menu_->isVisible()) syncTemplates(); });   // a late answer of the scan
            };
            connect(templates_.get(), &Fm::Templates::itemAdded, this, changed);
            connect(templates_.get(), &Fm::Templates::itemChanged, this, changed);
            connect(templates_.get(), &Fm::Templates::itemRemoved, this, changed);
        }
        for(QAction* a : std::as_const(templateRows_)) { menu_->removeAction(a); a->deleteLater(); }
        templateRows_.clear();
        if(separator_) { menu_->removeAction(separator_); separator_->deleteLater(); separator_ = nullptr; }
        struct Row { QString label; QIcon icon; QString base; QString ext; Fm::FilePath src; };
        QList<Row> rows;
        templates_->forEachItem([&](const std::shared_ptr<const Fm::TemplateItem>& item) {
            auto mime = item->mimeType();
            if(!item || (mime && mime->isDir())) return;   // like libfm: folder templates are not offered
            const QString fileName = QString::fromStdString(item->name());
            Row r;
            r.label = QStringLiteral("%1 (%2)").arg(item->displayName(), mime ? QString::fromUtf8(mime->desc()) : QString());
            r.icon = ExplorerFileIcon::fromInfo(item->icon());   // as the file list draws it
            r.ext = R::extensionOf(fileName);
            QString shown = item->displayName();   // "Nota.txt": the extension goes once, at the end ("Novo(a) Nota.txt", not "... Nota.txt.txt")
            if(!r.ext.isEmpty() && shown.endsWith(r.ext, Qt::CaseInsensitive) && shown.size() > r.ext.size()) shown.chop(r.ext.size());
            r.base = R::templateBaseName(shown);
            r.src = item->filePath();
            rows << r;
        });
        if(rows.isEmpty()) return;
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return QString::compare(a.label, b.label, Qt::CaseInsensitive) < 0; });
        separator_ = new QAction(menu_);
        separator_->setSeparator(true);
        separator_->setObjectName(QStringLiteral("explorerNewTemplatesSeparator"));
        menu_->addAction(separator_);
        const Target t = target_;
        for(const Row& r : std::as_const(rows)) {
            auto* a = new QAction(r.icon, r.label, menu_);
            a->setObjectName(QStringLiteral("explorerNewTemplate"));
            const QString base = r.base, ext = r.ext;
            const Fm::FilePath src = r.src;
            QObject::connect(a, &QAction::triggered, a, [t, base, ext, src] {
                const Fm::FilePath dir = t.dir ? t.dir() : Fm::FilePath();
                if(dir) R::createAndEdit(t.view ? t.view() : nullptr, R::CreateKind::FromTemplate, dir, base, ext, src);
            });
            menu_->addAction(a);
            templateRows_ << a;
        }
    }

    QMenu* menu_;
    Target target_;
    QPointer<QAction> folder_, text_;
    QList<QAction*> own_, templateRows_;
    QAction* separator_ = nullptr;
    std::shared_ptr<Fm::Templates> templates_;
    bool built_ = false;
    bool pending_ = false;
};

#ifdef EXPLORER_TEST_HOOKS
std::function<QString()>& browseHook() { static std::function<QString()> hook; return hook; }
#endif
}  // namespace

void install(QMenu* menu, Target target, QAction* folderAction, QAction* textAction) {
    if(!menu || Filler::of(menu)) return;
    new Filler(menu, std::move(target), folderAction, textAction);
}

void replaceLibfmMenu(QAction* createAction, Fm::FolderView* view, const Fm::FilePath& dir) {
    if(!createAction || !dir) return;
    if(isNewMenu(createAction->menu())) return;
    QWidget* owner = qobject_cast<QWidget*>(createAction->parent());
    auto* sub = new QMenu(owner);   // a child of the context menu: its style adopts it like libfm's submenu, and it dies with it
    sub->setObjectName(QStringLiteral("explorerNewMenu"));
    QPointer<Fm::FolderView> v(view);
    QPointer<QWidget> parent(view ? view->window() : owner);
    install(sub, Target{[v] { return v.data(); }, [dir] { return dir; }, [parent] { return parent.data(); }});
    if(QMenu* old = createAction->menu()) old->setObjectName(QStringLiteral("explorerLibfmCreateNewMenu"));   // kept, never shown
    createAction->setMenu(sub);
}

void fillNow(QMenu* menu) {
    if(auto* f = Filler::of(menu)) f->run();
}

bool isNewMenu(const QMenu* menu) { return Filler::of(menu) != nullptr; }

bool create(Item row, Fm::FolderView* view, const Fm::FilePath& dir, QWidget* dialogParent) {
    switch(row) {
    case Item::Folder: return R::createAndEdit(view, R::CreateKind::Folder, dir);
    case Item::TextDocument: return R::createAndEdit(view, R::CreateKind::TextFile, dir);
    case Item::Bitmap: return R::createAndEdit(view, R::CreateKind::Bitmap, dir);
    case Item::ZipFolder: return R::createAndEdit(view, R::CreateKind::ZipFolder, dir);
    case Item::Shortcut: {
        const auto local = dir.isNative() ? dir.localPath() : Fm::CStrPtr();
        if(!local) {   // a symbolic link needs a local folder
            ExplorerMessageBox::warning(dialogParent, Tx::tr("Criar Atalho"), Tx::tr("Atalhos só podem ser criados em pastas deste computador."));
            return false;
        }
        QPointer<ShortcutDialog> dlg = new ShortcutDialog(QString::fromUtf8(local.get()), dialogParent);
        const bool ok = dlg->exec() == QDialog::Accepted;
        if(dlg) delete dlg.data();
        return ok;
    }
    }
    return false;
}

// ---- "Criar Atalho" ---------------------------------------------------------------------------------------------------------------------
namespace {
// "C:" or "http:" ... a scheme of two letters or more ("~/a:b" and "/x:y" are paths).
bool hasRemoteScheme(const QString& text, QString* local) {
    static const QRegularExpression scheme(QStringLiteral("^([A-Za-z][A-Za-z0-9+.-]+):"));
    const auto m = scheme.match(text);
    if(!m.hasMatch()) return false;
    if(m.captured(1).compare(QLatin1String("file"), Qt::CaseInsensitive) == 0) {
        const QUrl url(text);
        if(url.isValid() && (url.host().isEmpty() || url.host() == QLatin1String("localhost"))) { *local = url.path(); return false; }
    }
    return true;
}

QString resolveTarget(const QString& dir, QString text, bool* remote) {
    *remote = false;
    text = text.trimmed();
    if(text.size() >= 2 && text.startsWith(QLatin1Char('"')) && text.endsWith(QLatin1Char('"'))) text = text.mid(1, text.size() - 2).trimmed();
    if(text.isEmpty()) return QString();
    QString local;
    if(hasRemoteScheme(text, &local)) { *remote = true; return text; }
    if(!local.isEmpty()) text = local;
    if(text == QLatin1String("~")) text = QDir::homePath();
    else if(text.startsWith(QLatin1String("~/"))) text = QDir::homePath() + text.mid(1);
    if(!text.startsWith(QLatin1Char('/'))) text = dir + QLatin1Char('/') + text;
    return QDir::cleanPath(text);
}

bool existsNoFollow(const QString& path) {
    struct stat st;
    return ::lstat(QFile::encodeName(path).constData(), &st) == 0;
}
}  // namespace

QString suggestedShortcutName(const QString& target) {
    bool remote = false;
    const QString path = resolveTarget(QDir::rootPath(), target, &remote);
    if(remote || path.isEmpty()) return QString();
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? QString() : name;
}

ShortcutProblem createShortcut(const QString& dir, const QString& target, const QString& name, QString* created, QString* resolved) {
    bool remote = false;
    const QString path = resolveTarget(dir, target, &remote);
    if(resolved) *resolved = path;
    if(path.isEmpty()) return ShortcutProblem::EmptyTarget;
    if(remote) return ShortcutProblem::RemoteTarget;   // nothing is fetched, launched or written for an internet address
    if(!existsNoFollow(path)) return ShortcutProblem::MissingTarget;
    const QString base = name.trimmed().isEmpty() ? suggestedShortcutName(path) : name.trimmed();
    if(R::nameProblem(base.toUtf8()) != R::NameProblem::None) return ShortcutProblem::BadName;
    const QByteArray to = QFile::encodeName(path);
    for(int n = 1; n < 10000; ++n) {
        const QString linkName = R::numberedName(base, QString(), n);
        if(R::nameProblem(linkName.toUtf8()) != R::NameProblem::None) return ShortcutProblem::BadName;
        const QString linkPath = dir + QLatin1Char('/') + linkName;
        // symlink(2) never follows nor replaces an existing entry (EEXIST, a dangling link included): the next number is tried.
        if(::symlink(to.constData(), QFile::encodeName(linkPath).constData()) == 0) {
            if(created) *created = linkPath;
            return ShortcutProblem::None;
        }
        if(errno != EEXIST) return ShortcutProblem::Failed;
    }
    return ShortcutProblem::Failed;
}

#ifdef EXPLORER_TEST_HOOKS
void ShortcutDialog::setBrowseHookForTests(std::function<QString()> hook) { browseHook() = std::move(hook); }
#endif

ShortcutDialog::ShortcutDialog(const QString& dir, QWidget* parent) : QDialog(parent), dir_(dir) {
    setObjectName(QStringLiteral("explorerShortcutDialog"));
    setWindowTitle(Tx::tr("Criar Atalho"));
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(Tx::tr("Para qual item você deseja criar um atalho?"), this);
    intro->setObjectName(QStringLiteral("explorerShortcutIntro"));
    QFont f = intro->font();
    f.setPointSizeF(f.pointSizeF() * 1.25);
    intro->setFont(f);
    layout->addWidget(intro);
    auto* help = new QLabel(Tx::tr("Este assistente ajuda a criar atalhos para arquivos ou pastas, locais ou da rede."), this);
    help->setWordWrap(true);
    layout->addWidget(help);
    layout->addSpacing(8);
    auto* targetLabel = new QLabel(Tx::tr("&Digite o local do item:"), this);
    layout->addWidget(targetLabel);
    auto* row = new QHBoxLayout;
    target_ = new QLineEdit(this);
    target_->setObjectName(QStringLiteral("explorerShortcutTarget"));
    target_->setMinimumWidth(320);
    targetLabel->setBuddy(target_);
    auto* browse = new QPushButton(Tx::tr("P&rocurar..."), this);
    browse->setObjectName(QStringLiteral("explorerShortcutBrowse"));
    browse->setAutoDefault(false);
    row->addWidget(target_, 1);
    row->addWidget(browse);
    layout->addLayout(row);
    layout->addSpacing(8);
    auto* nameLabel = new QLabel(Tx::tr("Digite um &nome para este atalho:"), this);
    layout->addWidget(nameLabel);
    name_ = new QLineEdit(this);
    name_->setObjectName(QStringLiteral("explorerShortcutName"));
    nameLabel->setBuddy(name_);
    layout->addWidget(name_);
    layout->addStretch(1);
    auto* buttons = new QDialogButtonBox(this);
    finish_ = buttons->addButton(Tx::tr("&Concluir"), QDialogButtonBox::AcceptRole);
    finish_->setObjectName(QStringLiteral("explorerShortcutFinish"));
    finish_->setDefault(true);
    auto* cancel = buttons->addButton(Tx::tr("Cancelar"), QDialogButtonBox::RejectRole);
    cancel->setObjectName(QStringLiteral("explorerShortcutCancel"));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &ShortcutDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ShortcutDialog::reject);
    connect(browse, &QPushButton::clicked, this, &ShortcutDialog::browse);
    // The name follows the target until the user types one of their own (Windows suggests the target's name on its second page).
    connect(target_, &QLineEdit::textChanged, this, [this](const QString& text) {
        if(!nameEdited_) { const QSignalBlocker block(name_); name_->setText(suggestedShortcutName(text)); }
    });
    connect(name_, &QLineEdit::textEdited, this, [this] { nameEdited_ = !name_->text().isEmpty(); });
    target_->setFocus();
}

void ShortcutDialog::browse() {
    QString chosen;
#ifdef EXPLORER_TEST_HOOKS
    if(browseHook()) chosen = browseHook()();
    else
#endif
        chosen = ExplorerFileDialog::getOpenFileName(this, Tx::tr("Procurar"), dir_);
    if(!chosen.isEmpty()) target_->setText(chosen);
}

void ShortcutDialog::accept() {
    QString resolved;
    const ShortcutProblem problem = createShortcut(dir_, target_->text(), name_->text(), &created_, &resolved);
    QString text;
    switch(problem) {
    case ShortcutProblem::None: QDialog::accept(); return;
    case ShortcutProblem::EmptyTarget: text = Tx::tr("Digite o local do item para o qual o atalho vai apontar."); break;
    case ShortcutProblem::RemoteTarget: text = Tx::tr("Endereços da internet não podem ser usados como destino de um atalho. Digite o local de um arquivo ou pasta deste computador."); break;
    case ShortcutProblem::MissingTarget: text = Tx::tr("Não foi possível encontrar o arquivo \"%1\". Verifique se o local foi digitado corretamente.").arg(resolved); break;
    case ShortcutProblem::BadName: text = Tx::tr("O nome do atalho não é válido. Digite um nome sem \"/\"."); break;
    case ShortcutProblem::Failed: text = Tx::tr("Não foi possível criar o atalho: %1").arg(QString::fromLocal8Bit(strerror(errno))); break;
    }
    created_.clear();
    ExplorerMessageBox::warning(this, Tx::tr("Criar Atalho"), text);
    (problem == ShortcutProblem::BadName ? name_ : target_)->setFocus();
}

}  // namespace ExplorerNewMenu
}  // namespace PCManFM
