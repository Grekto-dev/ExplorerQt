// SPDX-License-Identifier: GPL-2.0-or-later
// Context-menu editor window (offscreen): reorder by buttons and by drag and drop, add/remove, standard entries protected, undo/redo,
// apply, restore, export/import with confirmation, geometry, light/dark.
#include "explorermenueditor.h"
#include "explorermenustore.h"
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QAbstractScrollArea>
#include <QPalette>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScopedPointer>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTabBar>
#include <QTest>
#include <QWindow>
#include <fcntl.h>
#include <sys/stat.h>
#include <QTreeWidget>

namespace EMC = PCManFM::ExplorerMenuConfig;
namespace Store = PCManFM::ExplorerMenuStore;
using PCManFM::ExplorerMenuEditor;
using PCManFM::ExplorerMenuImportDialog;
using EMC::Config;
using EMC::Entry;
using EMC::Kind;
using EMC::Surface;

namespace {
QString S(const char* s) { return QString::fromUtf8(s); }

template<class T> T* child(QWidget* w, const char* name) {
    T* c = w->findChild<T*>(QString::fromLatin1(name));
    if(!c) qWarning("missing widget %s", name);
    return c;
}
QStringList rootBuiltinIds(const Config& c, Surface s = Surface::Item) {
    QStringList l;
    for(const auto& e : c.layout(s)) if(e.kind == Kind::Builtin) l << e.id;
    return l;
}
QStringList allBuiltinIds(Surface s) {
    QStringList l;
    for(const auto& b : EMC::builtinCatalog()) if(b.surface == s) l << QString::fromLatin1(b.id);
    return l;
}
QStringList order(const Config& c, Surface s = Surface::Item) {
    QStringList l;
    for(const auto& e : c.layout(s)) l << e.id;
    return l;
}
int indexOfId(const Config& c, const QString& id, Surface s = Surface::Item) { return order(c, s).indexOf(id); }
const Entry* findIn(const QList<Entry>& l, const QString& id) {
    for(const auto& e : l) { if(e.id == id) return &e; if(const Entry* c = findIn(e.children, id)) return c; }
    return nullptr;
}
void edit(QLineEdit* le, const QString& text) { le->setText(text); QMetaObject::invokeMethod(le, "editingFinished", Qt::DirectConnection); }
void editArgs(QPlainTextEdit* te, const QString& text) {
    te->setPlainText(text);
    QFocusEvent out(QEvent::FocusOut);
    QApplication::sendEvent(te, &out);
}
}  // namespace

class TstMenuEditor : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QScopedPointer<ExplorerMenuEditor> ed_;
    QString storePath() const { return dir_.path() + QStringLiteral("/config/context-menu.json"); }
    void open(const Config* seed = nullptr) {
        ed_.reset();
        Store::setFilePathOverride(storePath());
        if(seed) QVERIFY(Store::setCurrent(*seed));
        ed_.reset(new ExplorerMenuEditor(nullptr));
        ed_->setAttribute(Qt::WA_DeleteOnClose, false);
        ed_->show();
        QVERIFY(QTest::qWaitForWindowExposed(ed_.data()));
    }
    QPushButton* btn(const char* name) { return child<QPushButton>(ed_.data(), name); }
    QTreeWidget* tree() { return child<QTreeWidget>(ed_.data(), "menuEditorTree"); }
    QTreeWidgetItem* itemOf(const QString& id) {
        for(QTreeWidgetItemIterator it(tree()); *it; ++it) if((*it)->data(0, Qt::UserRole).toString() == id) return *it;
        return nullptr;
    }
    QStringList treeOrder() {
        QStringList l;
        for(QTreeWidgetItemIterator it(tree()); *it; ++it) l << (*it)->data(0, Qt::UserRole).toString();
        return l;
    }
    QString addValidCustom(const QString& label = S("Meu comando")) {
        const QString id = ed_->addEntry(false);
        edit(child<QLineEdit>(ed_.data(), "menuEditorLabel"), label);
        edit(child<QLineEdit>(ed_.data(), "menuEditorProgram"), S("/bin/true"));
        return id;
    }
