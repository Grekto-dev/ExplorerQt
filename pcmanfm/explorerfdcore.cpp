// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdcore.h"

// L0 SCAFFOLD (batch FD-1 replaces every body). Stubs return empty / "not implemented" values: a test written first fails for the right reason.

namespace ExplorerFd {

namespace {
Environment& mutableEnvironment() {
    static Environment env;
    return env;
}
const char kNotImplemented[] = "not implemented";
}  // namespace

void setEnvironment(const Environment& env) { mutableEnvironment() = env; }
const Environment& environment() { return mutableEnvironment(); }

bool sameIdentity(const FileFacts&, const FileFacts&) { return false; }

Fs::~Fs() = default;
FileFacts Fs::lstat(const QString&) const {
    FileFacts f;
    f.inconclusive = true;
    f.error = QString::fromLatin1(kNotImplemented);
    return f;
}
FileFacts Fs::stat(const QString& path) const { return lstat(path); }
Listing Fs::list(const QString&, int) const { return Listing(); }
const Fs& Fs::real() {
    static const Fs fs;
    return fs;
}

void setRealFsTimeoutMs(int) {}
void setRealFsProbeHookForTesting(std::function<void()>) {}
QString joinTypedNames(const QStringList&) { return QString(); }
QString selectionFieldText(const QStringList&, int) { return QString(); }
QStringList typedNamesForMode(const QString&, FileMode) { return QStringList(); }
QList<Resolved> resolveTypedList(const QStringList&, const QString&, FileMode, AcceptMode, const Fs&, const Policy&) { return QList<Resolved>(); }
Resolved resolveTypedWithSuffix(const QString&, const QString&, FileMode, AcceptMode, const QString&, const NameFilter*, const Fs&, const Policy&) { return Resolved(); }
NameFilter filterFromWildcard(const QString&) { return NameFilter(); }

QList<NameFilter> parseNameFilters(const QStringList&, bool) { return QList<NameFilter>(); }
bool matches(const NameFilter&, const QString&) { return false; }

QStringList splitTypedNames(const QString&, bool* ok) {
    if(ok) {
        *ok = false;
    }
    return QStringList();
}

Resolved resolveTyped(const QString&, const QString&, FileMode, AcceptMode, const Fs&, const Policy&) {
    Resolved r;
    r.kind = Typed::Empty;
    r.reason = QString::fromLatin1(kNotImplemented);
    return r;
}

QString withDefaultSuffix(const QString& name, const QString&, const NameFilter*) { return name; }

bool validComponent(const QString&, QString* why) {
    if(why) {
        *why = QString::fromLatin1(kNotImplemented);
    }
    return false;
}

Overwrite overwritePolicy(const FileFacts&, bool) { return Overwrite::No; }

Result commit(const QStringList&, const QList<Confirmation>&, FileMode, AcceptMode, bool, const Fs&) {
    Result r;
    r.status = Result::Status::Error;
    r.reason = QString::fromLatin1(kNotImplemented);
    return r;
}

QStringList orderForReturn(const QStringList&, const QStringList&) { return QStringList(); }

}  // namespace ExplorerFd
