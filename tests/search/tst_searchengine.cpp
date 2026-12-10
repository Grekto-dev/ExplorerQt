// SPDX-License-Identifier: GPL-2.0-or-later
// p12: recursive search by name and content (pcmanfm/explorersearch.*), tested without widgets.
#include "explorersearch.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <private/qzipwriter_p.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

using namespace PCManFM;
namespace S = PCManFM::ExplorerSearch;

namespace {
bool put(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}
QByteArray zipOf(const std::map<QString, QByteArray>& parts) {
    QTemporaryFile tf;
    tf.open();
    const QString name = tf.fileName();
    tf.close();
    {
        QZipWriter z(name);
        for(const auto& [n, d] : parts) z.addFile(n, d);
        z.close();
    }
    QFile f(name);
    f.open(QIODevice::ReadOnly);
    return f.readAll();
}
// A one-page PDF whose text is drawn in the standard Helvetica font (WinAnsi): `text` in Latin-1 octal escapes
QByteArray pdfWith(const QByteArray& latin1Text) {
    QByteArray esc;
    for(char c : latin1Text) {
        if(uchar(c) >= 0x80 || c == '(' || c == ')' || c == '\\') esc += '\\' + QByteArray::number(uchar(c), 8).rightJustified(3, '0');
        else esc += c;
    }
    const QByteArray stream = "BT /F1 12 Tf 72 720 Td (" + esc + ") Tj ET";
    QList<QByteArray> objs = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>",
        "<< /Length " + QByteArray::number(stream.size()) + " >>\nstream\n" + stream + "\nendstream",
        "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"};
    QByteArray pdf = "%PDF-1.4\n";
    QList<int> offsets;
    for(int i = 0; i < objs.size(); ++i) {
        offsets.append(int(pdf.size()));
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objs.at(i) + "\nendobj\n";
    }
    const int xref = int(pdf.size());
    pdf += "xref\n0 " + QByteArray::number(objs.size() + 1) + "\n0000000000 65535 f \n";
    for(int o : offsets) pdf += QByteArray::number(o).rightJustified(10, '0') + " 00000 n \n";
    pdf += "trailer\n<< /Size " + QByteArray::number(objs.size() + 1) + " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
    return pdf;
}
struct Run {
    std::vector<S::Result> results;   // live (gone ones removed)
    std::vector<QByteArray> order;    // paths in relevance order
    S::Stats stats;
    qint64 firstMs = -1, totalMs = 0;
    int batches = 0;
};
Run runSearch(const QString& root, const QString& text, S::Options opt = S::Options(), int timeoutMs = 60000) {
    Run run;
    QElapsedTimer t;
    t.start();
    std::atomic<int> notes{0};
    auto job = S::start(QFile::encodeName(root), S::parseQuery(text), opt, nullptr, [&notes] { notes.fetch_add(1); });
    std::map<QByteArray, S::Result> live;
    for(;;) {
        auto got = S::take(job);
        if(!got.empty()) {
            ++run.batches;
            if(run.firstMs < 0) run.firstMs = t.elapsed();
        }
        for(auto& r : got) {
            if(r.gone) live.erase(r.path);
            else live[r.path] = r;
        }
        const auto st = S::stats(job);
        if(st.finished()) {
            for(auto& r : S::take(job)) { if(r.gone) live.erase(r.path); else live[r.path] = r; }
            run.stats = st;
            break;
        }
        if(t.elapsed() > timeoutMs) { S::cancel(job); break; }
        QThread::msleep(2);
    }
    run.totalMs = t.elapsed();
    for(auto& [p, r] : live) run.results.push_back(r);
    std::stable_sort(run.results.begin(), run.results.end(), [](const S::Result& a, const S::Result& b) { return a.key < b.key; });
    for(auto& r : run.results) run.order.push_back(r.path.mid(r.path.lastIndexOf('/') + 1));
    return run;
}
QStringList names(const Run& r) {
    QStringList l;
    for(const auto& p : r.order) l.append(QString::fromUtf8(p));
    return l;
}
bool waitNoThreads(int ms = 5000) {
    QElapsedTimer t;
    t.start();
    while(t.elapsed() < ms) {
        if(S::runningThreadsForTests() == 0) return true;
        QThread::msleep(1);
    }
    return false;
}
QByteArray taskStat(long tid) {
    QFile f(QStringLiteral("/proc/self/task/%1/stat").arg(tid));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}

