// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Downloads the ~40 files of pcmanfm/data/windows-icons-manifest.json, nothing else, after the user accepted the disclaimer.
//
// Rules (tests/icons/tst_windowsicons.cpp checks each one against a local loopback server with SYNTHETIC icons):
//   * one URL per file, built from the manifest: https, host raw.githubusercontent.com, the pinned commit, percent-encoded path;
//   * redirects are never followed to another host / scheme / port (same host, at most 3 hops, and the answer is checked again);
//   * per-file size limit (also while receiving: an endless answer is aborted), a total limit, a timeout per file and a total one;
//   * every file: exact manifest size, valid ICO container, the pinned sha256, and only then written (temp file + rename) into a private
//     staging directory next to the cache; the cache replaces the old one only when ALL files passed;
//   * any failure, a cancel or an offline machine deletes the staging directory and applies NOTHING;
//   * the event loop is never blocked (QNetworkAccessManager); the final verification + theme generation run in a worker thread;
//   * no other request is made, nothing about the user is sent (no cookies, no referrer, a fixed user agent).
#include <QObject>
#include <QPointer>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class QThread;

namespace PCManFM {

class WindowsIconDownloader : public QObject {
    Q_OBJECT
public:
    enum class Result { None, Ok, Cancelled, Offline, Timeout, NotFound, HttpError, HostRefused, RedirectRefused, TooLarge, BadFormat, HashMismatch, DiskError, BadManifest };
    Q_ENUM(Result)

    explicit WindowsIconDownloader(QObject* parent = nullptr);
    ~WindowsIconDownloader() override;

    void start();                 // returns at once; progress()/finished() follow
    void cancel();                // (not once the verified files are being installed) aborts the transfer, deletes the staging directory; finished(Cancelled) follows
    bool running() const { return running_; }
    Result result() const { return result_; }
    QString failedPath() const { return failedPath_; }
    QString detail() const { return detail_; }
    int filesDone() const { return index_; }
    int filesTotal() const;
    // Production: 30 s per file, 180 s for everything. Tests shorten them.
    void setTimeouts(int perFileMs, int totalMs) { perFileMs_ = perFileMs; totalMs_ = totalMs; }
    // The sentence the app shows for a result (translated), naming the file when it matters.
    static QString messageFor(Result result, const QString& path = QString(), const QString& detail = QString());

Q_SIGNALS:
    void progress(int done, int total);
    void finished(PCManFM::WindowsIconDownloader::Result result);

private:
    void fetchNext();
    void fetch(const QString& url, int hops);
    void onReplyFinished();
    void onReadyRead();
    void fail(Result result, const QString& path = QString(), const QString& detail = QString());
    void finalize();
    void cleanup();

    QNetworkAccessManager* nam_ = nullptr;
    QPointer<QNetworkReply> reply_;
    QTimer* fileTimer_ = nullptr;
    QTimer* totalTimer_ = nullptr;
    QThread* worker_ = nullptr;
    QString stage_;
    QByteArray buffer_;
    qint64 totalBytes_ = 0;
    int index_ = 0;
    int hops_ = 0;
    int perFileMs_ = 30000;
    int totalMs_ = 180000;
    bool running_ = false;
    bool aborting_ = false;
    bool timedOut_ = false;
    bool finalizing_ = false;
    Result result_ = Result::None;
    QString failedPath_, detail_;
};

}   // namespace PCManFM
