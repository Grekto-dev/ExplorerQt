// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorericontheme.h"
#include "application.h"
#include "explorericons.h"
#include "explorerlanguage.h"
#include "explorermessagebox.h"
#include "settings.h"
#include "explorerwindowsicondownload.h"
#include "explorerwindowsicons.h"
#include <QDialog>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLabel>
#include <QPointer>
#include <QGuiApplication>
#include <QProgressBar>
#include <QSettings>
#include <QStyleHints>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace PCManFM {
namespace {
int g_perFileMs = 30000, g_totalMs = 180000;
bool g_busy = false;

// The 400 ms input shield of the delete boxes: a key that reaches the box in its first 400 ms (Esc excepted: it answers Cancel, the safe
// answer) is dropped, together with the shortcuts, so a stray Enter / Space cannot start a download.
class DisclaimerShield final : public QObject {
public:
    explicit DisclaimerShield(QWidget* box) : box_(box) { clock_.start(); }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(!box_) return false;
        const QEvent::Type type = event->type();
        if(type == QEvent::Show && watched == box_) { clock_.restart(); return false; }
        if(type != QEvent::KeyPress && type != QEvent::KeyRelease && type != QEvent::Shortcut) return false;
        if(clock_.hasExpired(ExplorerIconTheme::kInputShieldMs)) return false;
        const auto* w = qobject_cast<QWidget*>(watched);
        if(!w || !(w == box_ || box_->isAncestorOf(w))) return false;
        if(type != QEvent::Shortcut && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) return false;
        return true;
    }
private:
    QPointer<QWidget> box_;
    QElapsedTimer clock_;
};

class DownloadDialog final : public QDialog {
public:
    explicit DownloadDialog(QWidget* parent) : QDialog(parent) {
        setObjectName(QStringLiteral("windowsIconsDownload"));
        setWindowTitle(ExplorerIconTheme::tr("Usar ícones do Windows"));
        setModal(true);
        auto* layout = new QVBoxLayout(this);
        label_ = new QLabel(ExplorerIconTheme::tr("Baixando os ícones…"), this);
        label_->setObjectName(QStringLiteral("windowsIconsProgressLabel"));
        label_->setMinimumWidth(320);
        bar_ = new QProgressBar(this);
        bar_->setObjectName(QStringLiteral("windowsIconsProgress"));
        bar_->setRange(0, qMax(1, downloader_.filesTotal()));
        bar_->setValue(0);
        cancel_ = new QPushButton(ExplorerIconTheme::tr("Cancelar"), this);
        cancel_->setObjectName(QStringLiteral("windowsIconsCancel"));
        cancel_->setAutoDefault(true);
        cancel_->setDefault(true);
        layout->addWidget(label_);
        layout->addWidget(bar_);
        layout->addWidget(cancel_, 0, Qt::AlignRight);
        connect(cancel_, &QPushButton::clicked, this, [this] { reject(); });
        downloader_.setTimeouts(g_perFileMs, g_totalMs);
        connect(&downloader_, &WindowsIconDownloader::progress, this, [this](int done, int total) {
            bar_->setRange(0, qMax(1, total));
            bar_->setValue(done);
            label_->setText(done >= total ? ExplorerIconTheme::tr("Verificando e aplicando os ícones…") : ExplorerIconTheme::tr("Baixando os ícones… (%1 de %2)").arg(done + 1).arg(total));
            cancel_->setEnabled(done < total);   // once everything is verified the files are being installed: no half-state to cancel into
        });
        connect(&downloader_, &WindowsIconDownloader::finished, this, [this](WindowsIconDownloader::Result) { QTimer::singleShot(0, this, [this] { QDialog::done(Accepted); }); });
    }
    WindowsIconDownloader::Result run() {
        downloader_.start();
        if(downloader_.running()) exec();
        return downloader_.result();
    }
    const WindowsIconDownloader& downloader() const { return downloader_; }
    void reject() override {
        if(downloader_.running()) { downloader_.cancel(); return; }   // finished(Cancelled) closes the window
        QDialog::reject();
    }
    void closeEvent(QCloseEvent* event) override {
        if(downloader_.running()) { downloader_.cancel(); event->ignore(); return; }
        QDialog::closeEvent(event);
    }
private:
    WindowsIconDownloader downloader_;
    QLabel* label_ = nullptr;
    QProgressBar* bar_ = nullptr;
    QPushButton* cancel_ = nullptr;
};