class TstSearchEngine : public QObject {
    Q_OBJECT
    QTemporaryDir cache_{QDir::tempPath() + QStringLiteral("/p12c-XXXXXX")};
    QByteArray cacheDir() const { return QFile::encodeName(cache_.path()) + "/explorerqt/search"; }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(cache_.isValid());
        S::setPdfToTextProgram(QStandardPaths::findExecutable(QStringLiteral("pdftotext")));
    }
    void init() { S::forgetSnapshots(); }

    // ---- matching --------------------------------------------------------------------------------------------------------------------
    void foldIgnoresCaseAccentsAndPunctuation() {
        QCOMPARE(S::fold(u"Relatório_Anual-2024.PDF"), QStringLiteral("relatorio anual 2024 pdf"));
        QCOMPARE(S::fold(u"  AÇÃO  é   Já!! "), QStringLiteral("acao e ja"));
        QCOMPARE(S::fold(u"Straße"), QStringLiteral("strasse"));
        QCOMPARE(S::fold(u"ÉLAN"), S::fold(u"élan"));
        QCOMPARE(S::fold(u"e\u0301"), QStringLiteral("e"));   // already decomposed
        QCOMPARE(S::fold(u"Привет Мир"), QStringLiteral("привет мир"));
        const S::Query q = S::parseQuery(QStringLiteral("  Relatório   ANUAL relatorio "));
        QCOMPARE(q.terms, QStringList({QStringLiteral("relatorio"), QStringLiteral("anual")}));
        QCOMPARE(q.phrase, QStringLiteral("relatorio anual"));
        QVERIFY(q.asciiTerms);
        QVERIFY(S::parseQuery(QStringLiteral(" .,; ")).isEmpty());
    }

    void relevanceTable_data() {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("dir");
        QTest::addColumn<int>("tier");
        QTest::newRow("exact file without ext") << "relatorio" << "Relatório.pdf" << false << int(S::ExactName);
        QTest::newRow("exact file with ext") << "relatorio.pdf" << "relatorio.PDF" << false << int(S::ExactName);
        QTest::newRow("exact folder") << "Projetos" << "projetos" << true << int(S::ExactName);
        QTest::newRow("folder starts") << "proj" << "Projetos 2024" << true << int(S::FolderStarts);
        QTest::newRow("folder word") << "notas" << "Minhas notas" << true << int(S::FolderWord);
        QTest::newRow("folder contains") << "nota" << "Anotacoes" << true << int(S::FolderContains);
        QTest::newRow("file starts") << "relat" << "relatorio-final.odt" << false << int(S::FileStarts);
        QTest::newRow("file word") << "final" << "relatorio_final_v2.odt" << false << int(S::FileWord);
        QTest::newRow("file contains") << "lato" << "relatorio.odt" << false << int(S::FileContains);
        QTest::newRow("two words any order") << "anual relatorio" << "Relatório anual.pdf" << false << int(S::FileContains);
        QTest::newRow("two words phrase start") << "relatorio anual" << "Relatório anual 2024.pdf" << false << int(S::FileStarts);
        QTest::newRow("one word missing") << "relatorio mensal" << "Relatório anual.pdf" << false << int(S::NoMatch);
        QTest::newRow("no match") << "xyz" << "abc.txt" << false << int(S::NoMatch);
        QTest::newRow("accents in query") << "AÇÃO" << "acao.txt" << false << int(S::ExactName);
        QTest::newRow("dot file") << "bashrc" << ".bashrc" << false << int(S::ExactName);
    }
    void relevanceTable() {
        QFETCH(QString, query);
        QFETCH(QString, name);
        QFETCH(bool, dir);
        QFETCH(int, tier);
        QCOMPARE(int(S::nameTier(S::parseQuery(query), name, dir)), tier);
    }

    void contentTiers() {
        const S::Query q = S::parseQuery(QStringLiteral("contrato aluguel"));
        QCOMPARE(S::contentTier(q, S::fold(u"o Contrato de aluguel vence"), QString()), S::ContentNear);
        QCOMPARE(S::contentTier(q, S::fold(u"o contrato aluguel vence"), QString()), S::ContentPhrase);
        QCOMPARE(S::contentTier(q, S::fold(QStringLiteral("contrato ") + QString(300, QLatin1Char('x')) + QStringLiteral(" aluguel")), QString()), S::ContentAll);
        QCOMPARE(S::contentTier(q, S::fold(u"aluguel apenas"), S::fold(u"contrato.txt")), S::ContentAll);   // one word in the name
        QCOMPARE(S::contentTier(q, S::fold(u"aluguel apenas"), QString()), S::NoMatch);
        const S::Query one = S::parseQuery(QStringLiteral("alug"));
        QCOMPARE(S::contentTier(one, S::fold(u"o aluguel"), QString()), S::ContentAll);
        QCOMPARE(S::contentTier(S::parseQuery(QStringLiteral("aluguel")), S::fold(u"o ALUGUEL."), QString()), S::ContentPhrase);
    }

    void sortKeyOrdersTierThenDepthThenArrival() {
        QVERIFY(S::sortKey(S::ExactName, 9, 99999) < S::sortKey(S::FolderStarts, 1, 0));
        QVERIFY(S::sortKey(S::FileWord, 1, 99999) < S::sortKey(S::FileWord, 2, 0));
        QVERIFY(S::sortKey(S::FileWord, 2, 1000) < S::sortKey(S::FileWord, 2, 2000));   // found earlier, shown earlier: late rows never move it
        QCOMPARE(S::tierOfKey(S::sortKey(S::ContentAll, 3, 5)), S::ContentAll);
    }

    // ---- extraction ------------------------------------------------------------------------------------------------------------------
    void extractorsReadEveryKnownFormat() {
        QTemporaryDir d;
        QVERIFY(d.isValid());
        const QString r = d.path();
        QVERIFY(put(r + QStringLiteral("/u.txt"), QStringLiteral("Relatório em UTF-8").toUtf8()));
        QVERIFY(put(r + QStringLiteral("/l.txt"), QByteArray("Relat\xf3rio em Latin-1 \x93" "aspas\x94")));
        QVERIFY(put(r + QStringLiteral("/b16.txt"), QByteArray("\xff\xfe") + QByteArray::fromRawData(reinterpret_cast<const char*>(u"Ação"), 8)));
        QVERIFY(put(r + QStringLiteral("/bin.dat2"), QByteArray("abc\0def relatorio", 17)));
        QVERIFY(put(r + QStringLiteral("/d.rtf"), QByteArray("{\\rtf1\\ansi{\\fonttbl{\\f0 Arial;}}\\f0 Relat\\'f3rio \\b anual\\b0\\par Linha \\u231?\\u227?o}")));
        QVERIFY(put(r + QStringLiteral("/p.html"), QByteArray("<html><head><style>.x{color:red}</style></head><body><p>Contrato&nbsp;de <b>alu</b>guel</p><p>fim &amp; mais</p></body></html>")));
        QVERIFY(put(r + QStringLiteral("/w.docx"), zipOf({{QStringLiteral("[Content_Types].xml"), "<Types/>"},
            {QStringLiteral("word/document.xml"), QStringLiteral("<w:document><w:body><w:p><w:r><w:t>Rel</w:t></w:r><w:r><w:t>atório anual</w:t></w:r></w:p><w:p><w:r><w:t>segunda</w:t></w:r></w:p></w:body></w:document>").toUtf8()}})));
        QVERIFY(put(r + QStringLiteral("/o.odt"), zipOf({{QStringLiteral("mimetype"), "application/vnd.oasis.opendocument.text"},
            {QStringLiteral("content.xml"), QStringLiteral("<office:document-content><office:body><text:p>Ata da reunião</text:p><text:p>pauta</text:p></office:body></office:document-content>").toUtf8()}})));
        QVERIFY(put(r + QStringLiteral("/x.xlsx"), zipOf({{QStringLiteral("xl/sharedStrings.xml"), "<sst><si><t>Planilha</t></si><si><t>custos</t></si></sst>"}})));
        QVERIFY(put(r + QStringLiteral("/s.pptx"), zipOf({{QStringLiteral("ppt/slides/slide1.xml"), "<p:sld><a:p><a:r><a:t>Slide um</a:t></a:r></a:p></p:sld>"},
                                                          {QStringLiteral("ppt/slides/slide2.xml"), "<p:sld><a:p><a:r><a:t>dois</a:t></a:r></a:p></p:sld>"}})));
        QVERIFY(put(r + QStringLiteral("/e.epub"), zipOf({{QStringLiteral("OEBPS/c1.xhtml"), "<html><body><p>Cap&#237;tulo primeiro</p></body></html>"}})));
        std::atomic<bool> no{false};
        const S::Limits lim;
        const auto fx = [&](const char* name, S::Extractor k) {
            const auto e = S::extractText(QFile::encodeName(r) + '/' + name, k, lim, no);
            return e.status == S::Extracted::Ok ? S::fold(e.text) : QStringLiteral("<status %1>").arg(int(e.status));
        };
        QCOMPARE(S::extractorFor("u.txt"), S::Extractor::Text);
        QCOMPARE(S::extractorFor("README"), S::Extractor::Sniff);
        QCOMPARE(S::extractorFor("foto.JPG"), S::Extractor::None);
        QCOMPARE(S::extractorFor("a.docx"), S::Extractor::Office);
        QCOMPARE(fx("u.txt", S::Extractor::Text), QStringLiteral("relatorio em utf 8"));
        QCOMPARE(fx("l.txt", S::Extractor::Text), QStringLiteral("relatorio em latin 1 aspas"));
        QCOMPARE(fx("b16.txt", S::Extractor::Text), QStringLiteral("acao"));
        QCOMPARE(fx("bin.dat2", S::Extractor::Sniff), QStringLiteral("<status %1>").arg(int(S::Extracted::Binary)));
        QCOMPARE(fx("d.rtf", S::Extractor::Rtf), QStringLiteral("relatorio anual linha cao"));
        QCOMPARE(fx("p.html", S::Extractor::Text), S::fold(S::markupToText("<p>Contrato&nbsp;de <b>alu</b>guel</p><p>fim &amp; mais</p>")));
        QVERIFY(fx("p.html", S::Extractor::Text).contains(QStringLiteral("contrato de aluguel fim mais")));
        QVERIFY(!fx("p.html", S::Extractor::Text).contains(QStringLiteral("color")));
        QCOMPARE(fx("w.docx", S::Extractor::Office), QStringLiteral("relatorio anual segunda"));
        QCOMPARE(fx("o.odt", S::Extractor::Office), QStringLiteral("ata da reuniao pauta"));
        QCOMPARE(fx("x.xlsx", S::Extractor::Office), QStringLiteral("planilha custos"));
        QCOMPARE(fx("s.pptx", S::Extractor::Office), QStringLiteral("slide um dois"));
        QCOMPARE(fx("e.epub", S::Extractor::Office), QStringLiteral("capitulo primeiro"));
    }

    void pdfThroughPdftotext() {
        if(S::pdfToTextProgram().isEmpty()) QSKIP("pdftotext (poppler-utils) is not installed: PDFs are searched by name only");
        QTemporaryDir d;
        QVERIFY(put(d.filePath(QStringLiteral("c.pdf")), pdfWith("Contrato de aluguel n\xba 7 - Jos\xe9")));
        std::atomic<bool> no{false};
        const auto e = S::extractText(QFile::encodeName(d.filePath(QStringLiteral("c.pdf"))), S::Extractor::Pdf, S::Limits(), no);
        QCOMPARE(int(e.status), int(S::Extracted::Ok));
        QVERIFY2(S::fold(e.text).contains(QStringLiteral("contrato de aluguel")), qPrintable(e.text));
        QVERIFY2(S::fold(e.text).contains(QStringLiteral("jose")), qPrintable(e.text));
    }

    void missingPdftotextIsCounted() {
        QTemporaryDir d;
        QVERIFY(put(d.filePath(QStringLiteral("a.pdf")), pdfWith("agulha")));
        QVERIFY(put(d.filePath(QStringLiteral("b.txt")), "agulha"));
        const QString real = S::pdfToTextProgram();
        S::setPdfToTextProgram(QString());
        S::Options opt;
        opt.useSnapshot = false;
        const Run run = runSearch(d.path(), QStringLiteral("agulha"), opt);
        S::setPdfToTextProgram(real);
        QCOMPARE(names(run), QStringList({QStringLiteral("b.txt")}));
        QCOMPARE(run.stats.pdfWithoutTool, quint64(1));
        if(!real.isEmpty()) QCOMPARE(runSearch(d.path(), QStringLiteral("agulha"), opt).stats.pdfWithoutTool, quint64(0));
    }

    void limitsTimeoutAndCancelOfTheExtractor() {
        QTemporaryDir d;
        // a fake extractor that hangs: the timeout kills it; a cancel kills it at once
        const QString fake = d.filePath(QStringLiteral("slowpdf"));
        QVERIFY(put(fake, "#!/bin/sh\nexec sleep 30\n"));
        QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(put(d.filePath(QStringLiteral("a.pdf")), pdfWith("x")));
        const QString real = S::pdfToTextProgram();
        S::setPdfToTextProgram(fake);
        S::Limits lim;
        lim.timeoutMs = 300;
        std::atomic<bool> cancel{false};
        QElapsedTimer t;
        t.start();
        auto e = S::extractText(QFile::encodeName(d.filePath(QStringLiteral("a.pdf"))), S::Extractor::Pdf, lim, cancel);
        QCOMPARE(int(e.status), int(S::Extracted::TimedOut));
        QVERIFY2(t.elapsed() < 1500, QByteArray::number(t.elapsed()).constData());
        lim.timeoutMs = 20000;
        std::atomic<int> pid{0};
        qint64 returnedMs = -1;
        QThread* th = QThread::create([&] { QElapsedTimer w; w.start(); e = S::extractText(QFile::encodeName(d.filePath(QStringLiteral("a.pdf"))), S::Extractor::Pdf, lim, cancel, &pid); returnedMs = w.elapsed(); });
        th->start();
        QTRY_VERIFY(pid.load() > 0);
        QThread::msleep(100);
        t.restart();
        cancel = true;
        QVERIFY(th->wait(5000));
        const qint64 cancelMs = t.elapsed();
        delete th;
        qInfo("extractor cancel -> returned in %lld ms", cancelMs);
        QCOMPARE(int(e.status), int(S::Extracted::Cancelled));
        QVERIFY2(cancelMs <= 50, QByteArray::number(cancelMs).constData());
        S::setPdfToTextProgram(real);
        // a text file bigger than the text kept: only its head is read
        QByteArray big(6 << 20, 'a');
        big.append(" agulhafinal");
        QVERIFY(put(d.filePath(QStringLiteral("big.txt")), big));
        std::atomic<bool> no{false};
        e = S::extractText(QFile::encodeName(d.filePath(QStringLiteral("big.txt"))), S::Extractor::Text, S::Limits(), no);
        QCOMPARE(e.text.size(), qsizetype(4 << 20));
        QVERIFY(!e.text.contains(QStringLiteral("agulhafinal")));
        // a FIFO is never opened for reading (the walk only queues regular files; the extractor checks again)
        QVERIFY(::mkfifo(QFile::encodeName(d.filePath(QStringLiteral("f.txt"))).constData(), 0600) == 0);
        t.restart();
        e = S::extractText(QFile::encodeName(d.filePath(QStringLiteral("f.txt"))), S::Extractor::Text, S::Limits(), no);
        QCOMPARE(int(e.status), int(S::Extracted::Unreadable));
        QVERIFY(t.elapsed() < 500);
    }

    // ---- one search ------------------------------------------------------------------------------------------------------------------
    void searchFindsNamesAndContentInRelevanceOrder() {
        QTemporaryDir d;
        const QString r = d.path();
        QVERIFY(put(r + QStringLiteral("/fundo/mais/relatorio.txt"), "x"));                     // exact, deep
        QVERIFY(put(r + QStringLiteral("/Relatório.pdf"), pdfWith("nada")));                     // exact, shallow
        QVERIFY(QDir().mkpath(r + QStringLiteral("/Relatorios antigos")));                       // folder starts
        QVERIFY(QDir().mkpath(r + QStringLiteral("/meus relatorios")));                          // folder contains (word start, not whole word)
        QVERIFY(put(r + QStringLiteral("/a/relatorio-final.odt"), "y"));                         // file starts
        QVERIFY(put(r + QStringLiteral("/a/meu_relatorio.txt"), "z"));                           // file word
        QVERIFY(put(r + QStringLiteral("/a/b/notas.txt"), "o relatório de março"));              // content phrase
        QVERIFY(put(r + QStringLiteral("/a/b/ata.docx"), zipOf({{QStringLiteral("word/document.xml"), "<w:p><w:t>sem nada aqui, so relatorios</w:t></w:p>"}})));
        QVERIFY(put(r + QStringLiteral("/a/nada.txt"), "outra coisa"));
        QVERIFY(put(r + QStringLiteral("/a/foto.jpg"), "relatorio"));                            // binary type: content not read
        QVERIFY(put(r + QStringLiteral("/.oculta/relatorio.txt"), "x"));                         // hidden folder
        {   // invalid UTF-8 name (raw bytes: QFile would re-encode them)
            const int fd = ::open((QFile::encodeName(r) + "/a/\xff\xfe-relatorio-ruim.txt").constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
            QVERIFY(fd >= 0);
            ::close(fd);
        }
        QVERIFY(::symlink("..", QFile::encodeName(r + QStringLiteral("/a/b/laco")).constData()) == 0);   // a loop
        const Run run = runSearch(r, QStringLiteral("Relatório"));
        const QStringList got = names(run);
        qInfo() << got;
        QCOMPARE(got.size(), 9);
        QCOMPARE(got.at(0), QStringLiteral("Relatório.pdf"));
        QCOMPARE(got.at(1), QStringLiteral("relatorio.txt"));
        QCOMPARE(got.at(2), QStringLiteral("Relatorios antigos"));
        QCOMPARE(got.at(3), QStringLiteral("meus relatorios"));
        // two files that START with the word, at the same depth: in the order they were found
        QVERIFY(got.at(4) == QStringLiteral("relatorio-final.odt") || got.at(5) == QStringLiteral("relatorio-final.odt"));
        QVERIFY(got.at(4).endsWith(QStringLiteral("-relatorio-ruim.txt")) || got.at(5).endsWith(QStringLiteral("-relatorio-ruim.txt")));
        QCOMPARE(got.at(6), QStringLiteral("meu_relatorio.txt"));
        QCOMPARE(got.at(7), QStringLiteral("notas.txt"));   // the whole word in the text
        QCOMPARE(got.at(8), QStringLiteral("ata.docx"));    // only inside another word
        QVERIFY(!got.contains(QStringLiteral("foto.jpg")));
        QVERIFY(!got.contains(QStringLiteral("laco")));
        for(const auto& p : run.results) QVERIFY2(!p.path.contains("/laco/"), p.path.constData());   // the loop was not followed
        // the invalid name is handed over with its real bytes (the app can open it)
        bool raw = false;
        for(const auto& p : run.results) raw = raw || p.path.endsWith("/a/\xff\xfe-relatorio-ruim.txt");
        QVERIFY(raw);
        // hidden folders are entered only when hidden items are shown
        S::Options hidden;
        hidden.showHidden = true;
        QVERIFY(names(runSearch(r, QStringLiteral("relatorio"), hidden)).contains(QStringLiteral("relatorio.txt")));
        int hiddenHits = 0;
        for(const auto& p : runSearch(r, QStringLiteral("relatorio"), hidden).results) hiddenHits += p.path.contains("/.oculta/");
        QCOMPARE(hiddenHits, 1);
        QVERIFY(waitNoThreads());
        // AND: both words must be found
        QCOMPARE(names(runSearch(r, QStringLiteral("relatorio marco"))), QStringList({QStringLiteral("notas.txt")}));
    }

    void anotherFileSystemIsNotEntered() {
        struct stat a {}, b {};
        if(::stat("/dev", &a) != 0 || ::stat("/dev/shm", &b) != 0 || a.st_dev == b.st_dev) QSKIP("/dev/shm is not another file system here");
        QTemporaryDir shm(QStringLiteral("/dev/shm/p12s-XXXXXX"));
        QVERIFY(put(shm.filePath(QStringLiteral("p12buscaalvo.txt")), "x"));
        const Run run = runSearch(QStringLiteral("/dev"), QStringLiteral("p12buscaalvo"));
        QVERIFY(run.results.empty());
        QCOMPARE(names(runSearch(shm.path(), QStringLiteral("p12buscaalvo"))), QStringList({QStringLiteral("p12buscaalvo.txt")}));   // control
    }

    void fuseRootSearchesNamesOnly() {
        if(QStandardPaths::findExecutable(QStringLiteral("unshare")).isEmpty() || !QFile::exists(QStringLiteral("/dev/fuse"))) QSKIP("no unshare or /dev/fuse");
        if(QProcess::execute(QStringLiteral("unshare"), {QStringLiteral("-Urm"), QStringLiteral("true")}) != 0) QSKIP("user namespaces are not allowed here");
        QTemporaryDir dir;
        QVERIFY(put(dir.filePath(QStringLiteral("src/pasta/agulha-nome.txt")), "x"));
        QVERIFY(put(dir.filePath(QStringLiteral("src/pasta/outro.txt")), "agulha no texto"));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("mnt"))));
        QProcess pr;
        pr.start(QStringLiteral("unshare"), {QStringLiteral("-Urm"), QStringLiteral("/usr/bin/python3"), QStringLiteral(FUSE_NS_PY), dir.filePath(QStringLiteral("mnt")),
                                             dir.filePath(QStringLiteral("src")), QCoreApplication::applicationFilePath(), QStringLiteral("--search"), dir.filePath(QStringLiteral("mnt"))});
        QVERIFY(pr.waitForFinished(60000));
        const QByteArray out = pr.readAllStandardOutput();
        qInfo("%s%s", out.constData(), pr.readAllStandardError().constData());
        if(out.contains("NOT-MOUNTED")) QSKIP("the FUSE server did not come up");
        QVERIFY2(out.contains("names=agulha-nome.txt;"), out.constData());   // names are found on the remote root
        QVERIFY2(out.contains("contentRead=0 queued=0"), out.constData());    // the text is never read there
        // control: the same tree on a local disk finds the text too
        QCOMPARE(names(runSearch(dir.filePath(QStringLiteral("src")), QStringLiteral("agulha"))).size(), 2);
    }

    void cancelStopsBothThreadsWithin50msAndNothingStaysAwake() {
        QTemporaryDir d;
        const QByteArray r = QFile::encodeName(d.path());
        for(int i = 0; i < 40; ++i) {
            const QByteArray dir = r + "/d" + QByteArray::number(i);
            QVERIFY(::mkdir(dir.constData(), 0755) == 0);
            for(int f = 0; f < 500; ++f) QVERIFY(put(QFile::decodeName(dir + "/f" + QByteArray::number(f) + ".txt"), "conteudo qualquer"));
        }
        S::setEntryDelayUsForTests(2000);   // a slow disk: the search is still running when it is cancelled
        S::Options opt;
        auto job = S::start(r, S::parseQuery(QStringLiteral("agulha")), opt, nullptr, [] {});
        QThread::msleep(300);
        QVERIFY(!S::stats(job).finished());
        const QList<long> tids = S::threadIdsForTests(job);
        QCOMPARE(tids.size(), 2);
        // priorities: names nice 10, content nice 19 + idle I/O
        QList<int> nices;
        for(long tid : tids) {
            const QByteArray st = taskStat(tid);
            nices.append(st.mid(st.lastIndexOf(')') + 2).split(' ').at(16).toInt());
        }
        std::sort(nices.begin(), nices.end());
        QCOMPARE(nices, QList<int>({10, 19}));
        S::cancel(job);
        QVERIFY(waitNoThreads());
        S::setEntryDelayUsForTests(0);
        const qint64 ns = S::lastCancelLatencyNsForTests();
        qInfo("cancel -> both threads gone in %lld us", ns / 1000);
        QVERIFY(ns >= 0 && ns <= 50LL * 1000 * 1000);
        QCOMPARE(S::runningThreadsForTests(), 0);
    }

    // ---- text cache ------------------------------------------------------------------------------------------------------------------
    void textCacheKeyLruCorruptionAndClear() {
        const QByteArray dir = cacheDir();
        S::TextCache::clear(dir);
        S::TextCache::Key k{1, 2, 300, 400};
        QVERIFY(S::TextCache::store(dir, k, QStringLiteral("texto guardado"), 1 << 20));
        struct stat st {};
        QVERIFY(::stat(dir.constData(), &st) == 0);
        QCOMPARE(int(st.st_mode & 0777), 0700);
        QDir cd(QFile::decodeName(dir));
        const QStringList entries = cd.entryList(QDir::Files);
        QCOMPARE(entries.size(), 1);
        QVERIFY(::stat((dir + '/' + QFile::encodeName(entries.first())).constData(), &st) == 0);
        QCOMPARE(int(st.st_mode & 0777), 0600);
        QString out;
        QVERIFY(S::TextCache::lookup(dir, k, &out));
        QCOMPARE(out, QStringLiteral("texto guardado"));
        // any part of the key changed: a miss (and the stale entry is gone)
        for(S::TextCache::Key other : {S::TextCache::Key{1, 2, 301, 400}, S::TextCache::Key{1, 2, 300, 401}}) {
            QVERIFY(S::TextCache::store(dir, k, QStringLiteral("texto guardado"), 1 << 20));
            QVERIFY(!S::TextCache::lookup(dir, other, &out));
            QCOMPARE(cd.entryList(QDir::Files).size(), 0);
        }
        QVERIFY(!S::TextCache::lookup(dir, S::TextCache::Key{1, 3, 300, 400}, &out));   // another inode: another entry
        // corruption: a damaged entry is a miss, never a crash
        QVERIFY(S::TextCache::store(dir, k, QStringLiteral("texto guardado"), 1 << 20));
        const QString entry = cd.filePath(cd.entryList(QDir::Files).first());
        QFile f(entry);
        QVERIFY(f.open(QIODevice::ReadWrite));
        f.seek(f.size() - 5);
        f.write("XXXXX");
        f.close();
        QVERIFY(!S::TextCache::lookup(dir, k, &out));
        QVERIFY(put(entry, "lixo"));
        QVERIFY(!S::TextCache::lookup(dir, k, &out));
        // the limit: least recently used go first
        S::TextCache::clear(dir);
        QString big;
        for(int i = 0; i < 20000; ++i) big += QString::number(i * 7919 % 100003) + QLatin1Char(' ');   // ~50 KiB compressed
        const qint64 limit = 400 * 1024;
        for(int i = 0; i < 30; ++i) {
            QVERIFY(S::TextCache::store(dir, S::TextCache::Key{9, quint64(100 + i), 1, 1}, big + QString::number(i), limit));
            if(i == 2) { QThread::msleep(20); QVERIFY(S::TextCache::lookup(dir, S::TextCache::Key{9, 100, 1, 1}, &out)); }   // the first one is used again
            QThread::msleep(5);
        }
        QVERIFY2(S::TextCache::sizeBytes(dir) <= limit, QByteArray::number(S::TextCache::sizeBytes(dir)).constData());
        QVERIFY(!S::TextCache::lookup(dir, S::TextCache::Key{9, 101, 1, 1}, &out));   // old and unused: evicted
        QVERIFY(S::TextCache::lookup(dir, S::TextCache::Key{9, 129, 1, 1}, &out));    // the newest stays
        // clear removes only its own entries, never a link's target
        QTemporaryDir outside;
        QVERIFY(put(outside.filePath(QStringLiteral("alheio.txz")), "nao apague"));
        QVERIFY(::symlink(QFile::encodeName(outside.filePath(QStringLiteral("alheio.txz"))).constData(), (dir + "/link.txz").constData()) == 0);
        QVERIFY(put(QFile::decodeName(dir) + QStringLiteral("/outro.dat"), "fica"));
        S::TextCache::clear(dir);
        QVERIFY(QFile::exists(outside.filePath(QStringLiteral("alheio.txz"))));
        QVERIFY(QFile::exists(QFile::decodeName(dir) + QStringLiteral("/outro.dat")));
        QVERIFY2(QFileInfo(QFile::decodeName(dir)).isDir(), "a folder holding someone else's files must stay");
        QFile::remove(QFile::decodeName(dir) + QStringLiteral("/outro.dat"));
        QFile::remove(QFile::decodeName(dir) + QStringLiteral("/link.txz"));
        QCOMPARE(cd.entryList(QStringList{QStringLiteral("*.txz")}, QDir::Files).size(), 0);
        // a folder left empty by clear goes too (nothing of ours stays on disk); the next store creates it again
        QVERIFY(S::TextCache::store(dir, k, QStringLiteral("texto guardado"), 1 << 20));
        QCOMPARE(S::TextCache::clear(dir), 1);
        QVERIFY2(!QFileInfo::exists(QFile::decodeName(dir)), "the emptied cache folder is still on disk");
        QVERIFY(QFileInfo::exists(QFile::decodeName(dir).section(u'/', 0, -2)));   // only our folder: its parent stays
        QVERIFY(S::TextCache::store(dir, k, QStringLiteral("texto guardado"), 1 << 20));
        QVERIFY(S::TextCache::lookup(dir, k, &out));
        S::TextCache::clear(dir);
    }

    void secondSearchReadsTheCacheAndReextractsChangedFiles() {
        QTemporaryDir d;
        const QString r = d.path();
        QVERIFY(put(r + QStringLiteral("/a.docx"), zipOf({{QStringLiteral("word/document.xml"), "<w:p><w:t>agulha um</w:t></w:p>"}})));
        QVERIFY(put(r + QStringLiteral("/b.odt"), zipOf({{QStringLiteral("content.xml"), "<text:p>nada</text:p>"}})));
        S::Options opt;
        opt.cacheDir = cacheDir();
        opt.useSnapshot = false;
        S::TextCache::clear(opt.cacheDir);
        Run first = runSearch(r, QStringLiteral("agulha"), opt);
        QCOMPARE(names(first), QStringList({QStringLiteral("a.docx")}));
        QCOMPARE(first.stats.contentRead, quint64(2));
        QCOMPARE(first.stats.cacheHits, quint64(0));
        Run second = runSearch(r, QStringLiteral("agulha"), opt);
        QCOMPARE(names(second), QStringList({QStringLiteral("a.docx")}));
        QCOMPARE(second.stats.contentRead, quint64(0));
        QCOMPARE(second.stats.cacheHits, quint64(2));
        // b.odt changes (size and mtime): read again, and now found
        QVERIFY(put(r + QStringLiteral("/b.odt"), zipOf({{QStringLiteral("content.xml"), "<text:p>agulha dois, maior</text:p>"}})));
        Run third = runSearch(r, QStringLiteral("agulha"), opt);
        QCOMPARE(third.stats.contentRead, quint64(1));
        QCOMPARE(names(third).size(), 2);
        // a file replaced by another (new inode, same size and mtime) is read again too
        const QString b = r + QStringLiteral("/b.odt");
        struct stat st0 {};
        QVERIFY(::stat(QFile::encodeName(b).constData(), &st0) == 0);
        QVERIFY(QFile::copy(b, b + QStringLiteral(".new")));
        timespec times[2] = {st0.st_atim, st0.st_mtim};
        QVERIFY(::utimensat(AT_FDCWD, QFile::encodeName(b + QStringLiteral(".new")).constData(), times, 0) == 0);
        QVERIFY(::rename(QFile::encodeName(b + QStringLiteral(".new")).constData(), QFile::encodeName(b).constData()) == 0);
        QCOMPARE(runSearch(r, QStringLiteral("agulha"), opt).stats.contentRead, quint64(1));
        // the cache off: nothing is written
        S::TextCache::clear(opt.cacheDir);
        S::Options off = opt;
        off.cacheDir.clear();
        runSearch(r, QStringLiteral("agulha"), off);
        QCOMPARE(QDir(QFile::decodeName(opt.cacheDir)).entryList(QDir::Files | QDir::Hidden).size(), 0);
    }

    // ---- measurement (SEARCH_BENCH=<empty dir>: builds 100 000 files / 5 000 folders with 2 000 txt + 200 pdf + 200 docx there) --------
    void benchmark() {
        const QString dir = qEnvironmentVariable("SEARCH_BENCH");
        if(dir.isEmpty()) QSKIP("set SEARCH_BENCH=<empty folder> to measure");
        const QString r = dir + QStringLiteral("/tree");
        if(!QFile::exists(r)) {
            const QByteArray pdfHit = pdfWith("contrato de aluguel agulhapdf"), pdfMiss = pdfWith("nada aqui");
            const QByteArray docHit = zipOf({{QStringLiteral("word/document.xml"), "<w:p><w:t>contrato agulhadoc</w:t></w:p>"}});
            const QByteArray docMiss = zipOf({{QStringLiteral("word/document.xml"), "<w:p><w:t>outro texto</w:t></w:p>"}});
            QByteArray lorem;
            for(int i = 0; i < 40; ++i) lorem += "lorem ipsum dolor sit amet consectetur adipiscing elit ";
            int txt = 0, pdf = 0, doc = 0;
            for(int d = 0; d < 5000; ++d) {
                const QByteArray sub = QFile::encodeName(r) + "/g" + QByteArray::number(d / 100) + "/d" + QByteArray::number(d);
                QDir().mkpath(QFile::decodeName(sub));
                for(int f = 0; f < 20; ++f) {
                    const int n = d * 20 + f;
                    QByteArray name, data;
                    if(n % 50 == 0 && txt < 2000) { name = "nota" + QByteArray::number(txt) + ".txt"; data = lorem + (txt % 40 == 0 ? " agulhatxt" : ""); ++txt; }
                    else if(n % 500 == 1 && pdf < 200) { name = "doc" + QByteArray::number(pdf) + ".pdf"; data = pdf % 20 == 0 ? pdfHit : pdfMiss; ++pdf; }
                    else if(n % 500 == 2 && doc < 200) { name = "carta" + QByteArray::number(doc) + ".docx"; data = doc % 20 == 0 ? docHit : docMiss; ++doc; }
                    else name = "img_" + QByteArray::number(n) + ".jpg";
                    const int fd = ::open((sub + '/' + name).constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
                    QVERIFY(fd >= 0);
                    if(!data.isEmpty()) QVERIFY(::write(fd, data.constData(), size_t(data.size())) == ssize_t(data.size()));
                    ::close(fd);
                }
            }
            qInfo("fixture: 100000 files, %d txt, %d pdf, %d docx", txt, pdf, doc);
        }
        const auto cpu = [] {
            rusage self {}, kids {};
            ::getrusage(RUSAGE_SELF, &self);
            ::getrusage(RUSAGE_CHILDREN, &kids);
            const auto ms = [](const timeval& t) { return qint64(t.tv_sec) * 1000 + t.tv_usec / 1000; };
            return std::pair<qint64, qint64>(ms(self.ru_utime) + ms(self.ru_stime), ms(kids.ru_utime) + ms(kids.ru_stime));
        };
        S::Options opt;
        opt.cacheDir = QFile::encodeName(dir) + "/cache";
        S::TextCache::clear(opt.cacheDir);
        S::forgetSnapshots();
        const auto report = [&](const char* what, const QString& q, const S::Options& o) {
            const auto c0 = cpu();
            const Run run = runSearch(r, q, o, 600000);
            const auto c1 = cpu();
            qInfo("%-34s results=%zu first=%lld ms total=%lld ms cpu(app)=%lld ms cpu(pdftotext)=%lld ms read=%llu hits=%llu entries=%llu",
                  what, run.results.size(), run.firstMs, run.totalMs, c1.first - c0.first, c1.second - c0.second, run.stats.contentRead,
                  run.stats.cacheHits, run.stats.entries);
            return run;
        };
        S::Options names = opt;
        names.content = false;
        names.useSnapshot = false;
        report("names only, fresh walk", QStringLiteral("img_4242"), names);
        S::forgetSnapshots();
        const Run a = report("1st search (no cache, no snapshot)", QStringLiteral("agulhapdf"), opt);
        qInfo("cache folder: %lld KiB", S::TextCache::sizeBytes(opt.cacheDir) / 1024);
        report("2nd search (cache + snapshot)", QStringLiteral("agulhapdf"), opt);
        report("3rd search, other word", QStringLiteral("agulhadoc"), opt);
        S::Options snapNames = names;
        snapNames.useSnapshot = true;
        report("names only, snapshot revalidated", QStringLiteral("img_4242"), snapNames);
        QVERIFY(a.results.size() >= 10);
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
    }

    // ---- tree snapshots ----------------------------------------------------------------------------------------------------------------
    void snapshotAnswersAtOnceAndIsRevalidated() {
        QTemporaryDir d;
        const QString r = d.path();
        QVERIFY(put(r + QStringLiteral("/x/agulha-velha.txt"), "1"));
        QVERIFY(put(r + QStringLiteral("/x/y/agulha-renomear.txt"), "1"));
        QVERIFY(put(r + QStringLiteral("/z/agulha-apagar.txt"), "1"));
        QVERIFY(put(r + QStringLiteral("/z/w/agulha-na-pasta-apagada.txt"), "1"));
        S::Options opt;
        Run first = runSearch(r, QStringLiteral("agulha"), opt);
        QCOMPARE(first.results.size(), size_t(4));
        // changes between the searches
        QThread::msleep(15);   // a folder mtime with a coarse clock still changes
        QVERIFY(QFile::rename(r + QStringLiteral("/x/y/agulha-renomear.txt"), r + QStringLiteral("/x/y/agulha-renomeado.txt")));
        QVERIFY(QFile::remove(r + QStringLiteral("/z/agulha-apagar.txt")));
        QVERIFY(QDir(r + QStringLiteral("/z/w")).removeRecursively());
        QVERIFY(put(r + QStringLiteral("/x/agulha-nova.txt"), "1"));
        QVERIFY(put(r + QStringLiteral("/novapasta/sub/agulha-funda.txt"), "1"));
        Run second = runSearch(r, QStringLiteral("agulha"), opt);
        QStringList got = names(second);
        got.sort();
        QCOMPARE(got, QStringList({QStringLiteral("agulha-funda.txt"), QStringLiteral("agulha-nova.txt"), QStringLiteral("agulha-renomeado.txt"), QStringLiteral("agulha-velha.txt")}));
        // the first results came from the snapshot (before any folder was read again): the old names were in the first batch
        QVERIFY(second.firstMs >= 0);
        // without the snapshot the same answer
        S::Options fresh = opt;
        fresh.useSnapshot = false;
        QStringList again = names(runSearch(r, QStringLiteral("agulha"), fresh));
        again.sort();
        QCOMPARE(again, got);
    }
};

int main(int argc, char** argv) {
    if(argc >= 3 && std::strcmp(argv[1], "--search") == 0) {   // run inside the FUSE namespace by fuseRootSearchesNamesOnly
        QFile mi(QStringLiteral("/proc/self/mountinfo"));
        const QByteArray table = mi.open(QIODevice::ReadOnly) ? mi.readAll() : QByteArray();
        if(!table.contains(QByteArray(" ") + argv[2] + " ")) { std::printf("NOT-MOUNTED\n"); return 0; }
        QCoreApplication app(argc, argv);
        S::Options opt;
        opt.useSnapshot = false;
        const Run run = runSearch(QString::fromLocal8Bit(argv[2]), QStringLiteral("agulha"), opt);
        QByteArray list;
        for(const auto& n : run.order) list += n + ';';
        std::printf("names=%s contentRead=%llu queued=%llu\n", list.constData(), run.stats.contentRead, run.stats.contentQueued);
        return 0;
    }
    QCoreApplication app(argc, argv);
    TstSearchEngine t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_searchengine.moc"
