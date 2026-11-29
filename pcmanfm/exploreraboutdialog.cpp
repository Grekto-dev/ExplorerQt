// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "exploreraboutdialog.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorericons.h"
#include "explorerorigindata.h"

#include <QApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QGuiApplication>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QFontInfo>
#include <QFontMetrics>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

#ifndef EXPLORERQT_GIT_COMMIT
#define EXPLORERQT_GIT_COMMIT ""
#endif

namespace {

constexpr const char* kProjectUrl = "https://github.com/Grekto-dev/ExplorerQt";
constexpr const char* kPcmanfmUrl = "https://github.com/lxqt/pcmanfm-qt";
constexpr const char* kLibfmUrl = "https://github.com/lxqt/libfm-qt";
constexpr const char* kFluentUrl = "https://github.com/microsoft/fluentui-system-icons";
constexpr const char* kSelawikUrl = "https://github.com/microsoft/Selawik";
constexpr const char* kQtUrl = "https://www.qt.io";
constexpr const char* kGplUrl = "https://www.gnu.org/licenses/old-licenses/gpl-2.0.html";

QString esc(const QString& s) { return s.toHtmlEscaped(); }
QString num(qlonglong n) { return QLocale().toString(n); }
QString pct(double v) { return QLocale().toString(v, 'f', 1); }
QString link(const char* url) { return QStringLiteral("<a href=\"%1\">%1</a>").arg(QLatin1String(url)); }

double channel(double c) { return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double luminance(const QColor& c) { return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF()); }

QString css(const QColor& text, const QColor& linkColor) {
    return QStringLiteral("body { color:%1; } a { color:%2; text-decoration:underline; } h3 { margin-top:14px; margin-bottom:2px; } p { margin-top:5px; margin-bottom:5px; } "
                          "td { padding:2px 14px 2px 0; } ul { margin-top:2px; margin-bottom:2px; }")
        .arg(text.name(), linkColor.name());
}

}  // namespace

QList<QUrl> ExplorerAboutDialog::allowedLinks() {
    QList<QUrl> urls;
    for(const char* u : {kProjectUrl, kPcmanfmUrl, kLibfmUrl, kFluentUrl, kSelawikUrl, kQtUrl, kGplUrl}) urls << QUrl(QString::fromLatin1(u));
    return urls;
}

bool ExplorerAboutDialog::isAllowedLink(const QUrl& url) {
    return url.scheme() == QLatin1String("https") && allowedLinks().contains(url);
}

