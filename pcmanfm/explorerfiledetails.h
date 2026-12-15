// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The rows of the Properties "Detalhes" (Details) tab by file type, as Windows 11 lists them (docs/fidelity/properties-details.md):
// each type has the ordered property list Windows uses (System.PropList.FullDetails, measured on the VM), a "*" entry is hidden while
// it has no value, every other entry is shown even when empty. The values come from light, header-only extractors that run on a worker
// thread (QImageReader without decoding + an own EXIF/TIFF reader, ffprobe for audio/video, pdfinfo for PDF, docProps/meta.xml of
// OOXML/ODF, the TrueType name table); the dialog opens at once and the values arrive later.
#ifndef PCMANFM_EXPLORERFILEDETAILS_H
#define PCMANFM_EXPLORERFILEDETAILS_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

namespace PCManFM {
namespace ExplorerFileDetails {

// Which Windows property list a file gets. Windows decides by the extension (the handler registered for it), so do we.
enum class Kind {
    Generic,       // txt, svg, and anything without a property handler: only the "Arquivo" (File) group
    Photo,         // jpg/jpeg/jfif/tif/tiff/webp/heic/heif/jxr/dng...: the full photo list (Descrição/Origem/Imagem/Câmera/Foto avançada/GPS)
    Png,           // png: the photo list without "Assunto" (Subject)
    BasicImage,    // gif, bmp, ico: Imagem (4 rows) + Arquivo
    Video,         // mp4/m4v/mov/mkv/webm/wmv/3gp...: Descrição/Vídeo/Áudio/Mídia/Origem/Conteúdo/Arquivo
    Avi,           // avi: the shorter list of the AVI handler
    Mp3,
    Flac,
    Music,         // m4a, wma, aac...: the long music list
    Wav,
    Ogg,           // ogg/oga: the generic media handler (Mídia/Vídeo/Áudio)
    Opus,
    Font,          // ttf/otf/ttc: Descrição only (no Arquivo group)
    Program,       // exe/dll/msi/sys: Descrição (version resource rows)
    Zip,           // zip: Descrição with Nome/Tipo/Tamanho only
    Office,        // docx/xlsx/pptx...: Arquivo as measured + the Office handler rows (INFERRED, each hidden while empty)
    OpenDocument,  // odt/ods/odp: same rows as Office (INFERRED, hidden while empty)
    Pdf,           // pdf: same idea (INFERRED, hidden while empty)
};

struct Line {
    QString key;          // the Windows canonical name without "System." ("Image.Dimensions", "PropGroup.Image")
    bool group = false;   // a group header ("PropGroup.*")
    bool hideIfEmpty = false;
    QString label() const;   // translated label (pt-BR source = the Windows text measured on the VM)
};
using Values = QHash<QString, QString>;   // key -> display text

Kind kindFor(const QString& fileName);
QList<Line> profile(Kind kind);
// Several files: the entries every list has, in the order of the first list (measured: JPEG + PNG lost "Assunto").
QList<Line> commonProfile(const QList<Kind>& kinds);
// "(diversos valores)" where the files disagree; dates: the latest; Size: the sum; Item type: the distinct values joined by "; "
// (measured with JPEG + PNG); empty and set count as different, except for dates (the one that has it wins, measured "Tirada Em").
Values merge(const QList<Values>& perFile);
QString multipleValuesText();
bool isDateKey(const QString& key);

// Blocking extraction of the type-specific values of ONE local file (never the "Arquivo" group, the dialog fills that from stat).
// Reads headers only (bounded reads, never the whole file); runs external tools without a shell, killed on cancel or after 4 s.
Values extract(const QByteArray& path, Kind kind, const std::atomic<bool>& cancel);

// Helpers exposed for tests.
QString formatDuration(qint64 ms);                   // "00:01:23"
QString formatKbps(qint64 bitsPerSecond);            // "128kbps"
QString formatSampleRate(int hz);                    // "44.100 kHz"
QString formatFrameRate(double fps);                 // "29.97 quadros/segundo"
QString formatChannels(int channels);                // "2 (estéreo)"
QString windowsAttributes(bool readOnly, bool hidden); // "R", "H", "RH", ""

// Program resolution (ffprobe, pdfinfo); an empty path = the tool is absent. Resolved from PATH again (once) after each forgetResolvedTools(),
// which Run::start calls: a tool installed while the app runs is used from the next Properties dialog on.
QString toolPath(const QString& name);
void setToolPath(const QString& name, const QString& path);   // a fixed answer (tests; empty = absent) until resetToolPath()
void resetToolPath(const QString& name);                      // back to the PATH lookup
void forgetResolvedTools();

// One asynchronous extraction for a dialog: one detached worker thread (nice 10) walks the files and posts ONE result to `receiver`
// on its thread. cancel() (the dialog's destructor) stops the walk, kills a running tool and guarantees `done` is never called after it.
class Run {
public:
    using Done = std::function<void(const QList<Values>&)>;
    static std::shared_ptr<Run> start(const QList<QByteArray>& paths, const QList<Kind>& kinds, QObject* receiver, Done done);
    void cancel();
    ~Run();
    struct State;
private:
    std::shared_ptr<State> state_;
};

#ifdef EXPLORER_TEST_HOOKS
void setExtractionDelayForTests(int ms);   // the worker sleeps this long (in 10 ms slices that see a cancel) before each file
int runningWorkersForTests();
#endif

}  // namespace ExplorerFileDetails
}  // namespace PCManFM

#endif