void showFailure(QWidget* parent, const QString& text) {
    ExplorerMessageBox::warning(parent, ExplorerIconTheme::tr("Usar ícones do Windows"), text + QStringLiteral("\n\n") + ExplorerIconTheme::tr("O tema Fluent continua em uso."));
}
}   // namespace

ExplorerIconTheme* ExplorerIconTheme::instance() {
    static ExplorerIconTheme* hub = new ExplorerIconTheme;
    return hub;
}

QString ExplorerIconTheme::disclaimerTitle() { return tr("Usar ícones do Windows"); }
QString ExplorerIconTheme::disclaimerText() { return tr("Os ícones do Windows serão baixados agora da internet. Leia antes de continuar."); }
QString ExplorerIconTheme::disclaimerDetails() {
    const WindowsIcons::Manifest& m = WindowsIcons::manifest();
    const QString repo = m.repository.isEmpty() ? QStringLiteral("https://github.com/HaydenReeve/WindowsIcons") : m.repository;
    return tr("• Os ícones são propriedade da Microsoft. Eles NÃO fazem parte deste software e não são distribuídos por ele.\n"
              "• Serão baixados de um repositório de terceiros (%1, versão %2), que não declara licença e não tem relação com este projeto nem com a Microsoft.\n"
              "• O uso é por sua conta e risco e apenas para uso pessoal. Verifique se é permitido pelos termos da Microsoft e pela lei do seu país.\n"
              "• Nada sobre você é enviado; só os arquivos de ícones são baixados.\n"
              "• Você pode voltar ao tema Fluent e apagar os ícones baixados quando quiser.").arg(repo, m.commit.left(7));
}
QString ExplorerIconTheme::windowsNote() { return tr("Os ícones do Windows são baixados após sua confirmação."); }
QString ExplorerIconTheme::removeButtonText() { return tr("Remover ícones baixados"); }
QString ExplorerIconTheme::preferDownloadedText() { return tr("Preferir os ícones baixados"); }
QString ExplorerIconTheme::preferDownloadedNote() { return tr("No tema Windows, usa os ícones baixados no lugar dos desenhos do ExplorerQt. Desmarcado, os baixados só aparecem onde não há desenho próprio."); }
QString ExplorerIconTheme::comboFluentText() { return tr("Fluent (padrão)"); }
QString ExplorerIconTheme::comboWindowsText() { return tr("Windows"); }

void ExplorerIconTheme::setTimeoutsForTesting(int perFileMs, int totalMs) { g_perFileMs = perFileMs; g_totalMs = totalMs; }

ExplorerMessageBox* ExplorerIconTheme::createDisclaimer(QWidget* parent) {
    auto* box = new ExplorerMessageBox(parent);
    box->setObjectName(QStringLiteral("windowsIconsDisclaimer"));
    box->setProfile(ExplorerMessageBoxSpec::Profile::Confirm);
    box->setSeverity(ExplorerMessageBox::Severity::Warning);
    box->setTitle(disclaimerTitle());
    box->setTextFormat(Qt::PlainText);
    box->setText(disclaimerText());
    box->setInformativeText(disclaimerDetails());
    box->addButton(tr("&Baixar e usar"), ExplorerMessageBoxSpec::Role::Accept, kBoxDownload);
    box->addButton(tr("Cancelar"), ExplorerMessageBoxSpec::Role::Reject, kBoxCancel);
    box->setDefaultButton(kBoxCancel);   // Enter on a box opened by accident never downloads
    box->setEscapeButton(kBoxCancel);    // Esc, the X and Alt+F4
    return box;
}

