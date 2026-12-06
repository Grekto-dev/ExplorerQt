// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Definir como fundo de tela" of the command bar (wave 37): sets ONE image file as the desktop background of the running desktop environment.
// No widgets (QtCore + QProcess). Rules:
//   * the environment decides the method (Cinnamon / GNOME: gsettings; MATE: gsettings; KDE Plasma: plasma-apply-wallpaperimage; Xfce: xfconf-query;
//     LXQt: the desktop of the file manager); unknown desktop or missing tool = the button is dimmed with an honest tip, nothing is invented.
//   * programs are started with QProcess, ARGUMENTS SEPARATED, never through a shell; the picture is named by its canonical absolute path, and for gsettings by a
//     file:// URI built with QUrl::fromLocalFile (every special character percent-encoded, even the quote) inside a GVariant string literal.
//   * the file is neither copied nor deleted; no key is touched besides the picture itself (and picture-options only when it is "none", where "zoom" = Windows' "Preencher").
//   * asynchronous: every program has a time limit; a failure comes back as a message for the app's error box.
#ifndef EXPLORERWALLPAPER_H
#define EXPLORERWALLPAPER_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <functional>

class QTimer;

namespace PCManFM {
namespace ExplorerWallpaper {

enum class Desktop { None, Cinnamon, Gnome, Mate, Kde, Xfce, Lxqt };

struct Environment {
    QString currentDesktop;     // XDG_CURRENT_DESKTOP ("X-Cinnamon", "ubuntu:GNOME", "KDE"...)
    QString session;            // DESKTOP_SESSION
};

Desktop detect(const Environment& environment);
Environment environmentOfProcess();

struct Capability {
    Desktop desktop = Desktop::None;
    bool available = false;
    QString reason;             // translated, when !available (the tooltip's honest text)
};
// Does this machine have what that desktop needs (schema / tool)? No process is run: GSettings schemas are read through GIO, tools are looked up in PATH.
Capability capability();
// The same answer, remembered for a few seconds while the desktop of the session is the same and no test seam is armed: the context menu of a
// picture asks at every right click, and the answer (a PATH search and a GSettings schema lookup) does not change between two clicks.
Capability capabilityCached();
int capabilityComputations();   // how many times capability() really ran (cost tests)

// The types the desktops take as a picture (a still image).
bool mimeSupported(const QByteArray& mime);

// file:// URI of an absolute path, everything but the unreserved characters percent-encoded (the quote too); never contains a quote, a backslash or a space.
QString uriOf(const QString& absolutePath);
// A GVariant text string: 'value' with \\ \' and the control characters escaped (what gsettings parses).
QString gvariantString(const QString& value);

// What the job runs / asks, for the tests.
struct Seams {
    bool environmentSet = false;
    Environment environment;
    bool schemasSet = false;
    QHash<QString, QStringList> schemas;    // schema -> keys: replaces the GIO lookup
    QString programDirectory;               // when set, every program is `<dir>/<name>` (a fake that records its arguments)
    int stepTimeoutMs = 8000;
};
Seams& seams();
void resetSeams();

class Job : public QObject {
    Q_OBJECT
public:
    explicit Job(QObject* parent = nullptr);
    ~Job() override;
    // Absolute path of the picture (any, it is checked: a regular local file, canonicalised). Returns false at once when it cannot start (the message is in finished()).
    void start(const QString& path);
    bool running() const { return running_; }
    static QString detail(const QString& standardError);   // one short plain line out of a program's stderr

Q_SIGNALS:
    void finished(bool ok, const QString& message);

private:
    struct Step {
        QString program;
        QStringList arguments;
        std::function<void(const QString& standardOutput)> then;   // may queue more steps (reads decide the writes)
    };
    void queue(const QString& program, const QStringList& arguments, std::function<void(const QString&)> then = {});
    void queueNext(const QString& program, const QStringList& arguments);   // right after the step that is running
    void next();
    void end(bool ok, const QString& message);
    void planGSettings(const QString& schema, const QString& pictureKey, const QString& value, bool darkKey);

    QList<Step> queue_;
    QProcess* process_ = nullptr;
    QTimer* timer_ = nullptr;
    QString path_;
    QString uri_;
    bool running_ = false;
    bool timedOut_ = false;
};

}  // namespace ExplorerWallpaper
}  // namespace PCManFM

#endif
