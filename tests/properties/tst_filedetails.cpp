// SPDX-License-Identifier: GPL-2.0-or-later
// Properties > Detalhes by file type (docs/fidelity/properties-details.md): the rows Windows 11 lists per type, the values of the light
// extractors, the worker thread (the dialog opens at once, values arrive later, closing it mid-run is safe), missing tools and corrupt files.
// Env: HOME/XDG/bus private (set in main()); fixtures are generated here (ffmpeg/pdfinfo slots skip when the tool is absent).
#include "application.h"
#include "explorerfiledetails.h"
#include "explorerproperties.h"
#include "explorerdetailspane.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QPointer>
#include <QFile>
#include <QImage>
#include <QImageWriter>
#include <QProcess>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>
#include <gio/gio.h>
#include <private/qzipwriter_p.h>
#include <sys/stat.h>
#include <time.h>

#include <limits>

using namespace PCManFM;
using namespace PCManFM::ExplorerProps;
namespace FD = PCManFM::ExplorerFileDetails;
using namespace Qt::StringLiterals;

namespace {
std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}
QDialog* open(const QStringList& paths) {
    Fm::FileInfoList list;
    for(const auto& p : paths) list.push_back(infoFor(p));
    return showExplorerProperties(list, nullptr);
}
bool write(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
double threadCpuMs() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

// --- a minimal little-endian TIFF/EXIF builder (the fixture of the EXIF reader)
struct TiffBuilder {
    struct Entry { quint16 tag, type; quint32 count; QByteArray data; };
    static QByteArray le16(quint16 v) { QByteArray b(2, 0); b[0] = char(v & 0xFF); b[1] = char(v >> 8); return b; }
    static QByteArray le32(quint32 v) { QByteArray b(4, 0); for(int i = 0; i < 4; ++i) b[i] = char((v >> (8 * i)) & 0xFF); return b; }
    static Entry ascii(quint16 t, const char* s) { QByteArray d(s); d.append('\0'); return {t, 2, quint32(d.size()), d}; }
    static Entry shortv(quint16 t, quint16 v) { return {t, 3, 1, le16(v) + QByteArray(2, 0)}; }
    static Entry longv(quint16 t, quint32 v) { return {t, 4, 1, le32(v)}; }
    static Entry rational(quint16 t, std::initializer_list<std::pair<qint32, qint32>> vs, bool sign = false) {
        QByteArray d;
        for(auto [n, dd] : vs) { d += le32(quint32(n)); d += le32(quint32(dd)); }
        return {t, quint16(sign ? 10 : 5), quint32(vs.size()), d};
    }
    static Entry undefined(quint16 t, const QByteArray& d) { return {t, 7, quint32(d.size()), d}; }
    // lays out IFD0 -> Exif IFD -> GPS IFD with their out-of-line data; pointer tags are filled in here
    static QByteArray build(QList<Entry> ifd0, QList<Entry> exif, QList<Entry> gps) {
        auto ifdSize = [](const QList<Entry>& e) { return 2 + 12 * e.size() + 4; };
        auto dataSize = [](const QList<Entry>& e) { int s = 0; for(const auto& x : e) if(x.data.size() > 4) s += x.data.size() + (x.data.size() & 1); return s; };
        ifd0 << longv(0x8769, 0) << longv(0x8825, 0);
        const quint32 o0 = 8, oE = o0 + ifdSize(ifd0) + dataSize(ifd0), oG = oE + ifdSize(exif) + dataSize(exif);
        ifd0[ifd0.size() - 2].data = le32(oE);
        ifd0[ifd0.size() - 1].data = le32(oG);
        QByteArray out = "II" + le16(42) + le32(o0);
        auto emit = [&](const QList<Entry>& e, quint32 at) {
            QByteArray dir = le16(quint16(e.size())), extra;
            quint32 dataAt = at + ifdSize(e);
            for(const auto& x : e) {
                dir += le16(x.tag) + le16(x.type) + le32(x.count);
                if(x.data.size() <= 4) dir += x.data + QByteArray(4 - x.data.size(), 0);
                else { dir += le32(dataAt + extra.size()); extra += x.data; if(x.data.size() & 1) extra += '\0'; }
            }
            dir += le32(0);
            out += dir + extra;
        };
        emit(ifd0, o0);
        emit(exif, oE);
        emit(gps, oG);
        return out;
    }
};

QByteArray jpegWithExif(int w, int h) {
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(QColor(40, 90, 160));
    QByteArray jpeg;
    QBuffer buf(&jpeg);
    buf.open(QIODevice::WriteOnly);
    QImageWriter wr(&buf, "jpeg");
    wr.setQuality(80);
    wr.write(img);
    using T = TiffBuilder;
    const QByteArray tiff = T::build(
        {T::ascii(0x010E, "Praia ao entardecer"), T::ascii(0x010F, "Canon"), T::ascii(0x0110, "Canon EOS 80D"), T::rational(0x011A, {{300, 1}}),
         T::rational(0x011B, {{300, 1}}), T::shortv(0x0128, 2), T::ascii(0x0131, "TestSoft 1.0"), T::ascii(0x013B, "Ana Autora"),
         T::ascii(0x8298, "Copyright Ana 2024")},
        {T::rational(0x829A, {{1, 250}}), T::rational(0x829D, {{56, 10}}), T::shortv(0x8822, 3), T::shortv(0x8827, 400),
         T::undefined(0x9000, "0230"), T::ascii(0x9003, "2024:05:17 14:23:05"), T::rational(0x9204, {{-1, 3}}, true),
         T::shortv(0x9207, 5), T::shortv(0x9209, 16), T::rational(0x920A, {{35, 1}}), T::shortv(0xA001, 1), T::shortv(0xA403, 0),
         T::shortv(0xA405, 50), T::ascii(0xA433, "Canon"), T::ascii(0xA434, "EF-S 18-135mm")},
        {T::undefined(0, QByteArray("\x02\x02\x00\x00", 4)), T::ascii(1, "S"), T::rational(2, {{23, 1}, {33, 1}, {1234, 100}}), T::ascii(3, "W"),
         T::rational(4, {{46, 1}, {37, 1}, {5678, 100}}), T::rational(6, {{7605, 10}})});
    QByteArray app1 = QByteArray("Exif\0\0", 6) + tiff;
    QByteArray seg = QByteArray("\xFF\xE1", 2);
    seg += char((app1.size() + 2) >> 8);
    seg += char((app1.size() + 2) & 0xFF);
    seg += app1;
    return jpeg.left(2) + seg + jpeg.mid(2);
}

QByteArray wav(int seconds, int rate, int channels, int bits) {
    const quint32 byteRate = rate * channels * bits / 8, data = byteRate * seconds;
    using T = TiffBuilder;
    QByteArray b = "RIFF" + T::le32(36 + data) + "WAVEfmt " + T::le32(16) + T::le16(1) + T::le16(quint16(channels)) + T::le32(rate) + T::le32(byteRate) +
                   T::le16(quint16(channels * bits / 8)) + T::le16(quint16(bits)) + "data" + T::le32(data);
    b += QByteArray(data, 0);
    return b;
}

QByteArray pdf3Pages() {
    QList<QByteArray> objs{"<< /Type /Catalog /Pages 2 0 R >>", "<< /Type /Pages /Kids [3 0 R 4 0 R 5 0 R] /Count 3 >>",
                           "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>", "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>",
                           "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>",
                           "<< /Title (Relatorio Anual) /Author (Ana Autora) /Subject (Assunto do PDF) /Creator (Gerador Teste) >>"};
    QByteArray out = "%PDF-1.7\n";
    QList<int> offs;
    for(int i = 0; i < objs.size(); ++i) { offs << out.size(); out += QByteArray::number(i + 1) + " 0 obj\n" + objs[i] + "\nendobj\n"; }
    const int x = out.size();
    out += "xref\n0 " + QByteArray::number(objs.size() + 1) + "\n0000000000 65535 f \n";
    for(int o : offs) out += QByteArray::number(o).rightJustified(10, '0') + " 00000 n \n";
    out += "trailer\n<< /Size " + QByteArray::number(objs.size() + 1) + " /Root 1 0 R /Info 6 0 R >>\nstartxref\n" + QByteArray::number(x) + "\n%%EOF\n";
    return out;
}

bool docx(const QString& path) {
    QZipWriter z(path);
    z.addFile(QStringLiteral("[Content_Types].xml"), "<?xml version=\"1.0\"?><Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"/>");
    z.addFile(QStringLiteral("word/document.xml"), "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"/>");
    z.addFile(QStringLiteral("docProps/core.xml"),
              "<?xml version=\"1.0\"?><cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
              "xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\"><dc:title>Titulo do Documento</dc:title>"
              "<dc:creator>Ana Autora</dc:creator><cp:lastModifiedBy>Bruno Editor</cp:lastModifiedBy><cp:revision>7</cp:revision></cp:coreProperties>");
    z.addFile(QStringLiteral("docProps/app.xml"),
              "<?xml version=\"1.0\"?><Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">"
              "<Pages>4</Pages><Words>1234</Words><Application>Microsoft Office Word</Application><TotalTime>42</TotalTime></Properties>");
    z.close();
    return z.status() == QZipWriter::NoError;
}

QStringList groupsOf(QTreeWidget* t) {
    QStringList g;
    for(int i = 0; i < t->topLevelItemCount(); ++i)
        if(!t->topLevelItem(i)->isHidden()) g << t->topLevelItem(i)->text(0);
    return g;
}
QStringList rowsOf(QTreeWidget* t, const QString& group) {
    QStringList r;
    for(int i = 0; i < t->topLevelItemCount(); ++i) {
        auto* g = t->topLevelItem(i);
        if(g->text(0) != group) continue;
        for(int j = 0; j < g->childCount(); ++j)
            if(!g->child(j)->isHidden()) r << g->child(j)->text(0);
    }
    return r;
}
QString valueOf(QTreeWidget* t, const QString& group, const QString& label) {
    for(int i = 0; i < t->topLevelItemCount(); ++i) {
        auto* g = t->topLevelItem(i);
        if(g->text(0) != group) continue;
        for(int j = 0; j < g->childCount(); ++j)
            if(g->child(j)->text(0) == label) return g->child(j)->isHidden() ? QStringLiteral("<hidden>") : g->child(j)->text(1);
    }
    return QStringLiteral("<missing>");
}
}  // namespace

class FileDetailsTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    QString p(const char* rel) const { return dir_.filePath(QString::fromUtf8(rel)); }
    QString p(const QString& rel) const { return dir_.filePath(rel); }
    QString ffmpeg_ = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    bool ff(const QStringList& args) {
        if(ffmpeg_.isEmpty()) return false;
        QProcess pr;
        pr.start(ffmpeg_, QStringList{QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y")} + args);
        return pr.waitForFinished(60000) && pr.exitCode() == 0;
    }
    QTreeWidget* openAndWait(const QStringList& paths, QDialog** out = nullptr) {
        auto* d = open(paths);
        if(out) *out = d;
        auto* t = d ? d->findChild<QTreeWidget*>(QStringLiteral("propsDetails")) : nullptr;
        if(!t) return nullptr;
        QElapsedTimer w;
        w.start();
        while(t->property("explorerDetailsPending").toBool() && w.elapsed() < 15000) QTest::qWait(5);
        return t->property("explorerDetailsPending").toBool() ? nullptr : t;
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(dir_.isValid()); }
    void cleanup() {
        for(auto* w : QApplication::topLevelWidgets()) if(w->objectName() == QLatin1String("explorerProperties")) delete w;
        FD::setToolPath(QStringLiteral("ffprobe"), QStandardPaths::findExecutable(QStringLiteral("ffprobe")));
        FD::setToolPath(QStringLiteral("pdfinfo"), QStandardPaths::findExecutable(QStringLiteral("pdfinfo")));
        FD::setExtractionDelayForTests(0);
        QTRY_COMPARE_WITH_TIMEOUT(FD::runningWorkersForTests(), 0, 10000);
    }

    // ---- the measured lists (Windows 11 pt-BR, VM 2026-12-14)
    void textFileHasOnlyTheFileGroup() {
        QVERIFY(write(p("t.txt"), "Linha um\n"));
        auto* d = open({p("t.txt")});
        auto* t = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"));
        QVERIFY(t);
        QCOMPARE(groupsOf(t), QStringList{QStringLiteral("Arquivo")});
        // measured order; the "*" rows without a value (Status de disponibilidade, Disponibilidade, Status Offline, Compartilhado com) are hidden
        QCOMPARE(rowsOf(t, QStringLiteral("Arquivo")), (QStringList{u"Nome"_s, u"Tipo"_s, u"Local do arquivo"_s, u"Tamanho"_s, u"Data da criação"_s,
                                                                  u"Data de modificação"_s, u"Atributos"_s, u"Proprietário"_s, u"Computador"_s}));
        QCOMPARE(valueOf(t, u"Arquivo"_s, u"Nome"_s), u"t.txt"_s);
        QCOMPARE(valueOf(t, u"Arquivo"_s, u"Tamanho"_s), u"9 bytes"_s);
        QVERIFY(valueOf(t, u"Arquivo"_s, u"Computador"_s).endsWith(u" (este computador)"_s));
    }
    void photoListOrderAndCameraValues() {
        QVERIFY(write(p("foto.jpg"), jpegWithExif(64, 48)));
        auto* t = openAndWait({p("foto.jpg")});
        QVERIFY(t);
        QCOMPARE(groupsOf(t), (QStringList{u"Descrição"_s, u"Origem"_s, u"Imagem"_s, u"Câmera"_s, u"Foto avançada"_s, u"GPS"_s, u"Arquivo"_s}));
        QCOMPARE(rowsOf(t, u"Descrição"_s), (QStringList{u"Título"_s, u"Assunto"_s, u"Classificação"_s, u"Marcas"_s, u"Comentários"_s}));
        QCOMPARE(rowsOf(t, u"Arquivo"_s), (QStringList{u"Nome"_s, u"Tipo de item"_s, u"Local do arquivo"_s, u"Data da criação"_s, u"Data de modificação"_s,
                                                     u"Tamanho"_s, u"Atributos"_s, u"Disponibilidade"_s, u"Status Offline"_s, u"Compartilhado com"_s,
                                                     u"Proprietário"_s, u"Computador"_s}));
        const QStringList want{
            u"Descrição|Título|Praia ao entardecer"_s, u"Descrição|Assunto|Praia ao entardecer"_s, u"Descrição|Classificação|☆☆☆☆☆"_s,
            u"Origem|Autores|Ana Autora"_s, u"Origem|Tirada Em|17/05/2024 14:23"_s, u"Origem|Nome do programa|TestSoft 1.0"_s,
            u"Origem|Direitos autorais|Copyright Ana 2024"_s, u"Imagem|Dimensões|64 x 48"_s, u"Imagem|Largura|64 pixels"_s, u"Imagem|Altura|48 pixels"_s,
            u"Imagem|Resolução horizontal|300 dpi"_s, u"Imagem|Resolução vertical|300 dpi"_s, u"Imagem|Intensidade de bits|24"_s,
            u"Imagem|Unidade de resolução|2"_s, u"Imagem|Representação de cores|sRGB"_s, u"Imagem|Compactação|"_s,
            u"Câmera|Fabricante da câmera|Canon"_s, u"Câmera|Modelo da câmera|Canon EOS 80D"_s, u"Câmera|Escala de número f|f/5.6"_s,
            u"Câmera|Tempo de exposição|1/250 s"_s, u"Câmera|Velocidade ISO|ISO-400"_s, u"Câmera|Ajuste de exposição|etapa -0.3"_s,
            u"Câmera|Distância focal|35 mm"_s, u"Câmera|Modo de medição|Padrão"_s, u"Câmera|Modo do flash|Sem flash, obrigatório"_s,
            u"Câmera|Distância focal de 35 mm|50"_s, u"Foto avançada|Fabricante da lente|Canon"_s, u"Foto avançada|Modelo da lente|EF-S 18-135mm"_s,
            u"Foto avançada|Modo de exposição|Prioridade de abertura"_s, u"Foto avançada|Balanço de branco|Automático"_s,
            u"Foto avançada|Versão de EXIF|0230"_s, u"GPS|Latitude|23; 33; 12.34"_s, u"GPS|Longitude|46; 37; 56.78"_s, u"GPS|Altitude|760.5"_s};
        QStringList bad;
        for(const QString& w : want) {
            const QStringList f = w.split(u'|');
            const QString got = valueOf(t, f[0], f[1]);
            if(got != f[2]) bad << w + u" -> got "_s + got;
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(u'\n')));
    }
    void pngWithoutExifHasNoSubjectNorGps() {
        QImage img(800, 600, QImage::Format_RGB32);
        img.fill(Qt::blue);
        img.setDotsPerMeterX(3780);   // 96 dpi
        img.setDotsPerMeterY(3780);
        QVERIFY(img.save(p("imagem.png")));
        auto* t = openAndWait({p("imagem.png")});
        QVERIFY(t);
        QVERIFY(!rowsOf(t, u"Descrição"_s).contains(u"Assunto"_s));            // measured: the PNG list has no Subject
        QVERIFY(!groupsOf(t).contains(u"GPS"_s));                                // the GPS rows are "*" and empty: the group goes too
        QCOMPARE(valueOf(t, u"Imagem"_s, u"Dimensões"_s), u"800 x 600"_s);
        QCOMPARE(valueOf(t, u"Imagem"_s, u"Resolução horizontal"_s), u"96 dpi"_s);
        QCOMPARE(valueOf(t, u"Imagem"_s, u"Intensidade de bits"_s), u"24"_s);
        QCOMPARE(valueOf(t, u"Câmera"_s, u"Fabricante da câmera"_s), QString());   // shown empty, like Windows
    }
    void gifHasTheShortImageList() {
        // a hand-made 320x240 GIF89a (Qt has no GIF writer): header, 2-colour table, one image descriptor, a tiny LZW block
        QByteArray gif("GIF89a", 6);
        gif += QByteArray("\x40\x01\xF0\x00\x80\x00\x00", 7) + QByteArray("\x00\x00\x00\xFF\xFF\xFF", 6);
        gif += QByteArray("\x2C\x00\x00\x00\x00\x40\x01\xF0\x00\x00", 10) + QByteArray("\x02\x02\x44\x01\x00\x3B", 6);
        QVERIFY(write(p("anim.gif"), gif));
        auto* t = openAndWait({p("anim.gif")});
        QCOMPARE(groupsOf(t), (QStringList{u"Imagem"_s, u"Arquivo"_s}));
        QCOMPARE(rowsOf(t, u"Imagem"_s), (QStringList{u"Dimensões"_s, u"Largura"_s, u"Altura"_s, u"Intensidade de bits"_s}));
        QCOMPARE(valueOf(t, u"Imagem"_s, u"Intensidade de bits"_s), u"8"_s);
    }
    void wavWithoutFfprobeUsesItsHeader() {
        FD::setToolPath(QStringLiteral("ffprobe"), QString());   // tool absent
        QVERIFY(write(p("musica.wav"), wav(3, 44100, 2, 16)));
        auto* t = openAndWait({p("musica.wav")});
        QVERIFY(t);
        QCOMPARE(groupsOf(t), (QStringList{u"Descrição"_s, u"Mídia"_s, u"Áudio"_s, u"Origem"_s, u"Conteúdo"_s, u"Arquivo"_s}));
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Comprimento"_s), u"00:00:03"_s);
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Taxa de bits"_s), u"1411kbps"_s);
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Canais"_s), u"2 (estéreo)"_s);
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Taxa de amostragem de áudio"_s), u"44.100 kHz"_s);
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Tamanho da amostra de áudio"_s), u"16 bit"_s);
    }
    // Clean-system test of 0.3.5: with the app open, installing ffmpeg did not bring the tags/rates until a restart (the PATH lookup was
    // kept for the life of the process). Private PATH: no ffprobe -> the header values only; a (fake) ffprobe appears -> the next opening uses it.
    void aToolInstalledWhileRunningIsUsedAtTheNextOpening() {
        const QByteArray oldPath = qgetenv("PATH");
        const auto restore = qScopeGuard([oldPath] { qputenv("PATH", oldPath); FD::resetToolPath(QStringLiteral("ffprobe")); });
        const QString bin = p("p15-bin");
        QVERIFY(QDir().mkpath(bin));
        qputenv("PATH", QFile::encodeName(bin));
        FD::resetToolPath(QStringLiteral("ffprobe"));
        QVERIFY(write(p("p15-musica.wav"), wav(2, 44100, 2, 16)));
        auto* t = openAndWait({p("p15-musica.wav")});
        QVERIFY(t);
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Comprimento"_s), u"00:00:02"_s);   // the own header reader answers without the tool
        QVERIFY(valueOf(t, u"Descrição"_s, u"Título"_s) != u"Instalado agora"_s);
        for(auto* w : QApplication::topLevelWidgets()) if(w->objectName() == QLatin1String("explorerProperties")) delete w;
        // "apt install ffmpeg" while the app runs: a tool that answers with one tag
        QVERIFY(write(bin + u"/ffprobe"_s, "#!/bin/sh\necho '{\"format\":{\"tags\":{\"title\":\"Instalado agora\"}}}'\n"));
        QVERIFY(QFile::setPermissions(bin + u"/ffprobe"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        t = openAndWait({p("p15-musica.wav")});
        QVERIFY(t);
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Título"_s), u"Instalado agora"_s);
        // ...and removed again: the next opening stops asking it
        for(auto* w : QApplication::topLevelWidgets()) if(w->objectName() == QLatin1String("explorerProperties")) delete w;
        QVERIFY(QFile::remove(bin + u"/ffprobe"_s));
        FD::forgetResolvedTools();
        QVERIFY(FD::toolPath(QStringLiteral("ffprobe")).isEmpty());
        // cost of the lookup made again at each opening (CPU time of this thread, best of 3 x 200 lookups, the real PATH)
        qputenv("PATH", oldPath);
        qint64 best = std::numeric_limits<qint64>::max();
        for(int round = 0; round < 3; ++round) {
            timespec a{}, b{};
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
            for(int i = 0; i < 200; ++i) { FD::forgetResolvedTools(); (void)FD::toolPath(QStringLiteral("ffprobe")); (void)FD::toolPath(QStringLiteral("pdfinfo")); }
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
            best = qMin<qint64>(best, (b.tv_sec - a.tv_sec) * 1000000000LL + (b.tv_nsec - a.tv_nsec));
        }
        qInfo("p15: PATH lookup of ffprobe + pdfinfo per opening: %.1f us CPU (%d PATH entries)", best / 200.0 / 1000.0,
              int(QString::fromLocal8Bit(oldPath).split(u':', Qt::SkipEmptyParts).size()));
        QVERIFY2(best / 200 < 2000000, "the lookup must stay far below a frame (2 ms) per opening");
    }
    void mp4StreamsThroughFfprobe() {
        if(FD::toolPath(QStringLiteral("ffprobe")).isEmpty() || ffmpeg_.isEmpty()) QSKIP("ffmpeg/ffprobe not installed");
        QVERIFY(ff({u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc=size=320x240:rate=30000/1001:duration=2"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
                    u"sine=frequency=440:sample_rate=44100:duration=2"_s, u"-ac"_s, u"2"_s, u"-c:v"_s, u"libx264"_s, u"-preset"_s, u"ultrafast"_s,
                    u"-c:a"_s, u"aac"_s, u"-b:a"_s, u"128k"_s, u"-metadata"_s, u"title=Video de teste"_s, u"-metadata"_s, u"date=2024"_s, p("video.mp4")}));
        auto* t = openAndWait({p("video.mp4")});
        QVERIFY(t);
        QCOMPARE(groupsOf(t), (QStringList{u"Descrição"_s, u"Vídeo"_s, u"Áudio"_s, u"Mídia"_s, u"Origem"_s, u"Conteúdo"_s, u"Arquivo"_s}));
        QCOMPARE(rowsOf(t, u"Vídeo"_s), (QStringList{u"Comprimento"_s, u"Largura do quadro"_s, u"Altura do quadro"_s, u"Taxa de dados"_s,
                                                   u"Taxa de bits total"_s, u"Taxa de quadros"_s}));
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Comprimento"_s), u"00:00:02"_s);
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Largura do quadro"_s), u"320"_s);
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Altura do quadro"_s), u"240"_s);
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Taxa de quadros"_s), u"29.97 quadros/segundo"_s);
        QVERIFY(valueOf(t, u"Vídeo"_s, u"Taxa de dados"_s).endsWith(u"kbps"_s));
        QVERIFY(valueOf(t, u"Vídeo"_s, u"Taxa de bits total"_s).endsWith(u"kbps"_s));
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Canais"_s), u"2 (estéreo)"_s);
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Taxa de amostragem de áudio"_s), u"44.100 kHz"_s);
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Título"_s), u"Video de teste"_s);
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Ano"_s), u"2024"_s);
        QCOMPARE(valueOf(t, u"Conteúdo"_s, u"Protegido"_s), u"Não"_s);
    }
    void mp3AndFlacTags() {
        if(FD::toolPath(QStringLiteral("ffprobe")).isEmpty() || ffmpeg_.isEmpty()) QSKIP("ffmpeg/ffprobe not installed");
        const QStringList meta{u"-metadata"_s, u"title=Cancao de Teste"_s, u"-metadata"_s, u"artist=Ana Autora"_s, u"-metadata"_s, u"album=Album Teste"_s,
                               u"-metadata"_s, u"track=3/12"_s, u"-metadata"_s, u"genre=Rock"_s, u"-metadata"_s, u"date=2023"_s};
        const QStringList src{u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=frequency=330:sample_rate=44100:duration=3"_s, u"-ac"_s, u"2"_s};
        QVERIFY(ff(src + QStringList{u"-c:a"_s, u"libmp3lame"_s, u"-b:a"_s, u"128k"_s} + meta + QStringList{p("musica.mp3")}));
        QVERIFY(ff(src + QStringList{u"-c:a"_s, u"flac"_s} + meta + QStringList{p("musica.flac")}));
        auto* t = openAndWait({p("musica.mp3")});
        QVERIFY(t);
        QCOMPARE(groupsOf(t), (QStringList{u"Descrição"_s, u"Mídia"_s, u"Áudio"_s, u"Origem"_s, u"Conteúdo"_s, u"Arquivo"_s}));
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Comprimento"_s), u"00:00:03"_s);
        QCOMPARE(valueOf(t, u"Áudio"_s, u"Taxa de bits"_s), u"128kbps"_s);
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Artistas participantes"_s), u"Ana Autora"_s);
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Álbum"_s), u"Album Teste"_s);
        QCOMPARE(valueOf(t, u"Mídia"_s, u"Número"_s), u"3"_s);
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Título"_s), u"Cancao de Teste"_s);
        auto* f = openAndWait({p("musica.flac")});
        QVERIFY(f);
        QCOMPARE(rowsOf(f, u"Áudio"_s), QStringList{u"Taxa de bits"_s});   // measured: the FLAC list has only the bit rate in Áudio
        QCOMPARE(valueOf(f, u"Mídia"_s, u"Data de lançamento"_s), u"2023"_s);
        QCOMPARE(valueOf(f, u"Mídia"_s, u"Gênero"_s), u"Rock"_s);
    }
    void pdfAndDocxMetadata() {
        QVERIFY(docx(p("documento.docx")));
        auto* t = openAndWait({p("documento.docx")});
        QVERIFY(t);
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Título"_s), u"Titulo do Documento"_s);
        QCOMPARE(valueOf(t, u"Origem"_s, u"Autores"_s), u"Ana Autora"_s);
        QCOMPARE(valueOf(t, u"Origem"_s, u"Salvo por"_s), u"Bruno Editor"_s);
        QCOMPARE(valueOf(t, u"Conteúdo"_s, u"Páginas"_s), u"4"_s);
        QCOMPARE(valueOf(t, u"Conteúdo"_s, u"Contagem de palavras"_s), u"1234"_s);
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Assunto"_s), u"<hidden>"_s);   // "*" rows stay hidden without a value
        if(FD::toolPath(QStringLiteral("pdfinfo")).isEmpty()) QSKIP("pdfinfo not installed");
        QVERIFY(write(p("documento.pdf"), pdf3Pages()));
        auto* d = openAndWait({p("documento.pdf")});
        QVERIFY(d);
        QCOMPARE(valueOf(d, u"Conteúdo"_s, u"Páginas"_s), u"3"_s);
        QCOMPARE(valueOf(d, u"Origem"_s, u"Autores"_s), u"Ana Autora"_s);
        QCOMPARE(valueOf(d, u"Descrição"_s, u"Título"_s), u"Relatorio Anual"_s);
    }
    void documentWithoutMetadataLooksLikeWindows() {   // measured: no handler on the VM, only "Arquivo"
        QVERIFY(write(p("vazio.pdf"), "%PDF-1.4\n%%EOF\n"));
        auto* t = openAndWait({p("vazio.pdf")});
        QVERIFY(t);
        QCOMPARE(groupsOf(t), QStringList{u"Arquivo"_s});
    }
    void fontNameTable() {
        const QString font = QStringLiteral("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
        if(!QFile::exists(font)) QSKIP("DejaVuSans.ttf not installed");
        QVERIFY(QFile::copy(font, p("fonte.ttf")));
        auto* t = openAndWait({p("fonte.ttf")});
        QVERIFY(t);
        QCOMPARE(groupsOf(t), QStringList{u"Descrição"_s});   // measured: a font has no "Arquivo" group
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Título"_s), u"DejaVu Sans"_s);
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Inserção de fonte"_s), u"Instalável"_s);
        QVERIFY(!valueOf(t, u"Descrição"_s, u"Versão do arquivo"_s).isEmpty());
    }

    // ---- without ffprobe: the own header parsers still give the frame size, length, channels and sample rate (owner's example: videos show
    // their dimensions). Fixtures made by ffmpeg (skips without it); the values are those ffprobe/Windows report for the same files.
    void ownParsersWithoutFfprobe() {
        if(ffmpeg_.isEmpty()) QSKIP("ffmpeg not installed (fixtures)");
        const QStringList v{u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc=size=320x240:rate=30000/1001:duration=2"_s};
        const QStringList a{u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=frequency=440:sample_rate=44100:duration=2"_s, u"-ac"_s, u"2"_s};
        const QStringList a3{u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=frequency=440:sample_rate=44100:duration=3"_s, u"-ac"_s, u"2"_s};
        const QStringList x264{u"-c:v"_s, u"libx264"_s, u"-preset"_s, u"ultrafast"_s};
        QVERIFY(ff(v + a + x264 + QStringList{u"-c:a"_s, u"aac"_s, p("n.mp4")}));
        QVERIFY(ff(v + a + x264 + QStringList{u"-c:a"_s, u"aac"_s, p("n.mov")}));
        QVERIFY(ff(v + a + x264 + QStringList{u"-c:a"_s, u"aac"_s, p("n.mkv")}));
        QVERIFY(ff(QStringList{u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc=size=320x240:rate=25:duration=2"_s} + a +
                   QStringList{u"-c:v"_s, u"libvpx"_s, u"-b:v"_s, u"200k"_s, u"-c:a"_s, u"libvorbis"_s, p("n.webm")}));
        QVERIFY(ff(a3 + QStringList{u"-c:a"_s, u"aac"_s, u"-b:a"_s, u"128k"_s, p("n.m4a")}));
        QVERIFY(ff(a3 + QStringList{u"-c:a"_s, u"libmp3lame"_s, u"-b:a"_s, u"128k"_s, u"-metadata"_s, u"title=T"_s, p("n.mp3")}));
        QVERIFY(ff(a3 + QStringList{u"-c:a"_s, u"flac"_s, p("n.flac")}));
        QVERIFY(ff(a3 + QStringList{u"-c:a"_s, u"libvorbis"_s, p("n.ogg")}));
        QVERIFY(ff(QStringList{u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=frequency=440:sample_rate=48000:duration=3"_s, u"-ac"_s, u"1"_s, u"-c:a"_s, u"libopus"_s, p("n.opus")}));
        FD::setToolPath(QStringLiteral("ffprobe"), QString());
        std::atomic<bool> cancel{false};
        auto x = [&](const char* name) { return FD::extract(QFile::encodeName(p(name)), FD::kindFor(QString::fromUtf8(name)), cancel); };
        const QString st = u"2 (estéreo)"_s, k44 = u"44.100 kHz"_s;
        struct Want { const char* file; const char* key; QString value; };
        const QList<Want> want{
            {"n.mp4", "Video.FrameWidth", u"320"_s}, {"n.mp4", "Video.FrameHeight", u"240"_s}, {"n.mp4", "Media.Duration", u"00:00:02"_s},
            {"n.mp4", "Video.FrameRate", u"29.97 quadros/segundo"_s}, {"n.mp4", "Audio.ChannelCount", st}, {"n.mp4", "Audio.SampleRate", k44},
            {"n.mov", "Video.FrameWidth", u"320"_s}, {"n.mov", "Media.Duration", u"00:00:02"_s}, {"n.mov", "Audio.SampleRate", k44},
            {"n.mkv", "Video.FrameWidth", u"320"_s}, {"n.mkv", "Video.FrameHeight", u"240"_s}, {"n.mkv", "Media.Duration", u"00:00:02"_s},
            {"n.mkv", "Audio.ChannelCount", st}, {"n.mkv", "Audio.SampleRate", k44},
            {"n.webm", "Video.FrameWidth", u"320"_s}, {"n.webm", "Video.FrameHeight", u"240"_s}, {"n.webm", "Media.Duration", u"00:00:02"_s},
            {"n.m4a", "Media.Duration", u"00:00:03"_s}, {"n.m4a", "Audio.ChannelCount", st}, {"n.m4a", "Audio.SampleRate", k44},
            {"n.mp3", "Media.Duration", u"00:00:03"_s}, {"n.mp3", "Audio.EncodingBitrate", u"128kbps"_s}, {"n.mp3", "Audio.ChannelCount", st},
            {"n.mp3", "Audio.SampleRate", k44},
            {"n.flac", "Media.Duration", u"00:00:03"_s}, {"n.flac", "Audio.ChannelCount", st}, {"n.flac", "Audio.SampleRate", k44},
            {"n.ogg", "Media.Duration", u"00:00:03"_s}, {"n.ogg", "Audio.ChannelCount", st}, {"n.ogg", "Audio.SampleRate", k44},
            {"n.opus", "Media.Duration", u"00:00:03"_s}, {"n.opus", "Audio.ChannelCount", u"1 (mono)"_s}, {"n.opus", "Audio.SampleRate", u"48.000 kHz"_s}};
        QStringList bad;
        QHash<QString, FD::Values> cache;
        for(const auto& w : want) {
            const QString f = QString::fromUtf8(w.file);
            if(!cache.contains(f)) cache.insert(f, x(w.file));
            const QString got = cache[f].value(QString::fromUtf8(w.key));
            if(got != w.value) bad << f + u' ' + QString::fromUtf8(w.key) + u": want "_s + w.value + u" got "_s + got;
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(u'\n')));
        // the dialog shows them too (Vídeo group of an MP4 with no ffprobe)
        auto* t = openAndWait({p("n.mp4")});
        QVERIFY(t);
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Largura do quadro"_s), u"320"_s);
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Comprimento"_s), u"00:00:02"_s);
        // light fuzz of the own parsers: bit flips in the headers and cuts, every container
        QRandomGenerator rng(77);
        QElapsedTimer clock;
        clock.start();
        for(const char* name : {"n.mp4", "n.mkv", "n.webm", "n.m4a", "n.mp3", "n.flac", "n.ogg", "n.opus"}) {
            QFile f(p(name));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray good = f.readAll();
            const QString ext = QFileInfo(f).suffix();
            for(int i = 0; i < 60; ++i) {
                QByteArray b = good;
                const int flips = 1 + int(rng.bounded(12));
                for(int k = 0; k < flips; ++k) {
                    const qsizetype at = rng.bounded(2) ? qsizetype(rng.bounded(qMin<qsizetype>(b.size(), 4096))) : qsizetype(rng.bounded(b.size()));
                    b[at] = char(rng.bounded(256));
                }
                if(i % 4 == 0) b.truncate(qsizetype(rng.bounded(b.size())));
                QVERIFY(write(p("fz.") + ext, b));
                FD::extract(QFile::encodeName(p("fz.") + ext), FD::kindFor(u"fz."_s + ext), cancel);
            }
        }
        QVERIFY2(clock.elapsed() < 60000, "the parser fuzz took too long");
    }

    // ---- several files: the common rows, "(diversos valores)"
    void multipleFilesShowCommonRows() {
        QVERIFY(write(p("m1.jpg"), jpegWithExif(64, 48)));
        QImage img(32, 16, QImage::Format_RGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(p("m2.png")));
        auto* t = openAndWait({p("m1.jpg"), p("m2.png")});
        QVERIFY2(t, "a multi-selection of files has a Detalhes tab");
        QVERIFY(!rowsOf(t, u"Descrição"_s).contains(u"Assunto"_s));   // measured: JPEG + PNG lose Assunto
        QCOMPARE(valueOf(t, u"Descrição"_s, u"Título"_s), u"(diversos valores)"_s);
        QCOMPARE(valueOf(t, u"Imagem"_s, u"Dimensões"_s), u"(diversos valores)"_s);
        QCOMPARE(valueOf(t, u"Origem"_s, u"Tirada Em"_s), u"17/05/2024 14:23"_s);   // measured: the one date wins
        QCOMPARE(valueOf(t, u"Arquivo"_s, u"Nome"_s), u"(diversos valores)"_s);
        const qint64 sum = QFileInfo(p("m1.jpg")).size() + QFileInfo(p("m2.png")).size();
        QCOMPARE(valueOf(t, u"Arquivo"_s, u"Tamanho"_s), ExplorerDetails::formatSize(sum, QLocale(QLocale::Portuguese, QLocale::Brazil)));
    }

    // ---- robustness
    void missingToolsDoNotBreak() {
        FD::setToolPath(QStringLiteral("ffprobe"), QString());
        FD::setToolPath(QStringLiteral("pdfinfo"), p("no-such-pdfinfo"));
        QVERIFY(write(p("x.mp4"), QByteArray(4096, 'x')));
        QVERIFY(write(p("x.pdf"), pdf3Pages()));
        auto* t = openAndWait({p("x.mp4")});
        QVERIFY(t);
        QCOMPARE(valueOf(t, u"Vídeo"_s, u"Comprimento"_s), QString());   // shown empty, like the corrupt MP4 on the VM
        QCOMPARE(valueOf(t, u"Arquivo"_s, u"Tamanho"_s), u"4,00 KB"_s);   // the Details size format (no byte count)
        auto* d = openAndWait({p("x.pdf")});
        QVERIFY(d);
        QCOMPARE(groupsOf(d), QStringList{u"Arquivo"_s});
    }
    void corruptFilesNeverHangNorCrash() {
        const QByteArray good = jpegWithExif(64, 48);
        QRandomGenerator rng(1234);
        std::atomic<bool> cancel{false};
        QElapsedTimer clock;
        clock.start();
        for(int i = 0; i < 400; ++i) {   // bit flips and cuts of a JPEG with EXIF (the parser walks offsets from the file)
            QByteArray b = good;
            const int flips = 1 + int(rng.bounded(8));
            for(int k = 0; k < flips; ++k) b[int(rng.bounded(qMin<qsizetype>(b.size(), 700)))] = char(rng.bounded(256));
            if(i % 3 == 0) b.truncate(int(rng.bounded(b.size())));
            QVERIFY(write(p("fz.jpg"), b));
            FD::extract(QFile::encodeName(p("fz.jpg")), FD::Kind::Photo, cancel);
            QVERIFY(write(p("fz.tif"), b.mid(12)));
            FD::extract(QFile::encodeName(p("fz.tif")), FD::Kind::Photo, cancel);
        }
        for(const auto& [name, kind] : {std::pair{"r.docx", FD::Kind::Office}, {"r.odt", FD::Kind::OpenDocument}, {"r.ttf", FD::Kind::Font},
                                        {"r.wav", FD::Kind::Wav}, {"r.png", FD::Kind::Png}, {"r.webp", FD::Kind::Photo}, {"r.pdf", FD::Kind::Pdf},
                                        {"r.mp4", FD::Kind::Video}}) {
            for(int i = 0; i < 20; ++i) {
                QByteArray b(int(rng.bounded(4096)), 0);
                for(auto& c : b) c = char(rng.bounded(256));
                if(i % 2 == 0) b.prepend(kind == FD::Kind::Office || kind == FD::Kind::OpenDocument ? QByteArray("PK\x03\x04", 4)
                                         : kind == FD::Kind::Wav ? QByteArray("RIFF\xff\xff\xff\x7fWAVEfmt ", 16)
                                         : kind == FD::Kind::Font ? QByteArray("\x00\x01\x00\x00\x00\x40", 6) : QByteArray("\x89PNG", 4));
                QVERIFY(write(p(name), b));
                FD::extract(QFile::encodeName(p(name)), kind, cancel);
            }
        }
        QVERIFY2(clock.elapsed() < 60000, "the fuzz loop took too long");
        // a FIFO with an image name: never opened for reading (O_NONBLOCK + regular-file check)
        QVERIFY(::mkfifo(QFile::encodeName(p("fifo.jpg")).constData(), 0600) == 0);
        clock.restart();
        FD::extract(QFile::encodeName(p("fifo.jpg")), FD::Kind::Photo, cancel);
        QVERIFY(clock.elapsed() < 2000);
    }
    void closingMidExtractionIsSafe() {   // the dialog goes away while the worker still runs: no result reaches it, no crash
        QVERIFY(write(p("slow.jpg"), jpegWithExif(64, 48)));
        FD::setExtractionDelayForTests(400);
        for(int i = 0; i < 5; ++i) {
            QPointer<QDialog> d = open({p("slow.jpg")});
            QVERIFY(d);
            auto* t = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"));
            QVERIFY(t->property("explorerDetailsPending").toBool());
            QCOMPARE(FD::runningWorkersForTests(), 1);
            if(i % 2) d->close(); else delete d.data();   // WA_DeleteOnClose and a direct delete
            QTest::qWait(30);
        }
        QTRY_COMPARE_WITH_TIMEOUT(FD::runningWorkersForTests(), 0, 5000);   // the cancel is seen within a 10 ms slice
        QTest::qWait(100);   // any stray queued result would run (and crash) here
    }
    void dialogOpensBeforeTheValues() {   // the tab is built at once; the type values come from the worker
        QVERIFY(write(p("late.jpg"), jpegWithExif(64, 48)));
        FD::setExtractionDelayForTests(300);
        auto* d = open({p("late.jpg")});
        auto* t = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"));
        QCOMPARE(valueOf(t, u"Imagem"_s, u"Dimensões"_s), QString());          // not yet
        QCOMPARE(valueOf(t, u"Arquivo"_s, u"Nome"_s), u"late.jpg"_s);          // stat rows right away
        QTRY_COMPARE_WITH_TIMEOUT(valueOf(t, u"Imagem"_s, u"Dimensões"_s), u"64 x 48"_s, 5000);
    }

    // ---- cost on the GUI thread (one core): the type-specific part of opening Properties stays under 20 ms
    void guiThreadCostOfBigFiles() {
        // 4K JPEG (the old Details tab decoded the whole picture on the GUI thread)
        QImage big(3840, 2160, QImage::Format_RGB32);
        big.fill(QColor(10, 120, 200));
        QVERIFY(big.save(p("4k.jpg"), "jpeg", 90));
        QVERIFY(write(p("ref.txt"), "x"));
        // 1 GB MP4: a real header, then a sparse tail (nothing reads it)
        QString mp4;
        if(!ffmpeg_.isEmpty()
           && ff({u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc=size=640x360:rate=25:duration=1"_s, u"-c:v"_s, u"libx264"_s, u"-preset"_s, u"ultrafast"_s,
                  u"-movflags"_s, u"+faststart"_s, p("1g.mp4")})) {
            QFile f(p("1g.mp4"));
            QVERIFY(f.open(QIODevice::ReadWrite) && f.resize(qint64(1) << 30));
            mp4 = p("1g.mp4");
        }
        auto cost = [&](const QString& path) {
            double best = 1e9;
            for(int i = 0; i < 3; ++i) {
                const double c0 = threadCpuMs();
                auto* d = open({path});
                auto* t = d->findChild<QTreeWidget*>(QStringLiteral("propsDetails"));
                QCoreApplication::processEvents();
                double c = threadCpuMs() - c0;   // open + first event turn
                QElapsedTimer wall;
                wall.start();
                while(t->property("explorerDetailsPending").toBool() && wall.elapsed() < 10000) QTest::qWait(5);
                const double c1 = threadCpuMs();
                QCoreApplication::processEvents();
                c += threadCpuMs() - c1;   // applying the values
                qInfo("details %s: GUI open %.1f ms CPU, values after %lld ms wall", qPrintable(QFileInfo(path).fileName()), c, wall.elapsed());
                delete d;
                best = qMin(best, c);
            }
            return best;
        };
        const double ref = cost(p("ref.txt"));
        const double jpg = cost(p("4k.jpg"));
        qInfo("GUI-thread CPU: txt %.1f ms, 4K JPEG %.1f ms (difference %.1f ms)", ref, jpg, jpg - ref);
        QVERIFY2(jpg - ref < 20, qPrintable(QStringLiteral("4K JPEG costs %1 ms more GUI CPU than a text file").arg(jpg - ref)));
        if(!mp4.isEmpty()) {
            const double v = cost(mp4);
            qInfo("GUI-thread CPU: 1 GB MP4 %.1f ms (difference %.1f ms)", v, v - ref);
            QVERIFY2(v - ref < 20, qPrintable(QStringLiteral("1 GB MP4 costs %1 ms more GUI CPU than a text file").arg(v - ref)));
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(auto [k, v] : {std::pair{"HOME", "home"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_DATA_HOME", "data"}, {"XDG_CACHE_HOME", "cache"},
                       {"XDG_STATE_HOME", "state"}, {"XDG_RUNTIME_DIR", "runtime"}}) {
        const auto d = isolated.filePath(QString::fromLatin1(v));
        if(!QDir().mkpath(d)) return 2;
        qputenv(k, d.toUtf8());
    }
    QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qputenv("EXPLORER_PROPS_SCREEN", "3000x2000");
    qputenv("TZ", "America/Sao_Paulo");
    qunsetenv("EXPLORER_ICON_SET");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());
    FileDetailsTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_filedetails.moc"