bool ExplorerIconTheme::windowsActive() { return ExplorerIcons::windowsSetActive(); }

namespace {
// One value of [Appearance] of the profile's settings.conf, read only; invalid when nothing is saved.
QVariant savedAppearance(const QStringList& arguments, const QString& key) {
    const QString file = Settings::profileDir(ExplorerLanguage::profileFromArguments(arguments), true) + QStringLiteral("/settings.conf");
    if(!QFileInfo(file).isFile()) return {};   // nothing saved (a fifo must never be opened, a folder cannot be read)
    QSettings settings(file, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Appearance"));
    return settings.value(key);
}
}   // namespace

bool ExplorerIconTheme::savedWindowsChoice(const QStringList& arguments) {
    return savedAppearance(arguments, QStringLiteral("IconTheme")).toString().trimmed().compare(QStringLiteral("windows"), Qt::CaseInsensitive) == 0;
}

bool ExplorerIconTheme::applyForDialog(const QStringList& arguments, QString* why) {
    const QString env = qEnvironmentVariable("EXPLORER_ICON_SET").trimmed().toLower();
    const bool saved = savedWindowsChoice(arguments);
    bool windows = false;
    if(env != QLatin1String("fluent") && (saved || env == QLatin1String("windows"))) {
        windows = WindowsIcons::loadReadOnly(why);   // false: Fluent
    }
    ExplorerIcons::setWindowsSetPreferred(saved && windows);
    ExplorerIcons::setDownloadedIconsPreferred(savedAppearance(arguments, QStringLiteral("PreferDownloadedIcons")).toBool());
    ExplorerIcons::installTheme();
    if(auto* hints = QGuiApplication::styleHints()) {
        QObject::connect(hints, &QStyleHints::colorSchemeChanged, qApp, [] { ExplorerIcons::installTheme(); });   // as Application::init does
    }
    return ExplorerIcons::windowsSetActive();
}

bool ExplorerIconTheme::hasDownloaded() {
    return QFileInfo::exists(WindowsIcons::cacheRoot()) || QFileInfo(WindowsIcons::cacheRoot()).isSymLink();
}

void ExplorerIconTheme::useFluent() {
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) app->setWindowsIconTheme(false);
}

bool ExplorerIconTheme::removeDownloaded() {
    useFluent();
    const bool removed = WindowsIcons::removeCache();
    Q_EMIT instance()->changed();   // both settings pages re-read "files on disk" now that they are gone
    return removed;
}

bool ExplorerIconTheme::requestWindows(QWidget* parent) {
    auto* app = qobject_cast<Application*>(QCoreApplication::instance());
    if(!app || windowsActive()) return windowsActive();
    if(g_busy) return false;
    g_busy = true;
    QWidget* top = parent ? parent->window() : nullptr;
    bool accepted = false;
    {
        QPointer<ExplorerMessageBox> box = createDisclaimer(top);
        DisclaimerShield shield(box);
        qApp->installEventFilter(&shield);
        accepted = box->exec() == kBoxDownload;
        qApp->removeEventFilter(&shield);
        if(box) delete box;
    }
    bool applied = false;
    if(accepted) {
        QString text;
        if(WindowsIcons::cacheState() != WindowsIcons::CacheState::Valid) {
            DownloadDialog dialog(top);
            const auto result = dialog.run();
            if(result != WindowsIconDownloader::Result::Ok) {
                if(result != WindowsIconDownloader::Result::Cancelled) text = WindowsIconDownloader::messageFor(result, dialog.downloader().failedPath(), dialog.downloader().detail());
                else text = QString();
                accepted = false;
                if(!text.isEmpty()) showFailure(top, text);
            }
        }
        if(accepted) {
            QString why;
            if(WindowsIcons::load(&why)) { app->setWindowsIconTheme(true); applied = windowsActive(); }
            else showFailure(top, tr("Os ícones baixados não passaram na verificação e foram apagados (%1).").arg(why));
        }
    }
    g_busy = false;
    Q_EMIT instance()->changed();
    return applied;
}

}   // namespace PCManFM
