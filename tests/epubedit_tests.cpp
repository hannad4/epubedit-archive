#include "fixtures.h"

class EpubEditTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // --- EPUB reading ---------------------------------------------------------

    void readsEpub2Metadata() {
        QTemporaryDir dir;
        const QString path = makeEpub2(dir.path());
        QVERIFY(!path.isEmpty());
        const EpubReadResult read = Epub::read(path);
        QVERIFY2(read.ok, qPrintable(read.error));
        const EpubBook &book = read.book;
        QCOMPARE(book.packageVersion, QStringLiteral("2.0"));
        QCOMPARE(book.opfPath, QStringLiteral("OEBPS/content.opf"));
        QCOMPARE(book.metadata.title, QStringLiteral("Meeting of Minds"));
        QCOMPARE(book.metadata.titleSort, QStringLiteral("Minds, Meeting of"));
        QCOMPARE(book.metadata.creators.size(), 1);
        QCOMPARE(book.metadata.creators.first().name, QStringLiteral("Ben Chenoweth"));
        QCOMPARE(book.metadata.creators.first().fileAs, QStringLiteral("Chenoweth, Ben"));
        QCOMPARE(book.metadata.creators.first().role, QStringLiteral("aut"));
        QCOMPARE(book.metadata.subjects, QStringList({"Science fiction", "Philosophy"}));
        QCOMPARE(book.metadata.description, QStringLiteral("A story about minds."));
        QCOMPARE(book.metadata.publisher, QStringLiteral("Small Press"));
        QCOMPARE(book.metadata.date, QStringLiteral("1994"));
        QCOMPARE(book.metadata.type, QStringLiteral("Text"));
        QCOMPARE(book.metadata.format, QStringLiteral("application/epub+zip"));
        QCOMPARE(book.metadata.identifier, QStringLiteral("urn:uuid:11111111-2222-3333-4444-555555555555"));
        QCOMPARE(book.metadata.source, QStringLiteral("Original edition"));
        QCOMPARE(book.metadata.language, QStringLiteral("en"));
        QCOMPARE(book.metadata.series, QStringLiteral("Old Series"));
        QCOMPARE(book.metadata.seriesIndex, QStringLiteral("2"));
        QCOMPARE(book.metadata.coverData, pngBytes(QColor("#3366cc")));
        QCOMPARE(book.metadata.coverMime, QStringLiteral("image/png"));
        QCOMPARE(book.coverZipPath, QStringLiteral("OEBPS/images/cover.png"));
        QCOMPARE(book.coverItemId, QStringLiteral("cover-img"));
    }

    void readsEpub3RefinementsAndCover() {
        QTemporaryDir dir;
        const QString path = makeEpub3(dir.path());
        const EpubReadResult read = Epub::read(path);
        QVERIFY2(read.ok, qPrintable(read.error));
        const EpubMetadata &metadata = read.book.metadata;
        QCOMPARE(read.book.packageVersion, QStringLiteral("3.0"));
        QCOMPARE(metadata.title, QStringLiteral("The Third Book"));
        QCOMPARE(metadata.titleSort, QStringLiteral("Third Book, The"));
        QCOMPARE(metadata.creators.size(), 2);
        QCOMPARE(metadata.creators.at(0).name, QStringLiteral("Ada Lovelace"));
        QCOMPARE(metadata.creators.at(0).role, QStringLiteral("aut"));
        QCOMPARE(metadata.creators.at(0).fileAs, QStringLiteral("Lovelace, Ada"));
        QCOMPARE(metadata.creators.at(1).name, QStringLiteral("Grace Hopper"));
        QCOMPARE(metadata.creators.at(1).role, QStringLiteral("edt"));
        QCOMPARE(metadata.series, QStringLiteral("Computing Lives"));
        QCOMPARE(metadata.seriesIndex, QStringLiteral("3"));
        QCOMPARE(metadata.description, QStringLiteral("Notes & essays."));
        QCOMPARE(metadata.identifier, QStringLiteral("urn:isbn:9780000000001"));
        QCOMPARE(metadata.coverData, pngBytes(QColor("#aa5533")));
        QCOMPARE(read.book.coverZipPath, QStringLiteral("OEBPS/img/cover art.png"));
        QCOMPARE(read.book.coverItemId, QStringLiteral("img"));
    }

    void rejectsBrokenFiles() {
        QTemporaryDir dir;
        const EpubReadResult missing = Epub::read(dir.path() + "/missing.epub");
        QVERIFY(!missing.ok);
        QVERIFY(!missing.error.isEmpty());

        const QString notZip = dir.path() + "/plain.epub";
        QVERIFY(write(notZip, "not a zip"));
        QVERIFY(!Epub::read(notZip).ok);

        const QString empty = dir.path() + "/empty.epub";
        QVERIFY(writeArchive(empty, {}));
        const EpubReadResult noContainer = Epub::read(empty);
        QVERIFY(!noContainer.ok);
        QVERIFY(noContainer.error.contains("container.xml"));

        const QString wrongMime = dir.path() + "/wrong.epub";
        QVERIFY(writeArchive(wrongMime, {{QStringLiteral("mimetype"), QByteArray("text/plain")}}, false));
        const EpubReadResult mime = Epub::read(wrongMime);
        QVERIFY(!mime.ok);
        QVERIFY(mime.error.contains("mimetype"));

        const QString badOpf = dir.path() + "/bad-opf.epub";
        QVERIFY(writeArchive(badOpf,
                             {{QStringLiteral("META-INF/container.xml"), containerXml(QStringLiteral("book.opf")).toUtf8()},
                              {QStringLiteral("book.opf"), QByteArrayLiteral("<package><metadata>")}}));
        QVERIFY(!Epub::read(badOpf).ok);
    }

    // --- EPUB writing ---------------------------------------------------------

    void writesEditedEpub2CopyWithoutTouchingOriginal() {
        QTemporaryDir dir;
        const QString source = makeEpub2(dir.path());
        const QByteArray before = readAll(source);
        const EpubReadResult read = Epub::read(source);
        QVERIFY(read.ok);

        EpubMetadata edited = read.book.metadata;
        edited.title = QStringLiteral("A New Title");
        edited.titleSort = QStringLiteral("Title, A New");
        edited.creators = {Creator{QStringLiteral("Dana Writer"), QStringLiteral("Writer, Dana"), QStringLiteral("aut")},
                           Creator{QStringLiteral("Ed Itor"), QStringLiteral("Itor, Ed"), QStringLiteral("edt")}};
        edited.series = QStringLiteral("New Series");
        edited.seriesIndex = QStringLiteral("4.5");
        edited.description = QStringLiteral("A changed description.");
        edited.publisher = QStringLiteral("New Press");
        edited.date = QStringLiteral("2026");
        edited.type = QStringLiteral("Text");
        edited.format = QStringLiteral("application/epub+zip");
        edited.identifier = QStringLiteral("urn:uuid:99999999-2222-3333-4444-555555555555");
        edited.source = QStringLiteral("Revised edition");
        edited.language = QStringLiteral("da");
        edited.subjects = QStringList({QStringLiteral("One"), QStringLiteral("Two")});
        edited.coverData = pngBytes(QColor("#22aa55"));
        edited.coverMime = QStringLiteral("image/png");

        const QString copy = dir.path() + "/copy2.epub";
        const QString error = Epub::writeCopy(read.book, edited, copy);
        QVERIFY2(error.isEmpty(), qPrintable(error));

        // The original is byte for byte unchanged.
        QCOMPARE(readAll(source), before);

        const EpubReadResult saved = Epub::read(copy);
        QVERIFY2(saved.ok, qPrintable(saved.error));
        QCOMPARE(saved.book.packageVersion, QStringLiteral("2.0"));
        QCOMPARE(saved.book.metadata.title, QStringLiteral("A New Title"));
        QCOMPARE(saved.book.metadata.titleSort, QStringLiteral("Title, A New"));
        QCOMPARE(saved.book.metadata.creators.size(), 2);
        QCOMPARE(saved.book.metadata.creators.at(0).name, QStringLiteral("Dana Writer"));
        QCOMPARE(saved.book.metadata.creators.at(0).role, QStringLiteral("aut"));
        QCOMPARE(saved.book.metadata.creators.at(0).fileAs, QStringLiteral("Writer, Dana"));
        QCOMPARE(saved.book.metadata.creators.at(1).role, QStringLiteral("edt"));
        QCOMPARE(saved.book.metadata.series, QStringLiteral("New Series"));
        QCOMPARE(saved.book.metadata.seriesIndex, QStringLiteral("4.5"));
        QCOMPARE(saved.book.metadata.description, QStringLiteral("A changed description."));
        QCOMPARE(saved.book.metadata.publisher, QStringLiteral("New Press"));
        QCOMPARE(saved.book.metadata.date, QStringLiteral("2026"));
        QCOMPARE(saved.book.metadata.identifier, QStringLiteral("urn:uuid:99999999-2222-3333-4444-555555555555"));
        QCOMPARE(saved.book.metadata.language, QStringLiteral("da"));
        QCOMPARE(saved.book.metadata.subjects, QStringList({"One", "Two"}));
        QCOMPARE(saved.book.metadata.coverData, pngBytes(QColor("#22aa55")));
        QCOMPARE(saved.book.coverZipPath, QStringLiteral("OEBPS/images/cover.png"));

        // Archive layout, untouched entries, and EPUB validity.
        const QStringList names = zipNames(copy);
        QCOMPARE(names.first(), QStringLiteral("mimetype"));
        QCOMPARE(zipCompression(copy, QStringLiteral("mimetype")), int(ZIP_CM_STORE));
        QCOMPARE(zipEntry(copy, QStringLiteral("mimetype")), QByteArray("application/epub+zip"));
        QCOMPARE(zipEntry(copy, QStringLiteral("OEBPS/extra/kept.dat")), QByteArray("kept bytes"));
        QVERIFY(!zipEntry(copy, QStringLiteral("OEBPS/text/chapter1.xhtml")).isEmpty());
        QVERIFY(!zipEntry(copy, QStringLiteral("META-INF/container.xml")).isEmpty());

        const QByteArray opf = zipEntry(copy, QStringLiteral("OEBPS/content.opf"));
        QVERIFY(parseXmlOk(opf));
        const QString xml = QString::fromUtf8(opf);
        QVERIFY2(xml.contains("<dc:title opf:file-as=\"Title, A New\">A New Title</dc:title>"), qPrintable(xml));
        QVERIFY2(xml.contains("<dc:creator opf:role=\"aut\" opf:file-as=\"Writer, Dana\">Dana Writer</dc:creator>"), qPrintable(xml));
        QVERIFY2(xml.contains("<dc:creator opf:role=\"edt\" opf:file-as=\"Itor, Ed\">Ed Itor</dc:creator>"), qPrintable(xml));
        QVERIFY(xml.contains("<meta name=\"calibre:series\" content=\"New Series\"/>"));
        QVERIFY(xml.contains("<meta name=\"calibre:series_index\" content=\"4.5\"/>"));
        QVERIFY(!xml.contains("Old Series"));
        QVERIFY(!xml.contains("calibre:title_sort"));
        QVERIFY(!xml.contains("Chenoweth"));
        QVERIFY2(xml.contains("<meta name=\"custom:keep\" content=\"yes\"/>"), qPrintable(xml));
        QVERIFY(xml.contains("<itemref idref=\"chap1\"/>"));
        QVERIFY(xml.contains("unique-identifier=\"BookId\""));
        QVERIFY(xml.contains("<dc:identifier id=\"BookId\" opf:scheme=\"UUID\">urn:uuid:99999999"));
    }

    void writesEditedEpub3CopyAndManagesCover() {
        QTemporaryDir dir;
        const QString source = makeEpub3(dir.path());
        const QByteArray before = readAll(source);
        const EpubReadResult read = Epub::read(source);
        QVERIFY(read.ok);

        EpubMetadata edited = read.book.metadata;
        edited.title = QStringLiteral("Edited Third");
        edited.titleSort = QStringLiteral("Third, Edited");
        edited.creators = {Creator{QStringLiteral("Ada Lovelace"), QStringLiteral("Lovelace, Ada"), QStringLiteral("aut")},
                           Creator{QStringLiteral("Alan Turing"), {}, QStringLiteral("edt")}};
        edited.series = QStringLiteral("Machines");
        edited.seriesIndex = QStringLiteral("7");
        edited.subjects = QStringList({QStringLiteral("Computing")});
        edited.coverData = pngBytes(QColor("#cc3366"));
        edited.coverMime = QStringLiteral("image/png");

        const QString copy = dir.path() + "/copy3.epub";
        QString error = Epub::writeCopy(read.book, edited, copy);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(readAll(source), before);

        const EpubReadResult saved = Epub::read(copy);
        QVERIFY2(saved.ok, qPrintable(saved.error));
        QCOMPARE(saved.book.metadata.title, QStringLiteral("Edited Third"));
        QCOMPARE(saved.book.metadata.titleSort, QStringLiteral("Third, Edited"));
        QCOMPARE(saved.book.metadata.creators.size(), 2);
        QCOMPARE(saved.book.metadata.creators.at(0).name, QStringLiteral("Ada Lovelace"));
        QCOMPARE(saved.book.metadata.creators.at(1).name, QStringLiteral("Alan Turing"));
        QCOMPARE(saved.book.metadata.creators.at(1).role, QStringLiteral("edt"));
        QVERIFY(saved.book.metadata.creators.at(1).fileAs.isEmpty());
        QCOMPARE(saved.book.metadata.series, QStringLiteral("Machines"));
        QCOMPARE(saved.book.metadata.seriesIndex, QStringLiteral("7"));
        QCOMPARE(saved.book.metadata.subjects, QStringList({"Computing"}));
        QCOMPARE(saved.book.metadata.identifier, QStringLiteral("urn:isbn:9780000000001"));
        QCOMPARE(saved.book.metadata.coverData, pngBytes(QColor("#cc3366")));
        QCOMPARE(saved.book.coverZipPath, QStringLiteral("OEBPS/img/cover art.png"));

        const QByteArray opf = zipEntry(copy, QStringLiteral("OEBPS/package.opf"));
        QVERIFY(parseXmlOk(opf));
        const QString xml = QString::fromUtf8(opf);
        QVERIFY(xml.contains("<dc:title id=\"title\">Edited Third</dc:title>"));
        QVERIFY(xml.contains("<meta refines=\"#title\" property=\"file-as\">Third, Edited</meta>"));
        QVERIFY(xml.contains("<dc:creator id=\"creator\">Ada Lovelace</dc:creator>"));
        QVERIFY(xml.contains("<meta refines=\"#creator\" property=\"role\" scheme=\"marc:relators\">aut</meta>"));
        QVERIFY(xml.contains("Alan Turing"));
        QVERIFY(xml.contains("<meta property=\"belongs-to-collection\" id=\"series\">Machines</meta>"));
        QVERIFY(xml.contains("<meta refines=\"#series\" property=\"group-position\">7</meta>"));
        QVERIFY(xml.contains("<meta name=\"calibre:series\" content=\"Machines\"/>"));
        QVERIFY(xml.contains("<meta property=\"dcterms:modified\">2026-01-01T00:00:00Z</meta>"));
        QVERIFY2(xml.contains("<meta name=\"custom:keep\" content=\"yes\"/>"), qPrintable(xml));
        QVERIFY(xml.contains("id=\"nav\""));
        QVERIFY(!xml.contains("Grace Hopper"));
        QVERIFY(!xml.contains("#creator1"));
        QVERIFY(!xml.contains("#creator2"));
        QVERIFY(!xml.contains("Computing Lives"));

        // Remove the cover: no cover markers remain, and the next read sees none.
        EpubMetadata withoutCover = edited;
        withoutCover.coverData.clear();
        withoutCover.coverMime.clear();
        const QString removed = dir.path() + "/removed.epub";
        error = Epub::writeCopy(read.book, withoutCover, removed);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const EpubReadResult removedRead = Epub::read(removed);
        QVERIFY2(removedRead.ok, qPrintable(removedRead.error));
        QVERIFY(removedRead.book.metadata.coverData.isEmpty());
        const QString removedXml = QString::fromUtf8(zipEntry(removed, QStringLiteral("OEBPS/package.opf")));
        QVERIFY(!removedXml.contains("cover-image"));
        QVERIFY(!removedXml.contains("name=\"cover\""));
        QVERIFY(!removedXml.contains("cover%20art.png"));

        // Add a cover to the copy that now has none: a new manifest item and
        // image are created under the package directory.
        EpubMetadata added = withoutCover;
        added.coverData = pngBytes(QColor("#ffaa00"));
        added.coverMime = QStringLiteral("image/png");
        const QString addedPath = dir.path() + "/added.epub";
        error = Epub::writeCopy(removedRead.book, added, addedPath);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const EpubReadResult addedRead = Epub::read(addedPath);
        QVERIFY2(addedRead.ok, qPrintable(addedRead.error));
        QCOMPARE(addedRead.book.metadata.coverData, pngBytes(QColor("#ffaa00")));
        QCOMPARE(addedRead.book.coverZipPath, QStringLiteral("OEBPS/cover.png"));
        const QString addedXml = QString::fromUtf8(zipEntry(addedPath, QStringLiteral("OEBPS/package.opf")));
        QVERIFY(addedXml.contains("properties=\"cover-image\""));
        QVERIFY(addedXml.contains("href=\"cover.png\""));
        QVERIFY(addedXml.contains("name=\"cover\""));
    }

    void addsMissingMimetypeAndMetadataFields() {
        QTemporaryDir dir;
        const QString path = dir.path() + "/bare.epub";
        const QByteArray bareOpf = bareOpfXml();
        QVERIFY(writeArchive(path,
                             {{QStringLiteral("META-INF/container.xml"), containerXml(QStringLiteral("package.opf")).toUtf8()},
                              {QStringLiteral("package.opf"), bareOpf},
                              {QStringLiteral("c1.xhtml"), QByteArrayLiteral("<html/>")}},
                             false, false));
        const EpubReadResult read = Epub::read(path);
        QVERIFY2(read.ok, qPrintable(read.error));
        EpubMetadata edited = read.book.metadata;
        edited.identifier = QStringLiteral("urn:uuid:bare");
        edited.language = QStringLiteral("en");
        edited.titleSort = QStringLiteral("Bare, The");
        edited.creators = {Creator{QStringLiteral("Someone"), QStringLiteral("Someone, A."), QStringLiteral("aut")}};
        edited.series = QStringLiteral("Solo");
        edited.seriesIndex = QStringLiteral("1");
        edited.subjects = QStringList({QStringLiteral("Fiction")});
        edited.publisher = QStringLiteral("Press");
        edited.description = QStringLiteral("Bare book");

        const QString copy = dir.path() + "/bare-copy.epub";
        QString error = Epub::writeCopy(read.book, edited, copy);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const QStringList names = zipNames(copy);
        QCOMPARE(names.first(), QStringLiteral("mimetype"));
        QCOMPARE(zipCompression(copy, QStringLiteral("mimetype")), int(ZIP_CM_STORE));

        const EpubReadResult saved = Epub::read(copy);
        QVERIFY2(saved.ok, qPrintable(saved.error));
        QCOMPARE(saved.book.metadata.identifier, QStringLiteral("urn:uuid:bare"));
        QCOMPARE(saved.book.metadata.language, QStringLiteral("en"));
        QCOMPARE(saved.book.metadata.titleSort, QStringLiteral("Bare, The"));
        QCOMPARE(saved.book.metadata.creators.first().name, QStringLiteral("Someone"));
        QCOMPARE(saved.book.metadata.publisher, QStringLiteral("Press"));
        const QString xml = QString::fromUtf8(zipEntry(copy, QStringLiteral("package.opf")));
        QVERIFY(xml.contains("<dc:subject>Fiction</dc:subject>"));
        QVERIFY(xml.contains("<dc:description>Bare book</dc:description>"));
        QVERIFY(xml.contains("<meta refines=\"#title\" property=\"file-as\">Bare, The</meta>"));
    }

    void validatesBeforeWriting() {
        QTemporaryDir dir;
        const QString source = makeEpub2(dir.path());
        const EpubReadResult read = Epub::read(source);
        QVERIFY(read.ok);
        const QString target = dir.path() + "/out.epub";

        EpubMetadata metadata = read.book.metadata;
        metadata.title = QStringLiteral("   ");
        QVERIFY(Epub::writeCopy(read.book, metadata, target).contains("title"));
        metadata = read.book.metadata;
        metadata.identifier.clear();
        QVERIFY(Epub::writeCopy(read.book, metadata, target).contains("identifier"));
        metadata = read.book.metadata;
        metadata.language.clear();
        QVERIFY(Epub::writeCopy(read.book, metadata, target).contains("language"));
        metadata = read.book.metadata;
        metadata.seriesIndex = QStringLiteral("two");
        QVERIFY(Epub::writeCopy(read.book, metadata, target).contains("number"));
        metadata = read.book.metadata;
        metadata.series.clear();
        metadata.seriesIndex = QStringLiteral("2");
        QVERIFY(Epub::writeCopy(read.book, metadata, target).contains("series name"));
        metadata = read.book.metadata;
        metadata.title = QStringLiteral("Fine");
        QVERIFY(Epub::writeCopy(read.book, metadata, source).contains("never overwrites"));
        QVERIFY(!QFileInfo::exists(target));
    }

    // --- Backend --------------------------------------------------------------

    void backendEditsUndoesRedoesAndSaves() {
        QTemporaryDir dir;
        const QString source = makeEpub3(dir.path());
        FakePicker picker;
        CoverProvider provider;
        Backend backend(&picker, &provider);
        QSignalSpy loaded(&backend, &Backend::loaded);
        QSignalSpy saved(&backend, &Backend::saved);
        QVERIFY(!backend.hasBook());
        QVERIFY(!backend.hasCover());

        backend.chooseFile();
        QCOMPARE(picker.openCalls, 1);
        backend.loadFile(source);
        QTRY_VERIFY(!backend.busy());
        QTRY_VERIFY(backend.hasBook());
        QCOMPARE(loaded.count(), 1);
        QVERIFY(!backend.dirty());
        QCOMPARE(backend.fileName(), QStringLiteral("book3.epub"));
        QCOMPARE(backend.title(), QStringLiteral("The Third Book"));
        QVERIFY(backend.hasCover());
        QVERIFY(backend.coverUrl().startsWith("image://cover/"));
        QVERIFY(!provider.requestImage("x", nullptr, QSize()).isNull());
        QVERIFY(!backend.canUndo());

        backend.setTitle(QStringLiteral("Changed"));
        QVERIFY(backend.dirty());
        QVERIFY(backend.canUndo());
        QCOMPARE(backend.title(), QStringLiteral("Changed"));
        backend.setCreatorField(0, QStringLiteral("role"), QStringLiteral("edt"));
        QCOMPARE(backend.creators().at(0).toMap().value("role").toString(), QStringLiteral("edt"));
        backend.addCreator();
        QCOMPARE(backend.creators().size(), 3);
        backend.setCreatorField(2, QStringLiteral("name"), QStringLiteral("New Author"));
        backend.removeCreator(1);
        QCOMPARE(backend.creators().size(), 2);
        QCOMPARE(backend.creators().at(1).toMap().value("name").toString(), QStringLiteral("New Author"));
        backend.setSubjectsText(QStringLiteral("One, Two, , Three "));
        QCOMPARE(backend.subjectsText(), QStringLiteral("One, Two, Three"));
        backend.removeCover();
        QVERIFY(!backend.hasCover());
        QVERIFY(provider.requestImage("x", nullptr, QSize()).isNull());

        // Undo everything back to the loaded state, then redo one step.
        int guard = 0;
        while (backend.canUndo() && guard++ < 100)
            backend.undo();
        QCOMPARE(backend.title(), QStringLiteral("The Third Book"));
        QCOMPARE(backend.creators().size(), 2);
        QVERIFY(backend.hasCover());
        QVERIFY(!backend.dirty());
        QVERIFY(backend.canRedo());
        backend.redo();
        QCOMPARE(backend.title(), QStringLiteral("Changed"));
        QVERIFY(backend.dirty());
        backend.undo();
        backend.redo();
        QCOMPARE(backend.title(), QStringLiteral("Changed"));

        // Save a copy through the picker suggestion and wiring.
        picker.answerSaveImmediately = false;
        backend.saveCopyDialog();
        QCOMPARE(picker.saveCalls, 1);
        QCOMPARE(picker.lastSaveSuggestion.fileName(), QStringLiteral("book3-edited.epub"));
        const QString copy = dir.path() + "/backend-copy.epub";
        picker.nextUrl = QUrl::fromLocalFile(copy);
        picker.answerSaveImmediately = true;
        backend.saveCopyDialog();
        QTRY_VERIFY(!backend.busy());
        QTRY_VERIFY(saved.count() >= 1);
        QVERIFY(!backend.dirty());
        QVERIFY(backend.statusMessage().contains("Saved a copy"));
        const EpubReadResult copyRead = Epub::read(copy);
        QVERIFY2(copyRead.ok, qPrintable(copyRead.error));
        QCOMPARE(copyRead.book.metadata.title, QStringLiteral("Changed"));

        // A copy cannot overwrite the opened original, and the failure is shown.
        backend.saveCopy(source);
        QTRY_VERIFY(!backend.busy());
        QTRY_VERIFY(!backend.errorMessage().isEmpty());
        QVERIFY(backend.errorMessage().contains("never overwrites"));
        backend.dismissError();
        QVERIFY(backend.errorMessage().isEmpty());
        QVERIFY(backend.dirty() == false);
    }

    void backendKeepsBookWhenALoadFails() {
        QTemporaryDir dir;
        const QString source = makeEpub2(dir.path());
        Backend backend(nullptr, nullptr);
        backend.loadFile(source);
        QTRY_VERIFY(backend.hasBook() && !backend.busy());
        backend.loadFile(dir.path() + "/does-not-exist.epub");
        QTRY_VERIFY(!backend.busy());
        QTRY_VERIFY(!backend.errorMessage().isEmpty());
        QVERIFY(backend.hasBook());
        QCOMPARE(backend.title(), QStringLiteral("Meeting of Minds"));
    }

    // --- Theme and language ---------------------------------------------------

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(theme.radius(), 4);
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(150);
        hyprland->write("activewindow>>kitty,~\nconfigreloaded>>\n");
        hyprland->flush();
        QTRY_COMPARE(theme.radius(), 10);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QStringLiteral("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QStringLiteral("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QStringLiteral("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QStringLiteral("Abrir"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QStringLiteral("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QStringLiteral("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QStringLiteral("%n клипов"));
    }

    void englishCatalogListsEveryString() {
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // --- The real window ------------------------------------------------------

    void windowShowsMetadataAndCommitsTyping() {
        QTemporaryDir dir;
        const QString source = makeEpub3(dir.path());
        QVERIFY(!source.isEmpty());

        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        FakePicker picker;
        auto *provider = new CoverProvider();
        Backend backend(&picker, provider);
        QSignalSpy loaded(&backend, &Backend::loaded);
        backend.loadFile(source);
        QTRY_VERIFY(backend.hasBook() && !backend.busy());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.addImageProvider("cover", provider);
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *title = item(window->contentItem(), "titleField");
        QVERIFY(title);
        QTRY_COMPARE(title->property("text").toString(), QStringLiteral("The Third Book"));
        auto *description = item(window->contentItem(), "descriptionField");
        QVERIFY(description);
        QTRY_COMPARE(description->property("text").toString(), QStringLiteral("Notes & essays."));
        auto *dirtyBadge = item(window->contentItem(), "dirtyBadge");
        QVERIFY(dirtyBadge);
        QVERIFY(!dirtyBadge->property("visible").toBool());

        // A backend change updates a bound field, and undo brings it back.
        backend.setTitle(QStringLiteral("Updated in backend"));
        QTRY_COMPARE(title->property("text").toString(), QStringLiteral("Updated in backend"));
        QVERIFY(dirtyBadge->property("visible").toBool());
        backend.undo();
        QTRY_COMPARE(title->property("text").toString(), QStringLiteral("The Third Book"));
        QTRY_VERIFY(!dirtyBadge->property("visible").toBool());

        // Type into the real field and leave it: the backend gets the typed value.
        QQuickItem *titleInput = item(title, "titleFieldInput");
        QVERIFY(titleInput);
        titleInput->forceActiveFocus();
        QTRY_VERIFY(titleInput->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        for (const QChar c : QStringLiteral("typed title"))
            QTest::keyClick(window, c.toLatin1());
        QTest::keyClick(window, Qt::Key_Tab);
        QTRY_COMPARE(backend.title(), QStringLiteral("typed title"));
        QVERIFY(dirtyBadge->property("visible").toBool());
        // Undo after typing must refresh the TextField's binding too.
        backend.undo();
        QTRY_COMPARE(backend.title(), QStringLiteral("The Third Book"));
        QTRY_COMPARE(title->property("text").toString(), QStringLiteral("The Third Book"));

        // The cover image loads through the image provider (1 is Image.Ready).
        auto *cover = item(window->contentItem(), "coverImage");
        QVERIFY(cover);
        QTRY_COMPARE(cover->property("status").toInt(), 1);
        QCOMPARE(cover->property("source").toUrl().scheme(), QStringLiteral("image"));

        // Keyboard: F1 opens the shortcut overlay, Escape closes it.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Opening another book with unsaved edits asks first; Escape cancels
        // and does not call the file picker.
        backend.setTitle(QStringLiteral("Dirty title"));
        auto *discard = window->findChild<QObject *>("discardDialog");
        QVERIFY(discard);
        const int opensBefore = picker.openCalls;
        QTest::keyClick(window, Qt::Key_O, Qt::ControlModifier);
        QTRY_VERIFY(discard->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!discard->property("visible").toBool());
        QCOMPARE(picker.openCalls, opensBefore);
        QCOMPARE(backend.title(), QStringLiteral("Dirty title"));

        // A failed load shows the error popup without clearing the open book.
        auto *error = window->findChild<QObject *>("errorDialog");
        QVERIFY(error);
        backend.loadFile(dir.path() + "/missing.epub");
        QTRY_VERIFY(error->property("opened").toBool());
        QCOMPARE(backend.title(), QStringLiteral("Dirty title"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!error->property("visible").toBool());
        QTRY_VERIFY(backend.errorMessage().isEmpty());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(EpubEditTests)
#include "epubedit_tests.moc"
