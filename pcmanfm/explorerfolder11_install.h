// SPDX-License-Identifier: GPL-2.0-or-later
// Instalação PESSOAL e opcional de quatro ícones do Folder11 (icon11-community/Folder11).
// Os SVGs NÃO fazem parte deste repositório nem dos pacotes: o usuário os baixa, depois de consentir, direto do
// GitHub da Icon11 Community para a própria pasta de configuração. Espelha scripts/folder11-install-personal.py
// (mesmo commit, mesmos SHA-256; um teste compara os dois).
#pragma once

#include <QByteArray>
#include <QGroupBox>
#include <QList>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <functional>

class QLabel;
class QTimer;
class QNetworkAccessManager;
class QProgressBar;
class QPushButton;

namespace PCManFM::Folder11Install {

struct Pin {
    QString upstream; // caminho dentro do commit pinado, p. ex. "svg/downloads.svg"
    QString local;    // nome gravado na pasta do pacote pessoal (papel + ".svg")
    QString sha256;   // hex minúsculo do conteúdo esperado
};

struct Config {
    QUrl base;                      // termina em '/'; produção: raw.githubusercontent.com no commit pinado
    QList<Pin> pins;
    qint64 maxBytes = 128 * 1024;   // mesmo limite do carregador do app
    bool allowLoopbackHttp = false; // SÓ testes: http://127.0.0.1:<porta>/ ; a produção nunca liga isto
    int timeoutMs = 30000;          // inatividade máxima por arquivo
};

constexpr const char* kCommit = "0eda4269bea53c3a4f16f47827146a254cf2c967";
Config productionConfig();
// Configuração efetiva do diálogo: produção, salvo a troca de testes abaixo.
Config activeConfig();
// Troca de teste. Ignorada (devolve false) a menos que o QApplication tenha a propriedade
// "grektoFolder11TestSeam" = true E a base seja http://127.0.0.1:<porta>/. Nada no app a define.
bool setTestConfig(const Config& config);
void clearTestConfig();

QString packDirectory();          // <XDG_CONFIG_HOME ou ~/.config>/win11-explorer-qt/folder11-personal
QString consentText();            // aviso do README do Folder11, pt-BR
QString validateConfig(const Config& config); // vazio = ok; senão o motivo (pt-BR)

struct Status {
    int present = 0;        // dos 4 arquivos, quantos existem como arquivo regular
    int hashOk = 0;         // quantos têm o SHA-256 pinado
    int total = 0;
    QStringList problems;   // links simbólicos, arquivos estranhos, hashes divergentes
    bool installed() const { return total > 0 && hashOk == total && problems.isEmpty(); }
};
Status status(const Config& config = productionConfig());

// Remove SÓ os arquivos do pacote (4 nomes pinados) e a pasta, se ficou vazia. Nunca segue links simbólicos.
bool removeInstalled(const Config& config, QString* error);

// Reaplica o pacote nesta sessão: recarrega o carregador pessoal, reinstala o tema e atualiza os ícones das janelas
// abertas. Devolve se o tema pessoal ficou ativo.
bool applyLive();

enum class Result { Installed, Failed, Cancelled };

class Installer final : public QObject {
    Q_OBJECT
public:
    explicit Installer(const Config& config, QObject* parent = nullptr);
    ~Installer() override;
    void start();
    void cancel();
    bool running() const { return running_; }
Q_SIGNALS:
    void progress(int done, int total);
    void finished(PCManFM::Folder11Install::Result result, const QString& message);

private:
    void fetchNext();
    void onReadyRead();
    void onReplyFinished();
    void fail(const QString& message);
    void finish(Result result, const QString& message);
    void abortReply();

    Config config_;
    QNetworkAccessManager* manager_ = nullptr;
    QPointer<QNetworkReply> reply_;
    QList<QByteArray> blobs_;
    QByteArray buffer_;
    int index_ = 0;
    bool running_ = false;
};

// "Ícones de pasta Folder11 (uso pessoal)": consentimento, instalar, cancelar, remover e estado. Usado pela aba Geral
// de Opções de Pasta; só depende de activeConfig().
class Section final : public QGroupBox {
    Q_OBJECT
public:
    explicit Section(QWidget* parent = nullptr);
    void refresh();

private:
    void askAndInstall();
    void startInstall();
    void onFinished(Result result, const QString& message);
    void remove();
    void setBusy(bool busy);
    void setMessage(const QString& text, bool error);

    QLabel* note_ = nullptr;
    QLabel* state_ = nullptr;
    QLabel* result_ = nullptr;
    QProgressBar* bar_ = nullptr;
    QPushButton *install_ = nullptr, *remove_ = nullptr, *cancel_ = nullptr;
    QPointer<Installer> installer_;
};

} // namespace PCManFM::Folder11Install

Q_DECLARE_METATYPE(PCManFM::Folder11Install::Result)