double ExplorerAboutDialog::contrastRatio(const QColor& a, const QColor& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

QColor ExplorerAboutDialog::readableLink(const QColor& preferred, const QColor& background, double minRatio) {
    QColor c = preferred.toRgb();
    const bool towardsWhite = luminance(background) < 0.4;
    for(int i = 0; i < 40 && contrastRatio(c, background) < minRatio; ++i)
        c = towardsWhite ? c.lighter(108) : c.darker(108);
    return c;
}

QString ExplorerAboutDialog::buildCommit() { return QString::fromLatin1(EXPLORERQT_GIT_COMMIT); }

QString ExplorerAboutDialog::pageHtml(Page page, const QColor& text, const QColor& linkColor) {
    using namespace ExplorerOriginData;
    QString h = QStringLiteral("<html><head><style>%1</style></head><body>").arg(css(text, linkColor));
    switch(page) {
    case PageAbout: {
        h += QStringLiteral("<p>%1</p>").arg(tr("O ExplorerQt é um projeto independente: não tem afiliação, patrocínio nem aprovação da Microsoft. «Windows» e «Explorer» são marcas da Microsoft Corporation, citadas aqui só para dizer qual aparência o programa imita."));
        h += QStringLiteral("<p>%1</p>").arg(tr("Ele não se registra como gerenciador padrão de pastas, não instala serviços e não inicia junto com a sessão."));
        h += QStringLiteral("<table>");
        h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(tr("Versão"), esc(QCoreApplication::applicationVersion()));
        if(!buildCommit().isEmpty()) h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(tr("Commit"), esc(buildCommit()));
        h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(tr("Qt (em uso)"), esc(QString::fromLatin1(qVersion())));
        h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(tr("Página do projeto"), link(kProjectUrl));
        h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>").arg(tr("Projeto original"), link(kPcmanfmUrl));
        h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr></table>").arg(tr("Biblioteca"), link(kLibfmUrl));
        h += QStringLiteral("<h3>%1</h3><p>%2</p>").arg(tr("Ícones do Windows"),
            tr("Os ícones do Windows não fazem parte do ExplorerQt e não vão em nenhum pacote. O tema «Windows» das Preferências só os baixa, no seu computador e depois de um aviso que você aceita (cerca de 40 arquivos .ico de um repositório de terceiros). Nesse tema, o que não foi baixado é desenhado com ícones do próprio projeto, feitos à mão sem copiar nada do Windows; o tema padrão usa só os ícones Fluent."));
        break;
    }
    case PageOrigin: {
        h += QStringLiteral("<h3>%1</h3>").arg(tr("De onde vem este código"));
        h += QStringLiteral("<p>%1</p>").arg(
            tr("O ExplorerQt é um derivado (fork) do PCManFM-Qt %1, o gerenciador de arquivos do projeto LXQt, e usa a libfm-qt como biblioteca. O PCManFM-Qt foi criado por Hong Jen Yee (PCMan) e é mantido pela equipe do LXQt, com código de tsujan, Alf Gaida, Luís Pereira, Jerome Leclanche, Palo Kisa e de muitas outras pessoas: o histórico do git até a base registra %2 nomes de autor distintos (veja também o arquivo AUTHORS).")
                .arg(esc(QString::fromLatin1(kBaseTag)), num(kUpstreamAuthorNames)));
        h += QStringLiteral("<h3>%1</h3>").arg(tr("Quanto mudou (medido)"));
        h += QStringLiteral("<p>%1</p>").arg(
            tr("No código do aplicativo (arquivos .cpp, .h e .ui de pcmanfm/; ferramenta tools/origin_stats.py, git blame -w -M -C, medido no commit %1 tendo como base o commit %2 do PCManFM-Qt %3): hoje são %4 linhas em %5 arquivos. %6 % delas são novas e %7 % ainda vêm do PCManFM-Qt. Do outro lado, %8 % das %9 linhas que o PCManFM-Qt tinha na base continuam no código.")
                .arg(esc(QString::fromLatin1(kMeasuredAt)), esc(QString::fromLatin1(kBaseCommit)), esc(QString::fromLatin1(kBaseTag)),
                     num(kHeadLines), num(kHeadFiles), pct(kPctNewLines), pct(kPctOriginalOfHead), pct(kPctBaseSurviving), num(kBaseLines)));
        h += QStringLiteral("<p>%1</p>").arg(
            tr("Só no que é compilado (%1 arquivos, %2 linhas), %3 % das linhas são novas. Há %4 arquivos novos, %5 arquivos do PCManFM-Qt reescritos em mais da metade, %6 removidos e %7 intactos. Além disso, %8 arquivos de teste (%9 linhas) e %10 entradas de CTest; o PCManFM-Qt não tinha testes automatizados.")
                .arg(num(kBuiltFiles), num(kBuiltLines), pct(kPctNewBuilt), num(kFilesNew), num(kFilesRewritten), num(kFilesRemoved), num(kFilesUnchanged),
                     num(kTestFiles), num(kTestLines), num(kCtestEntries)));
        h += QStringLiteral("<p>%1</p>").arg(tr("Em resumo: o ExplorerQt acrescentou muito mais código do que reescreveu. O método e os números exatos estão em docs/ORIGIN.md."));
        h += QStringLiteral("<h3>%1</h3>").arg(tr("libfm-qt"));
        h += QStringLiteral("<p>%1</p><ul>").arg(
            tr("A libfm-qt (LXQt, LGPL-2.1 ou posterior, versão 2.4.0) é usada como biblioteca, compilada com %1 patches locais (+%2 −%3 linhas):")
                .arg(num(kPatches), num(kPatchAdded), num(kPatchRemoved)));
        h += QStringLiteral("<li>%1</li>").arg(tr("0001: janela de progresso opcional, para o ExplorerQt mostrar a própria janela de cópia."));
        h += QStringLiteral("<li>%1</li>").arg(tr("0002: pausa cooperativa na cópia de um arquivo local."));
        h += QStringLiteral("<li>%1</li>").arg(tr("0003: segurança dos dados nas operações com arquivos (cópia por arquivo temporário, nada apagado que não seja nosso, erros mostrados)."));
        h += QStringLiteral("<li>%1</li>").arg(tr("0004: o painel lateral não trava na abertura quando a Lixeira não responde."));
        h += QStringLiteral("<li>%1</li></ul>").arg(tr("0005: os dados da biblioteca são achados a partir do próprio arquivo .so, para o pacote poder ser movido de lugar."));
        h += QStringLiteral("<h3>%1</h3>").arg(tr("Também usados"));
        h += QStringLiteral("<p>%1</p>").arg(
            tr("Qt 6 (LGPL-3.0) é a base da interface. O tema padrão usa os Fluent System Icons (MIT, Copyright Microsoft) e o programa embute a fonte Selawik (SIL OFL 1.1, Microsoft). Páginas: %1, %2, %3.")
                .arg(link(kQtUrl), link(kFluentUrl), link(kSelawikUrl)));
        h += QStringLiteral("<p>%1 %2<br/>%3 %4</p>").arg(tr("Projeto original:"), link(kPcmanfmUrl), tr("Biblioteca:"), link(kLibfmUrl));
        break;
    }
    case PageLicenses: {
        h += QStringLiteral("<h3>%1</h3><p>%2</p>").arg(tr("ExplorerQt"),
            tr("O ExplorerQt é software livre: você pode redistribuí-lo e modificá-lo sob os termos da Licença Pública Geral GNU (GPL) publicada pela Free Software Foundation, na versão 2 ou, a seu critério, qualquer versão posterior (GPL-2.0-or-later), como o PCManFM-Qt. O texto está no arquivo LICENSE e em %1.")
                .arg(link(kGplUrl)));
        h += QStringLiteral("<p>%1</p>").arg(tr("Este programa é distribuído na esperança de que seja útil, mas SEM NENHUMA GARANTIA; nem mesmo a garantia implícita de COMERCIALIZAÇÃO ou de ADEQUAÇÃO A UM PROPÓSITO PARTICULAR."));
        h += QStringLiteral("<h3>%1</h3><table>").arg(tr("Componentes"));
        const auto row = [&](const QString& name, const QString& licence, const QString& use) {
            h += QStringLiteral("<tr><td>%1</td><td>%2</td><td>%3</td></tr>").arg(esc(name), esc(licence), esc(use));
        };
        row(QStringLiteral("PCManFM-Qt (LXQt)"), QStringLiteral("GPL-2.0-or-later"), tr("código-base"));
        row(QStringLiteral("libfm-qt (LXQt)"), QStringLiteral("LGPL-2.1-or-later"), tr("biblioteca, com patches locais"));
        row(QStringLiteral("Qt 6"), QStringLiteral("LGPL-3.0-only"), tr("biblioteca, ligada dinamicamente"));
        row(QStringLiteral("Fluent System Icons"), QStringLiteral("MIT"), tr("ícones do tema padrão"));
        row(QStringLiteral("Selawik"), QStringLiteral("SIL OFL 1.1"), tr("fonte embutida"));
        row(QStringLiteral("ICU"), QStringLiteral("Unicode/ICU"), tr("vem junto com o Qt do pacote"));
        h += QStringLiteral("</table><p>%1</p>").arg(tr("Os textos completos e os avisos de terceiros estão em THIRD_PARTY_NOTICES.md (no pacote, em /usr/share/doc/explorerqt/)."));
        h += QStringLiteral("<h3>%1</h3><p>%2</p>").arg(tr("Marcas"),
            tr("Windows, Explorer, Segoe e Fluent são marcas ou nomes da Microsoft Corporation e pertencem a ela. O ExplorerQt é independente e não tem afiliação com a Microsoft."));
        break;
    }
    default: break;
    }
    return h + QStringLiteral("</body></html>");
}

ExplorerAboutDialog::ExplorerAboutDialog(QWidget* parent)
    : ExplorerFramedDialog(parent, tr("Sobre o ExplorerQt"), ExplorerFramedDialog::classicTheme()) {
    setObjectName(QStringLiteral("AboutDialog"));
    setFont(QApplication::font());
    // The dialog owns its look (the application's `QWidget { color }` sheet reaches a child window and beats a palette): light = the classic Win32
    // body with the skin's light controls, dark = the skin's dark dialog.
    followApp(ExplorerDialogSkin::styleSheetFor(false)
                  + QStringLiteral("QDialog#AboutDialog QLabel { color:#1b1b1b; background:transparent; }"
                                  "QDialog#AboutDialog QTabBar::tab:!selected { color:#55565a; }"),   // 6.0:1 on #f0f0f0 (the skin's dim grey is 4.3:1)
              QStringLiteral("QDialog#AboutDialog QLabel { background:transparent; }"));

    auto* root = new QVBoxLayout(client());
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(10);

    auto* head = new QHBoxLayout;
    head->setSpacing(14);
    auto* icon = new QLabel(client());
    icon_ = icon;
    icon->setObjectName(QStringLiteral("aboutIcon"));
    icon->setFixedSize(56, 56);
    icon->setAccessibleName(tr("Ícone do ExplorerQt"));
    head->addWidget(icon, 0, Qt::AlignTop);
    auto* names = new QVBoxLayout;
    names->setSpacing(2);
    auto* name = new QLabel(QStringLiteral("ExplorerQt"), client());
    name->setObjectName(QStringLiteral("aboutName"));
    QFont big = font();
    big.setBold(true);
    big.setPixelSize(std::max(18, int(QFontInfo(font()).pixelSize() * 1.9)));
    name->setFont(big);
    auto* version = new QLabel(buildCommit().isEmpty() ? tr("Versão %1").arg(QCoreApplication::applicationVersion())
                                                         : tr("Versão %1 (commit %2)").arg(QCoreApplication::applicationVersion(), buildCommit()), client());
    version->setObjectName(QStringLiteral("aboutVersion"));
    version->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* description = new QLabel(tr("Gerenciador de arquivos nativo para Linux com a interface do Explorador de Arquivos do Windows 11, construído em Qt Widgets."), client());
    description->setObjectName(QStringLiteral("aboutDescription"));
    description->setWordWrap(true);
    names->addWidget(name);
    names->addWidget(version);
    names->addWidget(description);
    head->addLayout(names, 1);
    root->addLayout(head);

    tabs_ = new QTabWidget(client());
    tabs_->setObjectName(QStringLiteral("aboutTabs"));
    tabs_->setDocumentMode(false);
    tabs_->tabBar()->setExpanding(false);
    tabs_->tabBar()->setUsesScrollButtons(false);
    const struct { Page page; const char* name; QString title; } pages[] = {
        {PageAbout, "aboutTab", tr("Sobre")}, {PageOrigin, "originTab", tr("Origem e créditos")}, {PageLicenses, "licensesTab", tr("Licenças")}};
    for(const auto& p : pages) {
        auto* b = new QTextBrowser(tabs_);
        b->setObjectName(QString::fromLatin1(p.name) + QStringLiteral("Text"));
        b->setOpenLinks(false);
        b->setOpenExternalLinks(false);
        b->setReadOnly(true);
        b->setFrameShape(QFrame::NoFrame);
        b->setTextInteractionFlags(Qt::TextBrowserInteraction);
        b->setAccessibleName(p.title);
        b->setMinimumHeight(fontMetrics().height() * 9);
        connect(b, &QTextBrowser::anchorClicked, this, &ExplorerAboutDialog::activateLink);
        browsers_[p.page] = b;
        tabs_->addTab(b, p.title);
        tabs_->widget(p.page)->setObjectName(QString::fromLatin1(p.name));
    }
    root->addWidget(tabs_, 1);

    auto* row = new QHBoxLayout;
    row->addStretch(1);
    auto* ok = new QPushButton(tr("OK"), client());
    ok->setObjectName(QStringLiteral("aboutOk"));
    ok->setDefault(true);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    row->addWidget(ok);
    root->addLayout(row);

    refreshPages();
    fitToLayout(std::max(620, fontMetrics().averageCharWidth() * 80));
    // A comfortable height for the text pages (the layout's own hint is the browsers' 192 px), still inside the screen.
    const QScreen* screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    const int maxH = screen ? int(screen->availableGeometry().height() * 0.9) - ExplorerDialogChrome::kTitleHeight - 1 : 600;
    setClientSize(QSize(clientSize().width(), std::min(maxH, std::max(clientSize().height(), fontMetrics().height() * 34))));
}

void ExplorerAboutDialog::refreshPages() {
    const QColor text = browsers_[PageAbout]->palette().color(QPalette::Text);
    const QColor base = browsers_[PageAbout]->palette().color(QPalette::Base);
    if(text == shownText_ && base == shownBase_) return;
    shownText_ = text;
    shownBase_ = base;
    QIcon appIcon = QIcon::fromTheme(QStringLiteral("explorerqt"));   // the installed icon, else the scheme-aware folder of the app
    if(appIcon.isNull()) appIcon = PCManFM::ExplorerIcons::icon(QStringLiteral("folder"));
    icon_->setPixmap(appIcon.pixmap(icon_->size(), devicePixelRatioF()));
    const QColor linkColor = readableLink(QColor(base.lightness() < 128 ? 0x60 : 0x00, base.lightness() < 128 ? 0xcd : 0x67, base.lightness() < 128 ? 0xff : 0xc0), base);
    for(int i = 0; i < PageCount; ++i) {
        const int scroll = browsers_[i]->verticalScrollBar()->value();
        browsers_[i]->setHtml(pageHtml(Page(i), text, linkColor));
        browsers_[i]->verticalScrollBar()->setValue(scroll);
    }
}

bool ExplorerAboutDialog::event(QEvent* e) {
    const bool handled = ExplorerFramedDialog::event(e);
    if(browsers_[PageAbout] && (e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::StyleChange))
        QTimer::singleShot(0, this, [this] { refreshPages(); });   // after the base class applied the new palette and sheet
    return handled;
}

void ExplorerAboutDialog::activateLink(const QUrl& url) {
    if(!isAllowedLink(url)) return;
    Q_EMIT linkOpened(url);
    QDesktopServices::openUrl(url);
}