private Q_SLOTS:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        ExplorerMenuEditor::setConfirmHandler([](QWidget*, const QString&, const QString&) { return true; });
    }
    void init() { QDir(dir_.path() + QStringLiteral("/config")).removeRecursively(); }
    void cleanup() { ed_.reset(); Store::setFilePathOverride(QString()); }

    // L3: the editor's configuration and the fingerprint that later detects another writer must come from the SAME read of the file. The cache
    // of the store is keyed by size + mtime, so a write that keeps both (same-length content, mtime put back) is the deterministic form of "the
    // file changed between the two reads": the editor used to show the cached text while registering the NEW file as what it had read, and the
    // next Apply overwrote it without the conflict question.
    void theEditorShowsTheFileItFingerprinted() {
        Store::setFilePathOverride(storePath());
        const auto cfgWith = [](const char* id, const char* label) {
            Config c = EMC::defaultConfig();
            Entry e; e.id = S(id); e.kind = Kind::Custom; e.label = S(label); e.command.program = S("/bin/true");
            c.item.push_back(e);
            return c;
        };
        QVERIFY(Store::setCurrent(cfgWith("custom.aaaa", "Alfa")));   // the store has now read (and cached) this very file
        const QString path = storePath();
        struct stat st;
        QVERIFY(::stat(QFile::encodeName(path).constData(), &st) == 0);
        const QByteArray other = EMC::toJson(cfgWith("custom.bbbb", "Beta"));
        { QFile f(path); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(qint64(other.size()), f.size()); }
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); QCOMPARE(f.write(other), qint64(other.size())); }
        const struct timespec times[2] = {st.st_atim, st.st_mtim};
        QVERIFY(::utimensat(AT_FDCWD, QFile::encodeName(path).constData(), times, 0) == 0);   // same size, same mtime: the cache cannot tell
        ed_.reset(new ExplorerMenuEditor(nullptr));
        ed_->setAttribute(Qt::WA_DeleteOnClose, false);
        QVERIFY2(order(ed_->config()).contains(S("custom.bbbb")) && !order(ed_->config()).contains(S("custom.aaaa")),
                 qPrintable(order(ed_->config()).join(QLatin1Char(' ')) + QStringLiteral(": the editor shows text that is not the file it fingerprinted")));
    }

    // ---- presentation -----------------------------------------------------------------------------------------------------------
    void opensWithEveryStandardEntryLockedAndNothingToApply() {
        open();
        QCOMPARE(ed_->config(), EMC::defaultConfig());
        QVERIFY(!ed_->dirty());
        QVERIFY(!btn("menuEditorApply")->isEnabled());
        QVERIFY(ed_->problems().isEmpty());
        int builtins = 0;
        for(QTreeWidgetItemIterator it(tree()); *it; ++it)
            if((*it)->data(0, Qt::UserRole + 1).toInt() == int(Kind::Builtin)) { ++builtins; QVERIFY2(!(*it)->icon(0).isNull(), "a standard entry shows its padlock"); }
        QCOMPARE(builtins, allBuiltinIds(Surface::Item).size());
        QVERIFY(!ed_->isModal());   // an independent, non-modal window
        QVERIFY(!ed_->parentWidget());
        QVERIFY(ed_->windowFlags() & Qt::FramelessWindowHint);
        QVERIFY(ed_->minimumSizeHint().width() >= 700);
    }
    void standardEntriesCannotBeRemovedOrEdited() {
        open();
        QVERIFY(ed_->selectEntry(S("open")));
        QVERIFY(!btn("menuEditorRemove")->isEnabled());
        QVERIFY(!btn("menuEditorDuplicate")->isEnabled());
        QVERIFY(!ed_->removeSelected());
        QCOMPARE(ed_->config(), EMC::defaultConfig());
        QVERIFY(!child<QLineEdit>(ed_.data(), "menuEditorLabel")->isVisible());   // nothing to rename
        // every standard entry, one by one
        for(const QString& id : allBuiltinIds(Surface::Item)) {
            QVERIFY(ed_->selectEntry(id));
            QVERIFY2(!ed_->removeSelected(), qPrintable(id));
            QVERIFY(ed_->duplicateSelected().isEmpty());
        }
        QCOMPARE(rootBuiltinIds(ed_->config()), allBuiltinIds(Surface::Item));
        QVERIFY(!ed_->canUndo());   // nothing was changed
    }

    // ---- reorder ----------------------------------------------------------------------------------------------------------------
    void buttonsMoveStandardEntries() {
        open();
        QVERIFY(ed_->selectEntry(S("properties")));
        const int before = indexOfId(ed_->config(), S("properties"));
        QVERIFY(btn("menuEditorUp")->isEnabled());
        btn("menuEditorUp")->click();
        QCOMPARE(indexOfId(ed_->config(), S("properties")), before - 1);
        QVERIFY(ed_->dirty());
        QVERIFY(btn("menuEditorApply")->isEnabled());
        QCOMPARE(ed_->selectedId(), S("properties"));
        btn("menuEditorDown")->click();
        QCOMPARE(indexOfId(ed_->config(), S("properties")), before);
        QCOMPARE(treeOrder(), order(ed_->config()));
        // first/last positions disable the arrows
        QVERIFY(ed_->selectEntry(order(ed_->config()).first()));
        QVERIFY(!btn("menuEditorUp")->isEnabled());
        QVERIFY(ed_->selectEntry(order(ed_->config()).last()));
        QVERIFY(!btn("menuEditorDown")->isEnabled());
        QCOMPARE(rootBuiltinIds(ed_->config()), allBuiltinIds(Surface::Item));
    }
    void keyboardShortcutsMoveAndUndo() {
        open();
        QVERIFY(ed_->selectEntry(S("rename")));
        tree()->setFocus();
        const int before = indexOfId(ed_->config(), S("rename"));
        QTest::keyClick(tree(), Qt::Key_Up, Qt::AltModifier);
        QCOMPARE(indexOfId(ed_->config(), S("rename")), before - 1);
        QTest::keyClick(tree(), Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(indexOfId(ed_->config(), S("rename")), before);
        QTest::keyClick(tree(), Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(indexOfId(ed_->config(), S("rename")), before - 1);
    }
    void dragAndDropMovesWithTheModelRules() {
        open();
        QTreeWidget* t = tree();
        const QString submenu = [&] { ed_->selectEntry(S("properties")); return ed_->addEntry(true); }();   // a custom submenu after Properties
        QVERIFY(!submenu.isEmpty());
        t->scrollToTop();
        QCoreApplication::processEvents();
        auto* view = static_cast<PCManFM::ExplorerMenuTree*>(t);
        // 1. a standard entry dropped ABOVE another one
        QTreeWidgetItem* target = itemOf(S("open"));
        QRect r = t->visualRect(t->indexFromItem(target));
        QVERIFY(view->simulateDrop(S("copy"), QPoint(r.center().x(), r.top())));
        QCOMPARE(indexOfId(ed_->config(), S("copy")) + 1, indexOfId(ed_->config(), S("open")));
        // 2. dropped BELOW another one
        target = itemOf(S("properties"));
        r = t->visualRect(t->indexFromItem(target));
        QVERIFY(view->simulateDrop(S("open"), QPoint(r.center().x(), r.bottom())));
        QCOMPARE(indexOfId(ed_->config(), S("open")), indexOfId(ed_->config(), S("properties")) + 1);
        // 3. a standard entry dropped ON a submenu is refused: it never leaves the root
        const Config before = ed_->config();
        target = itemOf(submenu);
        r = t->visualRect(t->indexFromItem(target));
        view->simulateDrop(S("rename"), r.center());
        QCOMPARE(ed_->config(), before);
        QVERIFY(findIn(ed_->config().item, S("rename")) != nullptr);
        { QStringList got = rootBuiltinIds(ed_->config()), want = allBuiltinIds(Surface::Item); got.sort(); want.sort(); QCOMPARE(got, want); }   // reordered, never lost
        // 4. a custom entry dropped ON the submenu goes inside it
        const QString custom = addValidCustom();
        target = itemOf(submenu);
        r = t->visualRect(t->indexFromItem(target));
        QVERIFY(view->simulateDrop(custom, r.center()));
        const Entry* sub = findIn(ed_->config().item, submenu);
        QVERIFY(sub && sub->children.size() == 1 && sub->children.first().id == custom);
        QCOMPARE(treeOrder(), [&] { QStringList l; std::function<void(const QList<Entry>&)> w = [&](const QList<Entry>& x) { for(const auto& e : x) { l << e.id; w(e.children); } }; w(ed_->config().item); return l; }());
        // 5. the drag reaches the undo stack as ONE step
        ed_->undo();
        QVERIFY(findIn(ed_->config().item, submenu)->children.isEmpty());
    }
    void moveEntryRefusesBadMoves() {
        open();
        const QString sub = ed_->addEntry(true);
        QVERIFY(!ed_->moveEntry(S("copy"), sub, 0));                 // standard entry into a submenu
        QVERIFY(!ed_->moveEntry(sub, sub, 0));                       // into itself
        const QString child = ed_->addChildEntry();
        QVERIFY(!child.isEmpty());
        QVERIFY(!ed_->moveEntry(sub, child, 0));                     // a submenu into its own child (not a submenu anyway)
        QVERIFY(!ed_->moveEntry(S("nonexistent"), QString(), 0));
        QVERIFY(!ed_->moveEntry(child, S("nonexistent"), 0));
        QCOMPARE(rootBuiltinIds(ed_->config()), allBuiltinIds(Surface::Item));
    }
    void indentOutdentAndDepthLimit() {
        open();
        const QString a = ed_->addEntry(true);
        const QString b = ed_->addEntry(false);       // after a, selected
        edit(child<QLineEdit>(ed_.data(), "menuEditorProgram"), S("/bin/true"));
        QVERIFY(btn("menuEditorIndent")->isEnabled());
        QVERIFY(ed_->indent());                       // b goes into a
        QCOMPARE(findIn(ed_->config().item, a)->children.size(), 1);
        QVERIFY(btn("menuEditorOutdent")->isEnabled());
        QVERIFY(ed_->outdent());
        QVERIFY(findIn(ed_->config().item, a)->children.isEmpty());
        QCOMPARE(indexOfId(ed_->config(), b), indexOfId(ed_->config(), a) + 1);
        // nest submenus to the limit: a (level 1) > s2 (2) > s3 (3); a fourth level is refused
        const QString s2 = ed_->addEntry(true);
        QVERIFY(ed_->moveEntry(s2, a, 0));
        const QString s3 = ed_->addEntry(true);
        QVERIFY(ed_->moveEntry(s3, s2, 0));
        const QString s4 = ed_->addEntry(true);
        QVERIFY(!ed_->moveEntry(s4, s3, 0));              // would be level 4
        QVERIFY(ed_->moveEntry(s4, s2, 0));               // level 3 is fine
        // a submenu that already carries two levels cannot go into a level-2 submenu
        QVERIFY(!ed_->moveEntry(a, s3, 0));
        ed_->selectEntry(s3);
        ed_->addChildEntry();
        edit(child<QLineEdit>(ed_.data(), "menuEditorProgram"), S("/bin/true"));
        QVERIFY2(EMC::validate(ed_->config()).isEmpty(), qPrintable(ed_->problems().join(S("; "))));
        QCOMPARE(rootBuiltinIds(ed_->config()), allBuiltinIds(Surface::Item));
    }

    // ---- add / edit / remove ----------------------------------------------------------------------------------------------------
    void aNewEntryBlocksApplyUntilItHasACommand() {
        open();
        const QString id = ed_->addEntry(false);
        QVERIFY(!ed_->problems().isEmpty());
        QVERIFY(!btn("menuEditorApply")->isEnabled());
        QVERIFY(!btn("menuEditorOk")->isEnabled());
        QVERIFY(!ed_->apply());
        QVERIFY(!QFile::exists(storePath()));
        QVERIFY(child<QLabel>(ed_.data(), "menuEditorError")->text().contains(QStringLiteral("programa"), Qt::CaseInsensitive));
        edit(child<QLineEdit>(ed_.data(), "menuEditorProgram"), S("/bin/true"));
        QVERIFY(ed_->problems().isEmpty());
        QVERIFY(btn("menuEditorApply")->isEnabled());
        QVERIFY(findIn(ed_->config().item, id));
    }
    void panelEditsReachTheModelAndAreValidatedLive() {
        open();
        const QString id = addValidCustom(S("Converter para &PNG"));
        edit(child<QLineEdit>(ed_.data(), "menuEditorIcon"), S("image-x-generic"));
        editArgs(child<QPlainTextEdit>(ed_.data(), "menuEditorArgs"), S("%f\n--out=%d/saida %n\nliteral;$(x)"));
        edit(child<QLineEdit>(ed_.data(), "menuEditorWorkDir"), S("%d"));
        child<QCheckBox>(ed_.data(), "menuEditorTerminal")->setChecked(true);
        child<QCheckBox>(ed_.data(), "menuEditorWait")->setChecked(true);
        child<QCheckBox>(ed_.data(), "menuEditorTypeFolder")->setChecked(false);
        child<QCheckBox>(ed_.data(), "menuEditorTypeDrive")->setChecked(false);
        edit(child<QLineEdit>(ed_.data(), "menuEditorInclude"), S("*.jpg; *.png ;image/*"));
        edit(child<QLineEdit>(ed_.data(), "menuEditorExclude"), S("*.tmp"));
        child<QSpinBox>(ed_.data(), "menuEditorMin")->setValue(2);
        child<QSpinBox>(ed_.data(), "menuEditorMax")->setValue(9);
        child<QCheckBox>(ed_.data(), "menuEditorModern")->setChecked(false);
        const Entry* e = findIn(ed_->config().item, id);
        QVERIFY(e);
        QCOMPARE(e->label, S("Converter para &PNG"));
        QCOMPARE(e->icon, S("image-x-generic"));
        QCOMPARE(e->command.program, S("/bin/true"));
        QCOMPARE(e->command.args, (QStringList{S("%f"), S("--out=%d/saida %n"), S("literal;$(x)")}));
        QCOMPARE(e->command.workDir, S("%d"));
        QVERIFY(e->command.inTerminal && e->command.wait && !e->command.useShell);
        QCOMPARE(e->filter.types, (QStringList{S("file")}));
        QCOMPARE(e->filter.include, (QStringList{S("*.jpg"), S("*.png"), S("image/*")}));
        QCOMPARE(e->filter.exclude, (QStringList{S("*.tmp")}));
        QCOMPARE(e->filter.minSelected, 2);
        QCOMPARE(e->filter.maxSelected, 9);
        QVERIFY(e->filter.classic && !e->filter.modern);
        QVERIFY(ed_->problems().isEmpty());
        // an invalid placeholder is flagged at once, in the panel and on the row, and blocks Apply
        editArgs(child<QPlainTextEdit>(ed_.data(), "menuEditorArgs"), S("%z"));
        QVERIFY(!ed_->problems().isEmpty());
        QVERIFY(child<QLabel>(ed_.data(), "menuEditorError")->text().contains(S("%z")));
        QVERIFY(itemOf(id)->text(1).contains(S("⚠")));
        QVERIFY(!btn("menuEditorApply")->isEnabled());
        // the shell option shows its warning
        child<QCheckBox>(ed_.data(), "menuEditorShell")->setChecked(true);
        QVERIFY(child<QLabel>(ed_.data(), "menuEditorWarning")->isVisible());
        QVERIFY(findIn(ed_->config().item, id)->command.useShell);
    }
    void argumentTextRoundTripsEscapes() {
        const QStringList args{S("a b"), S("with\nnewline"), S("back\\slash"), S("trailing\\"), S(""), S("x"), S("日本"), S("\\n literal")};
        QCOMPARE(ExplorerMenuEditor::textToArgs(ExplorerMenuEditor::argsToText(args)), args);
        QCOMPARE(ExplorerMenuEditor::textToArgs(S("a\nb\n\n")), (QStringList{S("a"), S("b")}));
        QCOMPARE(ExplorerMenuEditor::textToArgs(QString()), QStringList());
    }
    void submenusChildrenSeparatorsDuplicateAndRemove() {
        open();
        const QString sub = ed_->addEntry(true);
        edit(child<QLineEdit>(ed_.data(), "menuEditorLabel"), S("Mais ações"));
        QVERIFY(btn("menuEditorAddChild")->isEnabled());
        const QString c1 = ed_->addChildEntry();
        edit(child<QLineEdit>(ed_.data(), "menuEditorLabel"), S("Filho"));
        edit(child<QLineEdit>(ed_.data(), "menuEditorProgram"), S("/bin/true"));
        const QString sep = ed_->addSeparator();   // inside the submenu, after c1
        QCOMPARE(findIn(ed_->config().item, sub)->children.size(), 2);
        QCOMPARE(findIn(ed_->config().item, sub)->children.at(1).id, sep);
        ed_->selectEntry(sub);
        const QString copy = ed_->duplicateSelected();
        QVERIFY(!copy.isEmpty() && copy != sub);
        const Entry* dupe = findIn(ed_->config().item, copy);
        QCOMPARE(dupe->children.size(), 2);
        QVERIFY(dupe->children.first().id != c1);   // every id renewed
        QVERIFY(dupe->label.contains(S("cópia")));
        QVERIFY(EMC::validate(ed_->config()).isEmpty() || !ed_->problems().isEmpty());
        // remove the copy: one step, selection moves on, standard entries intact
        ed_->selectEntry(copy);
        QVERIFY(ed_->removeSelected());
        QVERIFY(!findIn(ed_->config().item, copy));
        QCOMPARE(rootBuiltinIds(ed_->config()), allBuiltinIds(Surface::Item));
    }
    void backgroundSurfaceHasItsOwnTreeAndTypes() {
        open();
        ed_->setSurface(Surface::Background);
        QCOMPARE(treeOrder(), order(EMC::defaultConfig(), Surface::Background));
        const QString id = addValidCustom(S("No fundo"));
        QVERIFY(findIn(ed_->config().background, id));
        QVERIFY(!findIn(ed_->config().item, id));
        QVERIFY(child<QCheckBox>(ed_.data(), "menuEditorTypeBackground")->isVisible());
        QVERIFY(!child<QCheckBox>(ed_.data(), "menuEditorTypeFile")->isVisible());
        QVERIFY(ed_->apply());
        QCOMPARE(EMC::countCustom(Store::current()), 1);
        QVERIFY(findIn(Store::current().background, id));
    }

    // ---- history / apply / restore -----------------------------------------------------------------------------------------------
    void undoRedoCoverEveryKindOfChange() {
        open();
        const Config start = ed_->config();
        ed_->selectEntry(S("copy"));
        ed_->moveUp();
        const Config moved = ed_->config();
        const QString id = addValidCustom();
        const Config added = ed_->config();
        QVERIFY(btn("menuEditorUndo")->isEnabled());
        ed_->undo();   // label/program edits are steps of their own
        ed_->undo();
        ed_->undo();
        QCOMPARE(ed_->config(), moved);
        ed_->undo();
        QCOMPARE(ed_->config(), start);
        QVERIFY(!btn("menuEditorUndo")->isEnabled());
        QVERIFY(!ed_->dirty());
        ed_->redo();
        QCOMPARE(ed_->config(), moved);
        QVERIFY(btn("menuEditorRedo")->isEnabled());
        ed_->redo(); ed_->redo(); ed_->redo();
        QCOMPARE(ed_->config(), added);
        QVERIFY(!btn("menuEditorRedo")->isEnabled());
        // a new change after an undo drops the redo branch
        ed_->undo();
        ed_->selectEntry(S("paste"));
        ed_->moveDown();
        QVERIFY(!ed_->canRedo());
        Q_UNUSED(id);
    }
    void applyWritesTheFileAndCancelDiscards() {
        open();
        ed_->selectEntry(S("properties"));
        ed_->moveUp();
        const QString id = addValidCustom(S("Persistido"));
        QVERIFY(ed_->apply());
        QVERIFY(QFile::exists(storePath()));
        QVERIFY(!ed_->dirty());
        const Config stored = Store::load(storePath()).config;
        QCOMPARE(stored, ed_->config());
        QVERIFY(findIn(stored.item, id));
        QVERIFY(Store::isCustomized());
        // a second window reads what the first applied
        ed_.reset(new ExplorerMenuEditor(nullptr));
        ed_->setAttribute(Qt::WA_DeleteOnClose, false);
        QCOMPARE(ed_->config(), stored);
        // an unapplied change is thrown away by Cancel (confirmed by the handler)
        ed_->selectEntry(S("open"));
        ed_->moveDown();
        QVERIFY(ed_->dirty());
        ed_->show();
        btn("menuEditorCancel")->click();
        QVERIFY(!ed_->isVisible());
        QCOMPARE(Store::current(), stored);
    }
    void cancelAsksBeforeDiscardingAndCanBeRefused() {
        open();
        ed_->selectEntry(S("copy"));
        ed_->moveUp();
        int asked = 0;
        ExplorerMenuEditor::setConfirmHandler([&](QWidget*, const QString&, const QString&) { ++asked; return false; });
        btn("menuEditorCancel")->click();
        QCOMPARE(asked, 1);
        QVERIFY(ed_->isVisible());
        QVERIFY(ed_->dirty());
        ExplorerMenuEditor::setConfirmHandler([](QWidget*, const QString&, const QString&) { return true; });
    }
    void okAppliesAndCloses() {
        open();
        addValidCustom(S("Via OK"));
        btn("menuEditorOk")->click();
        QVERIFY(!ed_->isVisible());
        QCOMPARE(EMC::countCustom(Store::current()), 1);
    }
    void restoreDefaultsAsksAndIsUndoable() {
        Config seed = EMC::defaultConfig();
        std::reverse(seed.item.begin(), seed.item.end());
        Entry e; e.id = S("custom.k"); e.kind = Kind::Custom; e.label = S("K"); e.command.program = S("true");
        seed.item.push_back(e);
        open(&seed);
        QCOMPARE(EMC::countCustom(ed_->config()), 1);
        int asked = 0;
        ExplorerMenuEditor::setConfirmHandler([&](QWidget*, const QString&, const QString&) { ++asked; return false; });
        btn("menuEditorRestore")->click();
        QCOMPARE(asked, 1);
        QCOMPARE(EMC::countCustom(ed_->config()), 1);   // refused: untouched
        ExplorerMenuEditor::setConfirmHandler([&](QWidget*, const QString&, const QString&) { ++asked; return true; });
        btn("menuEditorRestore")->click();
        QCOMPARE(ed_->config(), EMC::defaultConfig());
        QVERIFY(ed_->dirty());                                      // not applied yet
        QVERIFY(Store::isCustomized());
        ed_->undo();
        QCOMPARE(EMC::countCustom(ed_->config()), 1);
        ExplorerMenuEditor::setConfirmHandler([](QWidget*, const QString&, const QString&) { return true; });
    }

    // ---- export / import ---------------------------------------------------------------------------------------------------------
    void exportWritesJsonOfTheWorkingCopyWithBothScopes() {
        open();
        const QString id = addValidCustom(S("Exportável"));
        const QString all = dir_.path() + QStringLiteral("/all.json"), custom = dir_.path() + QStringLiteral("/custom.json");
        QVERIFY(ed_->exportTo(all, EMC::ExportScope::All));
        QVERIFY(ed_->exportTo(custom, EMC::ExportScope::CustomOnly));
        QFile fa(all), fc(custom);
        QVERIFY(fa.open(QIODevice::ReadOnly) && fc.open(QIODevice::ReadOnly));
        const auto pa = EMC::parseJson(fa.readAll()), pc = EMC::parseJson(fc.readAll());
        QVERIFY(pa.ok() && pc.ok());
        QCOMPARE(rootBuiltinIds(pa.config), allBuiltinIds(Surface::Item));
        QVERIFY(rootBuiltinIds(pc.config).isEmpty());
        QVERIFY(findIn(pa.config.item, id) && findIn(pc.config.item, id));
        QString error;
        QVERIFY(!ed_->exportTo(dir_.path() + QStringLiteral("/no/such/dir/x.json"), EMC::ExportScope::All, &error));
        QVERIFY(!error.isEmpty());
    }
    void importShowsEveryCommandAndNeedsAcknowledgement() {
        open();
        const QString proof = dir_.path() + QStringLiteral("/PROOF");
        Config incoming = EMC::defaultConfig();
        Entry danger; danger.id = S("custom.danger"); danger.kind = Kind::Custom; danger.label = S("Perigoso");
        danger.command.program = S("touch \"") + proof + S("\""); danger.command.useShell = true;
        Entry plain; plain.id = S("custom.plain"); plain.kind = Kind::Custom; plain.label = S("Simples");
        plain.command.program = S("/usr/bin/touch"); plain.command.args = {proof};
        Entry sub; sub.id = S("custom.sub"); sub.kind = Kind::Submenu; sub.label = S("Grupo"); sub.children = {plain};
        incoming.item.push_back(danger);
        incoming.item.push_back(sub);
        const QString file = dir_.path() + QStringLiteral("/in.json");
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(incoming)); }
        const Config before = ed_->config();
        ExplorerMenuImportDialog* dlg = ed_->importFile(file);
        QVERIFY(dlg);
        QVERIFY(dlg->needsAcknowledgement());
        QCOMPARE(dlg->commandTree()->topLevelItemCount(), 2);
        QVERIFY(dlg->commandTree()->topLevelItem(0)->text(2).contains(S("touch")));
        QVERIFY(dlg->commandTree()->topLevelItem(0)->text(2).contains(S("SHELL")));
        QVERIFY(dlg->commandTree()->topLevelItem(1)->text(0).contains(S("/children/")));
        QVERIFY(dlg->summary().contains(S("usam o shell")));
        QVERIFY(child<QLabel>(dlg, "menuEditorImportAlert")->text().contains(S("ATENÇÃO")));
        // the button stays off until the user acknowledges
        QVERIFY(!dlg->importButton()->isEnabled());
        QCOMPARE(ed_->config(), before);                               // nothing changed yet
        dlg->understood()->setChecked(true);
        QVERIFY(dlg->importButton()->isEnabled());
        QVERIFY(child<QAbstractButton>(dlg, "menuEditorImportMerge")->isChecked());   // merge by default
        dlg->importButton()->click();
        QVERIFY(findIn(ed_->config().item, S("custom.danger")));
        QVERIFY(findIn(ed_->config().item, S("custom.plain")));
        QCOMPARE(rootBuiltinIds(ed_->config()), allBuiltinIds(Surface::Item));
        QVERIFY(ed_->dirty());
        QVERIFY(!QFile::exists(proof));                                // importing runs nothing
        QVERIFY(!QFile::exists(storePath()));                          // and writes nothing before Apply
        ed_->undo();
        QCOMPARE(ed_->config(), before);
    }
    void importWithoutCommandsNeedsNoAcknowledgementAndReplaceTakesTheFileOrder() {
        open();
        addValidCustom(S("Antiga"));
        Config incoming = EMC::defaultConfig();
        std::reverse(incoming.item.begin(), incoming.item.end());
        const QString file = dir_.path() + QStringLiteral("/order.json");
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(incoming)); }
        ExplorerMenuImportDialog* dlg = ed_->importFile(file);
        QVERIFY(dlg);
        QVERIFY(!dlg->needsAcknowledgement());
        QVERIFY(dlg->importButton()->isEnabled());
        child<QAbstractButton>(dlg, "menuEditorImportReplace")->click();
        dlg->importButton()->click();
        QCOMPARE(EMC::countCustom(ed_->config()), 0);
        QStringList want = allBuiltinIds(Surface::Item);
        std::reverse(want.begin(), want.end());
        QCOMPARE(rootBuiltinIds(ed_->config()), want);
    }
    void cancellingTheReviewChangesNothing() {
        open();
        const Config before = ed_->config();
        Config incoming = EMC::defaultConfig();
        Entry e; e.id = S("custom.x"); e.kind = Kind::Custom; e.label = S("X"); e.command.program = S("true");
        incoming.item.push_back(e);
        const QString file = dir_.path() + QStringLiteral("/c.json");
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(incoming)); }
        ExplorerMenuImportDialog* dlg = ed_->importFile(file);
        QVERIFY(dlg);
        dlg->understood()->setChecked(true);
        child<QPushButton>(dlg, "menuEditorImportCancel")->click();
        QCOMPARE(ed_->config(), before);
        QVERIFY(!ed_->dirty());
    }
    void badFilesAreRefusedWithErrorsByPath() {
        open();
        const Config before = ed_->config();
        const auto write = [&](const char* name, const QByteArray& data) { const QString p = dir_.path() + QStringLiteral("/") + QString::fromLatin1(name); QFile f(p); f.open(QIODevice::WriteOnly); f.write(data); return p; };
        QVERIFY(!ed_->importFile(write("a.json", "{ nope")));
        QVERIFY(!ed_->importFile(write("b.json", "{\"schemaVersion\":7,\"menus\":{}}")));
        QVERIFY(!ed_->importFile(write("c.json", R"({"schemaVersion":1,"menus":{"item":[{"id":"custom.a","type":"custom","label":"A","command":{"program":"","args":["%q"]}}]}})")));
        QVERIFY(!ed_->importFile(write("d.json", QByteArray(int(EMC::kMaxFileBytes) + 10, ' '))));
        QVERIFY(!ed_->importFile(dir_.path() + QStringLiteral("/does-not-exist.json")));
        // the error list names the offending path
        QPlainTextEdit* list = nullptr;
        for(QWidget* w : QApplication::topLevelWidgets()) if(!list) list = w->findChild<QPlainTextEdit*>(QStringLiteral("menuEditorImportErrorList"));
        for(QWidget* w : ed_->findChildren<QWidget*>(QStringLiteral("menuEditorImportErrors"))) if(!list) list = w->findChild<QPlainTextEdit*>(QStringLiteral("menuEditorImportErrorList"));
        QVERIFY(list);
        QCOMPARE(ed_->config(), before);
        QVERIFY(!ed_->dirty());
        for(auto* d : ed_->findChildren<QDialog*>(QStringLiteral("menuEditorImportErrors"))) d->close();
    }

    // ---- window ------------------------------------------------------------------------------------------------------------------

    // ---- security review: what the user is asked to confirm must be the whole truth ---------------------------------------------
    void importReviewShowsTheWholeCommandNotJustItsEnds() {
        open();
        const QString payload = S("PAYLOAD-HIDDEN-IN-THE-MIDDLE;touch /tmp/never");
        const QString longArg = QString(1900, QLatin1Char('A')) + payload + QString(1900, QLatin1Char('B'));   // 3.8k characters: a column would elide the middle
        Config incoming = EMC::defaultConfig();
        Entry big; big.id = S("custom.big"); big.kind = Kind::Custom; big.label = S("Inocente");
        big.command.program = S("/usr/bin/printf"); big.command.args = {S("--"), longArg, S("naïve café"), S("line1\nline2")};
        big.filter.include = {S("*.png"), S("image/*")}; big.filter.exclude = {S("*.tmp")}; big.filter.minSelected = 2;
        Entry interp; interp.id = S("custom.interp"); interp.kind = Kind::Custom; interp.label = S("Script");
        interp.command.program = S("python3"); interp.command.args = {S("-c"), S("import os")};
        incoming.item.push_back(big);
        incoming.item.push_back(interp);
        const QString file = dir_.path() + QStringLiteral("/review.json");
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(incoming)); }
        ExplorerMenuImportDialog* dlg = ed_->importFile(file);
        QVERIFY(dlg);
        auto* pane = child<QPlainTextEdit>(dlg, "menuEditorImportDetail");
        QVERIFY2(pane, "the review has no panel with the whole command");
        QVERIFY(pane->isReadOnly());
        QCOMPARE(pane->lineWrapMode(), QPlainTextEdit::WidgetWidth);                  // long lines wrap, they are not cut or elided
        const QString text = pane->toPlainText();
        QVERIFY2(text.contains(payload), "the hidden middle of a long argument is not shown");
        QVERIFY2(text.contains(longArg), "the long argument is not shown in full");
        QVERIFY(text.contains(S("naïve café")));
        QVERIFY2(text.contains(S("line1\\nline2")), "a line break inside an argument must be visible as an escape");
        QVERIFY(text.contains(S("*.png")) && text.contains(S("image/*")) && text.contains(S("*.tmp")));   // the filters are part of what is confirmed
        QVERIFY(text.contains(S("python3")));
        // the list row is elided in the middle by the column, so what could hide there is announced at its start
        const QString row0 = dlg->commandTree()->topLevelItem(0)->text(2);
        QVERIFY2(row0.startsWith(S("[LINHA LONGA]")) && row0.contains(S("[NÃO ASCII]")), qPrintable(row0.left(60)));
        // the interpreter running inline code is flagged like a shell, in the list and in the panel
        QVERIFY(dlg->commandTree()->topLevelItem(1)->text(2).contains(S("SHELL")));
        QVERIFY(text.contains(S("[SHELL]")));
        // highlights: non-ASCII characters, the escape, and the long line
        int nonAscii = 0, escapes = 0, longLines = 0;
        for(const QTextEdit::ExtraSelection& sel : pane->extraSelections()) {
            const QString chosen = sel.cursor.selectedText();
            const QString kind = sel.format.property(QTextFormat::UserProperty).toString();
            if(kind == S("nonascii")) { ++nonAscii; QVERIFY(!chosen.isEmpty() && chosen.at(0).unicode() > 0x7f); }
            else if(kind == S("escape")) ++escapes;
            else if(kind == S("long")) ++longLines;
        }
        QVERIFY2(nonAscii >= 2, qPrintable(QString::number(nonAscii)));   // ï, é (and the other accent)
        QVERIFY2(escapes >= 1, qPrintable(QString::number(escapes)));
        QVERIFY2(longLines >= 1, qPrintable(QString::number(longLines)));
        // selecting a row of the list brings its section into view
        dlg->commandTree()->setCurrentItem(dlg->commandTree()->topLevelItem(1));
        QVERIFY(pane->textCursor().position() > 0);
        dlg->reject();
    }
    void importOfAFileWithABidiLabelIsRefusedWithItsPointer() {
        open();
        Config incoming = EMC::defaultConfig();
        Entry e; e.id = S("custom.bidi"); e.kind = Kind::Custom; e.label = S("Abrir\u202E nigeb"); e.command.program = S("/bin/true");
        incoming.item.push_back(e);
        const QString file = dir_.path() + QStringLiteral("/bidi.json");
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(incoming)); }
        QVERIFY(!ed_->importFile(file));
        auto* list = ed_->findChild<QPlainTextEdit*>(QStringLiteral("menuEditorImportErrorList"));
        QVERIFY(list);
        QVERIFY2(list->toPlainText().contains(S("/menus/item/")) && list->toPlainText().contains(S("/label")), qPrintable(list->toPlainText()));
    }
    void anEditorOpenedBeforeTheModalDialogIsReparentedWhenTheDialogReopens() {
        // 1st use: opened from a plain window (independent). Then Folder Options (application-modal) opens again and the user clicks
        // «Personalizar…» again: the SAME editor is raised, and it must take input although it was created with no transient parent.
        QWidget plain;
        plain.show();
        auto* editor = ExplorerMenuEditor::showFor(&plain);
        QVERIFY(editor && !editor->windowHandle()->transientParent());
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        QDialog dlg;
        dlg.setWindowModality(Qt::ApplicationModal);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        auto* again = ExplorerMenuEditor::showFor(&dlg);
        QCOMPARE(again, editor);
        QVERIFY(editor->windowHandle()->transientParent());
        QCOMPARE(editor->windowHandle()->transientParent(), dlg.windowHandle());
        auto* surfaces = editor->findChild<QTabBar*>(QStringLiteral("menuEditorSurfaces"));
        QVERIFY(surfaces);
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(1).center());
        QTRY_COMPARE(surfaces->currentIndex(), 1);                                    // a real click reaches the editor
        dlg.accept();
        QCoreApplication::processEvents();
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(0).center());
        QTRY_COMPARE(surfaces->currentIndex(), 0);                                    // and it is independent again
        editor->close();
    }
    void aFileChangedBehindTheEditorIsNotOverwrittenSilently() {
        Config base = EMC::defaultConfig();
        open(&base);
        const QString mine = addValidCustom(S("Minha"));
        // another window/process applies a different configuration meanwhile
        Config theirs = EMC::defaultConfig();
        Entry t; t.id = S("custom.theirs"); t.kind = Kind::Custom; t.label = S("Deles"); t.command.program = S("/bin/true");
        theirs.item.push_back(t);
        QString error;
        QVERIFY(Store::save(storePath(), theirs, &error));
        const QByteArray theirBytes = [&] { QFile f(storePath()); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        int asked = 0;
        auto choice = ExplorerMenuEditor::Conflict::Cancel;
        ExplorerMenuEditor::setConflictHandler([&](QWidget*) { ++asked; return choice; });
        // Cancel: nothing is written, the edits stay
        QVERIFY(!ed_->apply());
        QCOMPARE(asked, 1);
        QVERIFY(QFile(storePath()).exists());
        { QFile f(storePath()); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), theirBytes); }
        QVERIFY(findIn(ed_->config().item, mine));
        QVERIFY(ed_->dirty());
        // Recarregar: the window takes what is on disk and drops its edits
        choice = ExplorerMenuEditor::Conflict::Reload;
        QVERIFY(!ed_->apply());
        QCOMPARE(asked, 2);
        QVERIFY(findIn(ed_->config().item, S("custom.theirs")));
        QVERIFY(!findIn(ed_->config().item, mine));
        QVERIFY(!ed_->dirty());
        // once reloaded the next Apply is not a conflict
        const QString again = addValidCustom(S("De novo"));
        QVERIFY(ed_->apply());
        QCOMPARE(asked, 2);
        QVERIFY(findIn(Store::load(storePath()).config.item, again));
        // Sobrescrever: it is applied over the other change
        QVERIFY(Store::save(storePath(), theirs, &error));
        const QString third = addValidCustom(S("Terceira"));
        choice = ExplorerMenuEditor::Conflict::Overwrite;
        QVERIFY(ed_->apply());
        QCOMPARE(asked, 3);
        QVERIFY(findIn(Store::load(storePath()).config.item, third));
        ExplorerMenuEditor::setConflictHandler({});
    }
    void geometryIsRememberedBetweenOpenings() {
        open();
        ed_->resize(781, 563);
        QCoreApplication::processEvents();
        const QSize size = ed_->size();
        ed_->close();
        open();
        QCOMPARE(ed_->size(), size);
        // and it can shrink to the minimum but no further
        ed_->resize(100, 100);
        QCoreApplication::processEvents();
        QVERIFY(ed_->width() >= ed_->minimumSizeHint().width());
        QVERIFY(ed_->height() >= ed_->minimumSizeHint().height());
    }
    void openedFromAModalDialogItIsNotBlockedAndOutlivesIt() {
        // Folder Options is application-modal: a plain top-level window would open dead behind it, so the editor is a TRANSIENT window of the
        // dialog (exempt from the block) but never a QObject child of it: a child shared the dialog's style-sheet proxy and crashed the
        // application when the dialog was dismissed...
        QDialog owner;
        owner.setWindowModality(Qt::ApplicationModal);
        owner.show();
        QVERIFY(QTest::qWaitForWindowExposed(&owner));
        auto* editor = ExplorerMenuEditor::showFor(&owner);
        QVERIFY(editor);
        QVERIFY(!editor->parentWidget());
        QVERIFY(editor->windowHandle());
        QCOMPARE(editor->windowHandle()->transientParent(), owner.windowHandle());
        QVERIFY(editor->isVisible());
        QCOMPARE(editor->windowModality(), Qt::NonModal);
        QPointer<ExplorerMenuEditor> guard(editor);
        QVERIFY(QTest::qWaitForWindowExposed(editor));
        // ...and it takes real input while the modal dialog is up
        auto* surfaces = editor->findChild<QTabBar*>(QStringLiteral("menuEditorSurfaces"));
        QVERIFY(surfaces);
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(1).center());
        QTRY_COMPARE(surfaces->currentIndex(), 1);
        // dismissing the dialog (and deleting it) leaves the editor open, still editable, and nothing dangles
        owner.accept();
        QCoreApplication::processEvents();
        QVERIFY(guard);
        QVERIFY(guard->isVisible());
        QTest::mouseClick(surfaces, Qt::LeftButton, {}, surfaces->tabRect(0).center());
        QTRY_COMPARE(surfaces->currentIndex(), 0);
        guard->close();
        QTRY_VERIFY(!guard);
        // opened from a non-modal widget: independent from the start
        QWidget plain;
        plain.show();
        auto* e2 = ExplorerMenuEditor::showFor(&plain);
        QVERIFY(!e2->parentWidget());
        QVERIFY(!e2->windowHandle()->transientParent());
        e2->close();
    }
    void windowFitsAndPaintsInBothSchemes() {
        for(bool dark : {false, true}) {
            QPalette p = QApplication::palette();
            if(dark) { p.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); p.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0)); p.setColor(QPalette::Base, QColor(0x1f, 0x1f, 0x1f)); p.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0)); }
            QApplication::setPalette(p);
            Config seed = EMC::defaultConfig();
            Entry e; e.id = S("custom.k"); e.kind = Kind::Custom; e.label = S("Entrada de teste"); e.command.program = S("/bin/true");
            seed.item.insert(3, e);
            open(&seed);
            ed_->selectEntry(S("custom.k"));
            QCoreApplication::processEvents();
            const QImage img = ed_->grab().toImage();
            QVERIFY(!img.isNull());
            // the body colour follows the scheme (centre-left pixel of the footer margin)
            const QColor c = img.pixelColor(img.width() / 2, img.height() - 3);
            if(dark) QVERIFY2(c.lightness() < 90, qPrintable(c.name())); else QVERIFY2(c.lightness() > 200, qPrintable(c.name()));
            // everything laid out inside the window: no child sticks out of it
            for(auto* w : ed_->findChildren<QWidget*>()) {
                if(!w->isVisible() || w->window() != ed_.data()) continue;
                const QRect r(w->mapTo(ed_.data(), QPoint(0, 0)), w->size());
                if(qobject_cast<QTreeWidget*>(w->parentWidget()) || w->objectName().startsWith(QStringLiteral("qt_"))) continue;
                bool inScroll = false;
                for(QWidget* a = w->parentWidget(); a && a != ed_.data(); a = a->parentWidget()) inScroll = inScroll || qobject_cast<QAbstractScrollArea*>(a);
                if(inScroll) continue;   // content of a scroll area may legitimately be larger than its viewport
                QVERIFY2(ed_->rect().adjusted(-1, -1, 1, 1).contains(r), qPrintable(w->objectName() + S(" ") + QString::fromLatin1(w->metaObject()->className())));
            }
            ed_.reset();
            QApplication::setPalette(QPalette());
        }
    }
    void previewUsesTheSameEngineAsTheRealMenu() {
        Config seed = EMC::defaultConfig();
        Entry img; img.id = S("custom.img"); img.kind = Kind::Custom; img.label = S("Só imagens"); img.command.program = S("/bin/true");
        img.filter.include = {S("image/*")};
        Entry fld; fld.id = S("custom.fld"); fld.kind = Kind::Custom; fld.label = S("Só pastas"); fld.command.program = S("/bin/true"); fld.filter.types = {S("folder")};
        Entry sub; sub.id = S("custom.sub"); sub.kind = Kind::Submenu; sub.label = S("Grupo"); sub.children = {img};
        seed.item.push_back(img); seed.item.push_back(fld); seed.item.push_back(sub);
        open(&seed);
        auto* pv = child<QTreeWidget>(ed_.data(), "menuEditorPreview");
        const auto texts = [&] { QStringList l; for(QTreeWidgetItemIterator it(pv); *it; ++it) l << (*it)->text(0); return l; };
        QVERIFY(texts().contains(S("Abrir")));
        QVERIFY(!texts().contains(S("Só imagens")));       // exemplo.txt is not an image
        QVERIFY(!texts().contains(S("Só pastas")));
        edit(child<QLineEdit>(ed_.data(), "menuEditorPreviewName"), S("foto.png"));
        QVERIFY(texts().contains(S("Só imagens")));
        QVERIFY(texts().contains(S("Grupo  ▸")));
        auto* target = child<QComboBox>(ed_.data(), "menuEditorPreviewTarget");
        target->setCurrentIndex(1);   // Pasta
        QVERIFY(texts().contains(S("Só pastas")));
        QVERIFY(!texts().contains(S("Só imagens")));
        QVERIFY(texts().contains(S("Abrir no Terminal")));  // folders have it, files do not
        target->setCurrentIndex(0);
        QVERIFY(!texts().contains(S("Abrir no Terminal")));
        QVERIFY(!texts().contains(S("Extrair Tudo…")));   // not an archive: the sample name is a png
        edit(child<QLineEdit>(ed_.data(), "menuEditorPreviewName"), S("pacote.zip"));
        QVERIFY(texts().contains(S("Extrair Tudo…")));
        // a change in the working copy shows up at once
        ed_->selectEntry(S("custom.fld"));
        child<QCheckBox>(ed_.data(), "menuEditorTypeFile")->setChecked(true);
        target->setCurrentIndex(0);
        QVERIFY(texts().contains(S("Só pastas")));
    }
    // "Editar no editor de texto": its row of the list carries the option "only on compatible files" (on by default). Toggling it is an edit like any other
    // (undo, Apply), the preview follows at once, Apply writes the key and the menus read it; the other standard rows have no such box.
    void editorEntryHasTheOnlyCompatibleFilesOption() {
        open();   // no file: the factory menu
        auto* box = child<QCheckBox>(ed_.data(), "menuEditorEditorOnlyCompatible");
        QVERIFY(box);
        auto* pv = child<QTreeWidget>(ed_.data(), "menuEditorPreview");
        const auto previewHasEditor = [&] { for(QTreeWidgetItemIterator it(pv); *it; ++it) if((*it)->text(0) == S("Editar no editor de texto")) return true; return false; };
        QVERIFY(ed_->selectEntry(S("copyPath")));
        QVERIFY(box->isHidden());
        QVERIFY(ed_->selectEntry(S("editor")));
        QVERIFY(!box->isHidden());
        QVERIFY(box->isChecked());                      // default ON
        QVERIFY(!box->text().isEmpty());
        QVERIFY(!ed_->dirty());
        edit(child<QLineEdit>(ed_.data(), "menuEditorPreviewName"), S("foto.jpg"));
        QVERIFY2(!previewHasEditor(), "on: not on a photo");
        edit(child<QLineEdit>(ed_.data(), "menuEditorPreviewName"), S("dados.json"));
        QVERIFY2(previewHasEditor(), "on: JSON is text");
        edit(child<QLineEdit>(ed_.data(), "menuEditorPreviewName"), S("foto.jpg"));
        box->click();                                   // OFF
        QVERIFY(!box->isChecked());
        QVERIFY(ed_->dirty());
        QVERIFY(!EMC::editorOnlyCompatible(ed_->config()));
        QVERIFY2(previewHasEditor(), "off: every file");
        ed_->undo();
        QVERIFY(EMC::editorOnlyCompatible(ed_->config()));
        QVERIFY(box->isChecked());
        ed_->redo();
        QVERIFY(!box->isChecked());
        QVERIFY(ed_->apply());
        Store::invalidate();
        QVERIFY(!EMC::editorOnlyCompatible(Store::current()));
        { QFile f(storePath()); QVERIFY(f.open(QIODevice::ReadOnly)); QVERIFY(f.readAll().contains("\"onlyCompatibleFiles\": false")); }
        // a new window reads it back; Restore defaults turns it on again
        open();
        box = child<QCheckBox>(ed_.data(), "menuEditorEditorOnlyCompatible");
        QVERIFY(ed_->selectEntry(S("editor")));
        QVERIFY(!box->isChecked());
        ed_->restoreDefaults(true);
        QVERIFY(ed_->selectEntry(S("editor")));
        QVERIFY(box->isChecked());
        QVERIFY(ed_->apply());
        Store::invalidate();
        QVERIFY(EMC::editorOnlyCompatible(Store::current()));
        // the background surface has no editor entry and no box
        ed_->setSurface(Surface::Background);
        QVERIFY(box->isHidden());
    }
};

QTEST_MAIN(TstMenuEditor)
#include "tst_menueditor.moc"
