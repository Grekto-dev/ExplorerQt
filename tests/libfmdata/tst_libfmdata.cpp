// SPDX-License-Identifier: GPL-2.0-or-later
// w20 (P0, installation fragility): a copy of the private libfm-qt6.so at ANOTHER path, with its own ../share/libfm-qt6 holding sentinel entries, must
// list THOSE terminals/archivers -- i.e. the data directory is resolved from the location of the loaded library, not from the (worktree) prefix the
// library was built in.  Also: with no data next to the copy nothing is read from the build prefix (the compiled-in fallback is a system path).
#include <QtTest>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <dlfcn.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/terminal.h>

class LibfmDataTest : public QObject {
    Q_OBJECT
private:
    static bool copyTree(const QString& from, const QString& to) {
        return QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), from, to}) == 0;
    }
    static void* openCopy(const QString& libDir) {
        const QStringList libs = QDir(libDir).entryList({QStringLiteral("libfm-qt6.so.*.*.*")}, QDir::Files);
        return libs.isEmpty() ? nullptr : dlopen(QFile::encodeName(libDir + QLatin1Char('/') + libs.first()).constData(), RTLD_NOW | RTLD_LOCAL | RTLD_DEEPBIND);
    }
private Q_SLOTS:
    void copyReadsItsOwnData() {
        const QString prefix = QStringLiteral(LIBFM_OVERLAY_PREFIX);
        QVERIFY2(QFileInfo(prefix + QStringLiteral("/share/libfm-qt6/terminals.list")).isFile(), qPrintable(prefix));
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/pkg/lib")));
        QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/pkg/share")));
        for(const QString& lib : QDir(prefix + QStringLiteral("/lib")).entryList({QStringLiteral("libfm-qt6.so*")}, QDir::Files | QDir::System))
            QVERIFY(copyTree(prefix + QStringLiteral("/lib/") + lib, tmp.path() + QStringLiteral("/pkg/lib/")));
        QVERIFY(copyTree(prefix + QStringLiteral("/share/libfm-qt6"), tmp.path() + QStringLiteral("/pkg/share/")));
        const QString data = tmp.path() + QStringLiteral("/pkg/share/libfm-qt6");
        for(const char* file : {"terminals.list", "archivers.list"}) {
            QFile f(data + QLatin1Char('/') + QLatin1String(file));
            QVERIFY(f.open(QIODevice::Append));
            f.write("\n[w20-sentinel]\ndesktop_id=w20-sentinel.desktop\nlaunch=w20-sentinel\ncreate=w20-sentinel c\nextract=w20-sentinel x\nextract_to=w20-sentinel xt\nmime_types=application/x-w20-sentinel;\n");
        }
        void* handle = openCopy(tmp.path() + QStringLiteral("/pkg/lib"));
        QVERIFY2(handle, dlerror());
        auto internalTerminals = reinterpret_cast<std::vector<Fm::CStrPtr> (*)()>(dlsym(handle, "_ZN2Fm17internalTerminalsEv"));
        auto allArchivers = reinterpret_cast<const std::vector<std::unique_ptr<Fm::Archiver>>& (*)()>(dlsym(handle, "_ZN2Fm8Archiver12allArchiversEv"));
        QVERIFY(internalTerminals);
        QVERIFY(allArchivers);
        QStringList terminals;
        for(const auto& t : internalTerminals()) terminals << QString::fromUtf8(t.get());
        QVERIFY2(terminals.contains(QStringLiteral("w20-sentinel")), qPrintable(terminals.join(QLatin1Char(','))));
        QVERIFY2(terminals.size() > 1, "the copy's terminals.list lost its original entries");
        QStringList archivers;
        for(const auto& a : allArchivers()) archivers << QString::fromUtf8(a->program());
        QVERIFY2(archivers.contains(QStringLiteral("w20-sentinel")), qPrintable(archivers.join(QLatin1Char(','))));
        dlclose(handle);
    }
    void noDataNextToTheLibraryReadsNothingFromTheBuildPrefix() {
        const QString prefix = QStringLiteral(LIBFM_OVERLAY_PREFIX);
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QVERIFY(QDir().mkpath(tmp.path() + QStringLiteral("/lib")));
        for(const QString& lib : QDir(prefix + QStringLiteral("/lib")).entryList({QStringLiteral("libfm-qt6.so*")}, QDir::Files | QDir::System))
            QVERIFY(copyTree(prefix + QStringLiteral("/lib/") + lib, tmp.path() + QStringLiteral("/lib/")));
        void* handle = openCopy(tmp.path() + QStringLiteral("/lib"));
        QVERIFY2(handle, dlerror());
        auto internalTerminals = reinterpret_cast<std::vector<Fm::CStrPtr> (*)()>(dlsym(handle, "_ZN2Fm17internalTerminalsEv"));
        QVERIFY(internalTerminals);
        // the system fallback (/usr/share/libfm-qt6) is not installed on this machine's package set; if it is, the list is whatever it holds
        const bool systemData = QFileInfo::exists(QStringLiteral("/usr/share/libfm-qt6/terminals.list"));
        if(!systemData) QCOMPARE(internalTerminals().size(), size_t(0));
        dlclose(handle);
    }
};

QTEST_GUILESS_MAIN(LibfmDataTest)
#include "tst_libfmdata.moc"
