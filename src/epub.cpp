#include "epub.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryFile>
#include <QUrl>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <zip.h>

#include <functional>

bool EpubMetadata::operator==(const EpubMetadata &other) const {
    return title == other.title && titleSort == other.titleSort && creators == other.creators
        && series == other.series && seriesIndex == other.seriesIndex && description == other.description
        && publisher == other.publisher && date == other.date && type == other.type && format == other.format
        && identifier == other.identifier && source == other.source && language == other.language
        && subjects == other.subjects && coverData == other.coverData && coverMime == other.coverMime;
}

namespace {

constexpr qint64 MaxContainerBytes = 1 * 1024 * 1024;
constexpr qint64 MaxOpfBytes = 16 * 1024 * 1024;
constexpr qint64 MaxCoverBytes = 32 * 1024 * 1024;
constexpr int MaxXmlDepth = 120;

const QString DcNamespace = QStringLiteral("http://purl.org/dc/elements/1.1/");
const QString OpfNamespace = QStringLiteral("http://www.idpf.org/2007/opf");

// A small, namespace-prefix-preserving XML tree for the package document. The
// reader and writer use qualified names as they appear, so unknown metadata,
// foreign elements, and namespace declarations survive a save.
struct XmlNode {
    enum Kind { Element, Text, Comment, ProcessingInstruction };
    Kind kind = Element;
    QString name;
    QString text;
    QList<QPair<QString, QString>> attrs;
    QList<XmlNode> children;
};

QString localName(const QString &qualified) {
    const qsizetype colon = qualified.lastIndexOf(QLatin1Char(':'));
    return colon < 0 ? qualified : qualified.mid(colon + 1);
}

bool isElement(const XmlNode &node, const QString &local = {}) {
    return node.kind == XmlNode::Element && (local.isEmpty() || localName(node.name) == local);
}

bool isWhitespace(const QString &text) {
    for (const QChar c : text)
        if (!c.isSpace())
            return false;
    return true;
}

QString attr(const XmlNode &node, const QString &local) {
    for (const auto &a : node.attrs)
        if (localName(a.first) == local)
            return a.second;
    return {};
}

QString attrExact(const XmlNode &node, const QString &qualified) {
    for (const auto &a : node.attrs)
        if (a.first == qualified)
            return a.second;
    return {};
}

bool hasAttr(const XmlNode &node, const QString &local) {
    for (const auto &a : node.attrs)
        if (localName(a.first) == local)
            return true;
    return false;
}

// Updates the first attribute with this local name, keeping its existing
// prefix. When absent, the supplied qualified name is used. An empty value
// removes the attribute.
void setAttr(XmlNode &node, const QString &local, const QString &value, const QString &qualifiedFallback) {
    for (auto &a : node.attrs) {
        if (localName(a.first) == local) {
            if (value.isEmpty())
                node.attrs.removeOne(a);
            else
                a.second = value;
            return;
        }
    }
    if (!value.isEmpty())
        node.attrs.append({qualifiedFallback, value});
}

void removeAttr(XmlNode &node, const QString &local) {
    for (qsizetype i = node.attrs.size() - 1; i >= 0; --i)
        if (localName(node.attrs.at(i).first) == local)
            node.attrs.removeAt(i);
}

QString textOf(const XmlNode &node) {
    QString result;
    for (const XmlNode &child : node.children) {
        if (child.kind == XmlNode::Text)
            result += child.text;
        else if (child.kind == XmlNode::Element)
            result += textOf(child);
    }
    return result;
}

void setText(XmlNode &node, const QString &text) {
    node.children.clear();
    if (!text.isEmpty()) {
        XmlNode value;
        value.kind = XmlNode::Text;
        value.text = text;
        node.children.append(value);
    }
}

XmlNode makeElement(const QString &name, const QString &text = {}, const QList<QPair<QString, QString>> &attrs = {}) {
    XmlNode node;
    node.kind = XmlNode::Element;
    node.name = name;
    node.attrs = attrs;
    setText(node, text);
    return node;
}

bool readNode(QXmlStreamReader &reader, XmlNode &node, int depth, QString *error);

bool parseDocument(const QByteArray &xml, XmlNode &root, QString *error) {
    QXmlStreamReader reader(xml);
    reader.setNamespaceProcessing(false);
    while (!reader.atEnd() && !reader.isStartElement())
        reader.readNext();
    if (reader.hasError() || !reader.isStartElement()) {
        if (error)
            *error = reader.hasError() ? reader.errorString() : QStringLiteral("no root element");
        return false;
    }
    if (!readNode(reader, root, 0, error))
        return false;
    if (reader.hasError()) {
        if (error)
            *error = reader.errorString();
        return false;
    }
    return true;
}

bool readNode(QXmlStreamReader &reader, XmlNode &node, int depth, QString *error) {
    if (depth > MaxXmlDepth) {
        if (error)
            *error = QStringLiteral("the XML is nested too deeply");
        return false;
    }
    node = XmlNode();
    node.kind = XmlNode::Element;
    node.name = reader.qualifiedName().toString();
    for (const QXmlStreamAttribute &a : reader.attributes())
        node.attrs.append({a.qualifiedName().toString(), a.value().toString()});

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            XmlNode child;
            if (!readNode(reader, child, depth + 1, error))
                return false;
            node.children.append(child);
        } else if (reader.isCharacters()) {
            const QString text = reader.text().toString();
            if (!isWhitespace(text)) {
                if (!node.children.isEmpty() && node.children.last().kind == XmlNode::Text
                    && node.children.last().text.size() < 4096) {
                    node.children.last().text += text;
                } else {
                    XmlNode value;
                    value.kind = XmlNode::Text;
                    value.text = text;
                    node.children.append(value);
                }
            }
        } else if (reader.isComment()) {
            XmlNode value;
            value.kind = XmlNode::Comment;
            value.text = reader.text().toString();
            node.children.append(value);
        } else if (reader.isProcessingInstruction()) {
            XmlNode value;
            value.kind = XmlNode::ProcessingInstruction;
            value.name = reader.processingInstructionTarget().toString();
            value.text = reader.processingInstructionData().toString();
            node.children.append(value);
        } else if (reader.isEndElement()) {
            break;
        } else if (reader.hasError()) {
            if (error)
                *error = reader.errorString();
            return false;
        }
    }
    return true;
}

bool hasStructuredChildren(const XmlNode &node) {
    for (const XmlNode &child : node.children)
        if (child.kind == XmlNode::Element || child.kind == XmlNode::Comment
            || child.kind == XmlNode::ProcessingInstruction)
            return true;
    return false;
}

void writeIndent(QXmlStreamWriter &writer, int depth) {
    writer.writeCharacters(QString(depth * 2, QLatin1Char(' ')));
}

void writeNode(QXmlStreamWriter &writer, const XmlNode &node, int depth) {
    switch (node.kind) {
    case XmlNode::Text:
        writer.writeCharacters(node.text);
        return;
    case XmlNode::Comment:
        writer.writeComment(node.text);
        return;
    case XmlNode::ProcessingInstruction:
        writer.writeProcessingInstruction(node.name, node.text);
        return;
    case XmlNode::Element:
        break;
    }

    writer.writeStartElement(node.name);
    for (const auto &a : node.attrs)
        writer.writeAttribute(a.first, a.second);

    if (!hasStructuredChildren(node)) {
        QString text;
        for (const XmlNode &child : node.children)
            if (child.kind == XmlNode::Text)
                text += child.text;
        if (!text.isEmpty())
            writer.writeCharacters(text);
        writer.writeEndElement();
        return;
    }

    writer.writeCharacters(QStringLiteral("\n"));
    for (const XmlNode &child : node.children) {
        if (child.kind == XmlNode::Text && isWhitespace(child.text))
            continue;
        writeIndent(writer, depth + 1);
        writeNode(writer, child, depth + 1);
        writer.writeCharacters(QStringLiteral("\n"));
    }
    writeIndent(writer, depth);
    writer.writeEndElement();
}

QByteArray serializeDocument(const XmlNode &root) {
    QByteArray output;
    QXmlStreamWriter writer(&output);
    writer.setAutoFormatting(false);
    writer.writeStartDocument(QStringLiteral("1.0"));
    writer.writeCharacters(QStringLiteral("\n"));
    writeNode(writer, root, 0);
    writer.writeCharacters(QStringLiteral("\n"));
    writer.writeEndDocument();
    if (writer.hasError())
        return {};
    return output;
}

// --- ZIP helpers -------------------------------------------------------------

QString zipErrorCode(int code) {
    zip_error_t error;
    zip_error_init_with_code(&error, code);
    const QString message = QString::fromUtf8(zip_error_strerror(&error));
    zip_error_fini(&error);
    return message;
}

QString zipError(zip_t *archive, int code) {
    if (archive) {
        zip_error_t *error = zip_get_error(archive);
        if (error && zip_error_strerror(error))
            return QString::fromUtf8(zip_error_strerror(error));
    }
    return zipErrorCode(code);
}

bool zipHasEntry(zip_t *archive, const QString &name) {
    return zip_name_locate(archive, name.toUtf8().constData(), ZIP_FL_ENC_GUESS) >= 0;
}

bool readZipEntry(zip_t *archive, const QString &name, qint64 limit, QByteArray *data, QString *error) {
    zip_stat_t stat;
    zip_stat_init(&stat);
    if (zip_stat(archive, name.toUtf8().constData(), ZIP_FL_ENC_GUESS, &stat) != 0) {
        if (error)
            *error = QStringLiteral("missing archive entry: %1").arg(name);
        return false;
    }
    if (stat.size > static_cast<zip_uint64_t>(limit)) {
        if (error)
            *error = QStringLiteral("archive entry is too large: %1").arg(name);
        return false;
    }
    zip_file_t *file = zip_fopen(archive, name.toUtf8().constData(), ZIP_FL_ENC_GUESS);
    if (!file) {
        if (error)
            *error = zipError(archive, 0);
        return false;
    }
    QByteArray result;
    result.resize(static_cast<qsizetype>(stat.size));
    qsizetype offset = 0;
    while (offset < result.size()) {
        const zip_int64_t got = zip_fread(file, result.data() + offset, static_cast<zip_uint64_t>(result.size() - offset));
        if (got <= 0) {
            if (error)
                *error = QStringLiteral("could not read archive entry: %1").arg(name);
            zip_fclose(file);
            return false;
        }
        offset += static_cast<qsizetype>(got);
    }
    zip_fclose(file);
    *data = result;
    return true;
}

QString resolvedZipPath(const QString &opfPath, const QString &href) {
    QString clean = href;
    const qsizetype fragment = clean.indexOf(QLatin1Char('#'));
    if (fragment >= 0)
        clean.truncate(fragment);
    const qsizetype query = clean.indexOf(QLatin1Char('?'));
    if (query >= 0)
        clean.truncate(query);
    clean = QUrl::fromPercentEncoding(clean.toUtf8());
    if (clean.isEmpty() || clean.startsWith(QLatin1Char('/')))
        return {};
    const QString directory = opfPath.section(QLatin1Char('/'), 0, -2);
    const QString joined = QDir::cleanPath(directory.isEmpty() ? clean : directory + QLatin1Char('/') + clean);
    if (joined == QStringLiteral("..") || joined.startsWith(QStringLiteral("../")))
        return {};
    return joined;
}

QString relativeHref(const QString &opfPath, const QString &zipPath) {
    const QString directory = opfPath.section(QLatin1Char('/'), 0, -2);
    if (directory.isEmpty())
        return zipPath;
    if (zipPath.startsWith(directory + QLatin1Char('/')))
        return zipPath.mid(directory.size() + 1);
    return zipPath;
}

QString mimeForImage(const QByteArray &bytes, const QByteArray &declaredFormat) {
    if (declaredFormat == "jpeg" || declaredFormat == "jpg")
        return QStringLiteral("image/jpeg");
    if (declaredFormat == "png")
        return QStringLiteral("image/png");
    if (declaredFormat == "gif")
        return QStringLiteral("image/gif");
    if (declaredFormat == "webp")
        return QStringLiteral("image/webp");
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    const QByteArray format = reader.format().toLower();
    if (format == "jpeg" || format == "jpg")
        return QStringLiteral("image/jpeg");
    if (format == "png")
        return QStringLiteral("image/png");
    if (format == "gif")
        return QStringLiteral("image/gif");
    if (format == "webp")
        return QStringLiteral("image/webp");
    if (format == "svg" || format == "svgz")
        return QStringLiteral("image/svg+xml");
    return QStringLiteral("application/octet-stream");
}

// --- Package parsing and metadata extraction ---------------------------------

XmlNode *childElement(XmlNode &parent, const QString &local) {
    for (XmlNode &child : parent.children)
        if (isElement(child, local))
            return &child;
    return nullptr;
}

const XmlNode *childElement(const XmlNode &parent, const QString &local) {
    for (const XmlNode &child : parent.children)
        if (isElement(child, local))
            return &child;
    return nullptr;
}

bool isMeta(const XmlNode &node, const QString &property = {}) {
    if (!isElement(node, QStringLiteral("meta")))
        return false;
    if (property.isEmpty())
        return true;
    return attr(node, QStringLiteral("property")) == property;
}

bool refines(const XmlNode &meta, const QString &id) {
    return !id.isEmpty() && attr(meta, QStringLiteral("refines")) == QLatin1Char('#') + id;
}

QString stripFragment(const QString &refinesValue) {
    return refinesValue.startsWith(QLatin1Char('#')) ? refinesValue.mid(1) : refinesValue;
}

struct CoverInfo {
    QString itemId;
    QString href;
    QString mediaType;
    QString zipPath;
    QByteArray data;
};

CoverInfo findCover(const XmlNode &package, const XmlNode &metadata, zip_t *archive, const QString &opfPath) {
    CoverInfo result;
    const XmlNode *manifest = childElement(package, QStringLiteral("manifest"));
    if (!manifest)
        return result;

    struct Item {
        const XmlNode *node;
        QString id;
        QString href;
        QString mediaType;
        QString zipPath;
        QStringList properties;
    };
    QList<Item> images;
    for (const XmlNode &child : manifest->children) {
        if (!isElement(child, QStringLiteral("item")))
            continue;
        Item item{&child, attr(child, QStringLiteral("id")), attr(child, QStringLiteral("href")),
                  attr(child, QStringLiteral("media-type")), {}, {}};
        item.zipPath = resolvedZipPath(opfPath, item.href);
        item.properties = attr(child, QStringLiteral("properties")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (!item.zipPath.isEmpty() && item.mediaType.startsWith(QStringLiteral("image/")))
            images.append(item);
    }

    auto choose = [&](const Item &item) {
        if (result.itemId.isEmpty() && zipHasEntry(archive, item.zipPath)) {
            result.itemId = item.id;
            result.href = item.href;
            result.mediaType = item.mediaType;
            result.zipPath = item.zipPath;
        }
    };

    // The standard cover markers, best first.
    for (const Item &item : images)
        if (item.properties.contains(QStringLiteral("cover-image")))
            choose(item);

    QString legacyCover;
    for (const XmlNode &child : metadata.children) {
        if (isElement(child, QStringLiteral("meta")) && attr(child, QStringLiteral("name")) == QStringLiteral("cover")) {
            legacyCover = attr(child, QStringLiteral("content"));
            break;
        }
    }
    if (!legacyCover.isEmpty()) {
        for (const Item &item : images)
            if (item.id == legacyCover || item.href == legacyCover || item.zipPath == resolvedZipPath(opfPath, legacyCover))
                choose(item);
    }

    // Older files sometimes just name the item or the file "cover".
    for (const Item &item : images)
        if (item.id.compare(QStringLiteral("cover"), Qt::CaseInsensitive) == 0)
            choose(item);
    for (const Item &item : images)
        if (QFileInfo(item.zipPath).fileName().contains(QStringLiteral("cover"), Qt::CaseInsensitive)
            && !QFileInfo(item.zipPath).fileName().contains(QStringLiteral("backcover"), Qt::CaseInsensitive))
            choose(item);

    if (!result.itemId.isEmpty()) {
        QString error;
        if (readZipEntry(archive, result.zipPath, MaxCoverBytes, &result.data, &error)
            && !result.data.isEmpty()) {
            if (result.mediaType.isEmpty())
                result.mediaType = mimeForImage(result.data, {});
        } else {
            result = {};
        }
    }
    return result;
}

EpubMetadata extractMetadata(const XmlNode &package, const XmlNode &metadata, const CoverInfo &cover) {
    EpubMetadata result;
    result.coverData = cover.data;
    result.coverMime = cover.mediaType;

    const QString uniqueId = attr(package, QStringLiteral("unique-identifier"));
    QList<const XmlNode *> creators;
    QStringList creatorIds;
    QList<const XmlNode *> metas;
    for (const XmlNode &child : metadata.children) {
        if (isElement(child, QStringLiteral("meta"))) {
            metas.append(&child);
            continue;
        }
        if (!isElement(child))
            continue;

        const QString local = localName(child.name);
        const QString text = textOf(child);
        if (local == QStringLiteral("title") && result.title.isEmpty()) {
            result.title = text;
            result.titleSort = attr(child, QStringLiteral("file-as"));
        } else if (local == QStringLiteral("creator")) {
            creators.append(&child);
        } else if (local == QStringLiteral("subject")) {
            if (!text.trimmed().isEmpty())
                result.subjects.append(text);
        } else if (local == QStringLiteral("description") && result.description.isEmpty()) {
            result.description = text;
        } else if (local == QStringLiteral("publisher") && result.publisher.isEmpty()) {
            result.publisher = text;
        } else if (local == QStringLiteral("date") && result.date.isEmpty()) {
            result.date = text;
        } else if (local == QStringLiteral("type") && result.type.isEmpty()) {
            result.type = text;
        } else if (local == QStringLiteral("format") && result.format.isEmpty()) {
            result.format = text;
        } else if (local == QStringLiteral("source") && result.source.isEmpty()) {
            result.source = text;
        } else if (local == QStringLiteral("language") && result.language.isEmpty()) {
            result.language = text;
        } else if (local == QStringLiteral("identifier")) {
            const bool preferred = !uniqueId.isEmpty() && attr(child, QStringLiteral("id")) == uniqueId;
            if (result.identifier.isEmpty() || preferred)
                result.identifier = text;
        }
    }

    // A title's sort name can be an EPUB 3 refinement, or a Calibre meta.
    const XmlNode *titleNode = nullptr;
    for (const XmlNode &child : metadata.children) {
        if (isElement(child, QStringLiteral("title"))) {
            titleNode = &child;
            break;
        }
    }
    const QString titleId = titleNode ? attr(*titleNode, QStringLiteral("id")) : QString();
    for (const XmlNode *meta : metas) {
        const QString property = attr(*meta, QStringLiteral("property"));
        if (property == QStringLiteral("file-as") && refines(*meta, titleId))
            result.titleSort = textOf(*meta);
    }

    for (const XmlNode *creator : creators) {
        Creator value;
        value.name = textOf(*creator);
        value.fileAs = attr(*creator, QStringLiteral("file-as"));
        value.role = attr(*creator, QStringLiteral("role"));
        const QString id = attr(*creator, QStringLiteral("id"));
        for (const XmlNode *meta : metas) {
            if (!refines(*meta, id))
                continue;
            const QString property = attr(*meta, QStringLiteral("property"));
            if (property == QStringLiteral("file-as"))
                value.fileAs = textOf(*meta);
            else if (property == QStringLiteral("role"))
                value.role = textOf(*meta);
        }
        if (!value.name.trimmed().isEmpty() || !value.fileAs.trimmed().isEmpty())
            result.creators.append(value);
    }

    // Series: EPUB 3 collections first, then the Calibre-compatible metas.
    QString collectionId;
    for (const XmlNode *meta : metas) {
        if (isMeta(*meta, QStringLiteral("belongs-to-collection"))) {
            collectionId = attr(*meta, QStringLiteral("id"));
            result.series = textOf(*meta);
            break;
        }
    }
    if (!collectionId.isEmpty()) {
        for (const XmlNode *meta : metas) {
            if (refines(*meta, collectionId) && attr(*meta, QStringLiteral("property")) == QStringLiteral("group-position")) {
                result.seriesIndex = textOf(*meta);
                break;
            }
        }
    }
    if (result.series.isEmpty() || result.seriesIndex.isEmpty()) {
        for (const XmlNode *meta : metas) {
            const QString name = attr(*meta, QStringLiteral("name"));
            if (name == QStringLiteral("calibre:series") && result.series.isEmpty())
                result.series = attr(*meta, QStringLiteral("content"));
            else if (name == QStringLiteral("calibre:series_index") && result.seriesIndex.isEmpty())
                result.seriesIndex = attr(*meta, QStringLiteral("content"));
        }
    }

    for (const XmlNode *meta : metas) {
        if (attr(*meta, QStringLiteral("name")) == QStringLiteral("calibre:title_sort") && result.titleSort.isEmpty())
            result.titleSort = attr(*meta, QStringLiteral("content"));
    }

    return result;
}

// --- Package rewriting --------------------------------------------------------

QString prefixFor(const XmlNode &root, const QString &uri, const QString &fallback) {
    for (const auto &a : root.attrs) {
        if (a.second == uri && a.first.startsWith(QStringLiteral("xmlns:")))
            return a.first.mid(6);
    }
    // A default namespace does not apply to attributes, and writing a DC
    // element with a prefix is valid everywhere, so use the fallback prefix.
    return fallback;
}

void ensureNamespace(XmlNode &root, const QString &prefix, const QString &uri) {
    if (prefix.isEmpty())
        return;
    const QString declaration = QStringLiteral("xmlns:") + prefix;
    for (const auto &a : root.attrs)
        if (a.first == declaration)
            return;
    root.attrs.append({declaration, uri});
}

QString qname(const QString &prefix, const QString &local) {
    return prefix.isEmpty() ? local : prefix + QLatin1Char(':') + local;
}

QString uniqueId(const QSet<QString> &used, const QString &base) {
    if (!used.contains(base))
        return base;
    for (int i = 2;; ++i) {
        const QString candidate = QStringLiteral("%1-%2").arg(base).arg(i);
        if (!used.contains(candidate))
            return candidate;
    }
}

void collectIds(const XmlNode &node, QSet<QString> *ids) {
    if (node.kind == XmlNode::Element) {
        const QString id = attrExact(node, QStringLiteral("id"));
        if (!id.isEmpty())
            ids->insert(id);
        for (const XmlNode &child : node.children)
            collectIds(child, ids);
    }
}

XmlNode makeMeta(const QString &name, const QString &property, const QString &value,
                 const QString &id = {}, const QString &refinesId = {}, const QString &scheme = {},
                 const QString &legacyName = {}, const QString &content = {}) {
    QList<QPair<QString, QString>> attrs;
    if (!refinesId.isEmpty())
        attrs.append({QStringLiteral("refines"), QStringLiteral("#") + refinesId});
    if (!property.isEmpty())
        attrs.append({QStringLiteral("property"), property});
    if (!scheme.isEmpty())
        attrs.append({QStringLiteral("scheme"), scheme});
    if (!id.isEmpty())
        attrs.append({QStringLiteral("id"), id});
    if (!legacyName.isEmpty())
        attrs.append({QStringLiteral("name"), legacyName});
    if (!content.isEmpty() || !legacyName.isEmpty())
        attrs.append({QStringLiteral("content"), content});
    return makeElement(name, legacyName.isEmpty() ? value : QString(), attrs);
}

struct CoverPlan {
    enum Action { Keep, Remove, Replace, Add } action = Keep;
    QString zipPath;
    QString href;
    QString mediaType;
    QString itemId;
    QString oldItemId;
    QString oldZipPath;
};

bool isDc(const XmlNode &node, const QString &local) {
    return isElement(node, local);
}

// Replaces every matching direct child at the position of the first match.
// When none match, the replacements go at the end.
void replaceChildren(QList<XmlNode> &nodes, const std::function<bool(const XmlNode &)> &matches,
                     const QList<XmlNode> &replacements) {
    qsizetype insertAt = -1;
    for (qsizetype i = 0; i < nodes.size();) {
        if (matches(nodes.at(i))) {
            if (insertAt < 0)
                insertAt = i;
            nodes.removeAt(i);
        } else {
            ++i;
        }
    }
    if (insertAt < 0)
        insertAt = nodes.size();
    for (qsizetype i = 0; i < replacements.size(); ++i)
        nodes.insert(insertAt + i, replacements.at(i));
}

bool modifyPackage(XmlNode &package, const EpubMetadata &metadata, const EpubBook &book, const CoverPlan &cover,
                   QString *error) {
    const bool epub3 = book.packageVersion.startsWith(QLatin1Char('3'));
    XmlNode *metadataNode = childElement(package, QStringLiteral("metadata"));
    if (!metadataNode) {
        if (error)
            *error = QStringLiteral("The package document has no metadata section.");
        return false;
    }

    const QString dcPrefix = prefixFor(package, DcNamespace, QStringLiteral("dc"));
    const QString opfPrefix = prefixFor(package, OpfNamespace, QStringLiteral("opf"));
    ensureNamespace(package, dcPrefix, DcNamespace);
    if (!epub3)
        ensureNamespace(package, opfPrefix, OpfNamespace);

    const auto dcName = [&](const QString &local) { return qname(dcPrefix, local); };
    const QString metaName = QStringLiteral("meta");
    const auto opfAttr = [&](const QString &local) { return qname(opfPrefix, local); };
    QList<XmlNode> &nodes = metadataNode->children;

    QSet<QString> usedIds;
    collectIds(package, &usedIds);

    // Title and title sort name.
    qsizetype titleAt = -1;
    for (qsizetype i = 0; i < nodes.size(); ++i) {
        if (isDc(nodes.at(i), QStringLiteral("title"))) {
            titleAt = i;
            break;
        }
    }
    if (titleAt < 0) {
        titleAt = 0;
        nodes.insert(0, makeElement(dcName(QStringLiteral("title")), metadata.title));
    }
    XmlNode &title = nodes[titleAt];
    setText(title, metadata.title);
    QString titleId = attr(title, QStringLiteral("id"));
    if (epub3) {
        removeAttr(title, QStringLiteral("file-as"));
        if (!metadata.titleSort.isEmpty()) {
            if (titleId.isEmpty()) {
                titleId = uniqueId(usedIds, QStringLiteral("title"));
                usedIds.insert(titleId);
                setAttr(title, QStringLiteral("id"), titleId, QStringLiteral("id"));
            }
            // A new title may have been inserted, so find it again by index.
            bool updated = false;
            for (XmlNode &node : nodes) {
                if (isMeta(node, QStringLiteral("file-as")) && refines(node, titleId)) {
                    setText(node, metadata.titleSort);
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                XmlNode refinement = makeMeta(metaName, QStringLiteral("file-as"), metadata.titleSort, {}, titleId);
                nodes.insert(titleAt + 1, refinement);
            }
        } else if (!titleId.isEmpty()) {
            for (qsizetype i = nodes.size() - 1; i >= 0; --i)
                if (isMeta(nodes.at(i), QStringLiteral("file-as")) && refines(nodes.at(i), titleId))
                    nodes.removeAt(i);
        }
    } else {
        setAttr(title, QStringLiteral("file-as"), metadata.titleSort, opfAttr(QStringLiteral("file-as")));
    }
    for (qsizetype i = nodes.size() - 1; i >= 0; --i) {
        if (isElement(nodes.at(i), QStringLiteral("meta")) && attr(nodes.at(i), QStringLiteral("name")) == QStringLiteral("calibre:title_sort"))
            nodes.removeAt(i);
    }

    // Creators: rebuild the creator elements and their refinements together.
    QSet<QString> oldCreatorIds;
    for (const XmlNode &node : nodes) {
        if (!isDc(node, QStringLiteral("creator")))
            continue;
        const QString id = attr(node, QStringLiteral("id"));
        // EPUB 2 creators have no id. Never put an empty id in the set, or
        // every meta without refines would look like a creator refinement.
        if (!id.isEmpty())
            oldCreatorIds.insert(id);
    }
    for (qsizetype i = nodes.size() - 1; i >= 0; --i) {
        const XmlNode &node = nodes.at(i);
        if (isMeta(node) && oldCreatorIds.contains(stripFragment(attr(node, QStringLiteral("refines")))))
            nodes.removeAt(i);
    }
    QList<XmlNode> creatorNodes;
    for (const Creator &person : metadata.creators) {
        if (person.name.trimmed().isEmpty())
            continue;
        if (epub3) {
            const QString id = uniqueId(usedIds, QStringLiteral("creator"));
            usedIds.insert(id);
            creatorNodes.append(makeElement(dcName(QStringLiteral("creator")), person.name,
                                            {{QStringLiteral("id"), id}}));
            if (!person.role.trimmed().isEmpty()) {
                creatorNodes.append(makeMeta(metaName, QStringLiteral("role"), person.role.trimmed(), {}, id,
                                             QStringLiteral("marc:relators")));
            }
            if (!person.fileAs.trimmed().isEmpty())
                creatorNodes.append(makeMeta(metaName, QStringLiteral("file-as"), person.fileAs, {}, id));
        } else {
            QList<QPair<QString, QString>> attrs;
            if (!person.role.trimmed().isEmpty())
                attrs.append({opfAttr(QStringLiteral("role")), person.role.trimmed()});
            if (!person.fileAs.trimmed().isEmpty())
                attrs.append({opfAttr(QStringLiteral("file-as")), person.fileAs});
            creatorNodes.append(makeElement(dcName(QStringLiteral("creator")), person.name, attrs));
        }
    }
    replaceChildren(nodes, [&](const XmlNode &n) { return isDc(n, QStringLiteral("creator")); }, creatorNodes);

    // Subjects.
    QList<XmlNode> subjectNodes;
    for (const QString &subject : metadata.subjects) {
        const QString trimmed = subject.trimmed();
        if (!trimmed.isEmpty())
            subjectNodes.append(makeElement(dcName(QStringLiteral("subject")), trimmed));
    }
    replaceChildren(nodes, [&](const XmlNode &n) { return isDc(n, QStringLiteral("subject")); }, subjectNodes);

    // Single-valued text fields.
    auto setSimple = [&](const QString &local, const QString &value) {
        qsizetype at = -1;
        for (qsizetype i = 0; i < nodes.size(); ++i) {
            if (isDc(nodes.at(i), local)) {
                at = i;
                break;
            }
        }
        if (value.isEmpty()) {
            for (qsizetype i = nodes.size() - 1; i >= 0; --i)
                if (isDc(nodes.at(i), local))
                    nodes.removeAt(i);
            return;
        }
        if (at < 0)
            nodes.append(makeElement(dcName(local), value));
        else
            setText(nodes[at], value);
    };
    setSimple(QStringLiteral("description"), metadata.description);
    setSimple(QStringLiteral("publisher"), metadata.publisher);
    setSimple(QStringLiteral("date"), metadata.date);
    setSimple(QStringLiteral("type"), metadata.type);
    setSimple(QStringLiteral("format"), metadata.format);
    setSimple(QStringLiteral("source"), metadata.source);
    setSimple(QStringLiteral("language"), metadata.language);

    // Identifier: keep the package's unique-identifier id and its scheme.
    const QString uniqueIdentifier = attr(package, QStringLiteral("unique-identifier"));
    qsizetype identifierAt = -1;
    for (qsizetype i = 0; i < nodes.size(); ++i) {
        const XmlNode &node = nodes.at(i);
        if (!isDc(node, QStringLiteral("identifier")))
            continue;
        if (identifierAt < 0)
            identifierAt = i;
        if (!uniqueIdentifier.isEmpty() && attr(node, QStringLiteral("id")) == uniqueIdentifier) {
            identifierAt = i;
            break;
        }
    }
    if (metadata.identifier.isEmpty()) {
        for (qsizetype i = nodes.size() - 1; i >= 0; --i)
            if (isDc(nodes.at(i), QStringLiteral("identifier")))
                nodes.removeAt(i);
    } else if (identifierAt < 0) {
        const QString id = !uniqueIdentifier.isEmpty() ? uniqueIdentifier : uniqueId(usedIds, QStringLiteral("pub-id"));
        nodes.append(makeElement(dcName(QStringLiteral("identifier")), metadata.identifier, {{QStringLiteral("id"), id}}));
    } else {
        setText(nodes[identifierAt], metadata.identifier);
        if (!uniqueIdentifier.isEmpty() && !hasAttr(nodes.at(identifierAt), QStringLiteral("id")))
            setAttr(nodes[identifierAt], QStringLiteral("id"), uniqueIdentifier, QStringLiteral("id"));
    }

    // Series: remove the old collection and Calibre entries together, then add
    // the EPUB 3 collection plus Calibre's compatibility metas.
    QSet<QString> oldCollectionIds;
    for (const XmlNode &node : nodes) {
        const QString property = attr(node, QStringLiteral("property"));
        if (isMeta(node, QStringLiteral("belongs-to-collection")) || property == QStringLiteral("collection-type")
            || property == QStringLiteral("group-position")) {
            const QString refined = stripFragment(attr(node, QStringLiteral("refines")));
            if (!refined.isEmpty())
                oldCollectionIds.insert(refined);
        }
    }
    for (const XmlNode &node : nodes)
        if (isMeta(node, QStringLiteral("belongs-to-collection")))
            oldCollectionIds.insert(attr(node, QStringLiteral("id")));
    for (qsizetype i = nodes.size() - 1; i >= 0; --i) {
        const XmlNode &node = nodes.at(i);
        const QString property = attr(node, QStringLiteral("property"));
        const QString legacy = attr(node, QStringLiteral("name"));
        if (isMeta(node, QStringLiteral("belongs-to-collection"))
            || (isMeta(node) && oldCollectionIds.contains(stripFragment(attr(node, QStringLiteral("refines")))))
            || (isMeta(node) && (legacy == QStringLiteral("calibre:series") || legacy == QStringLiteral("calibre:series_index")
                                 || legacy == QStringLiteral("calibre:title_sort")))) {
            nodes.removeAt(i);
        }
    }
    if (!metadata.series.trimmed().isEmpty()) {
        QList<XmlNode> seriesNodes;
        if (epub3) {
            const QString id = uniqueId(usedIds, QStringLiteral("series"));
            usedIds.insert(id);
            seriesNodes.append(makeMeta(metaName, QStringLiteral("belongs-to-collection"), metadata.series, id));
            seriesNodes.append(makeMeta(metaName, QStringLiteral("collection-type"), QStringLiteral("series"), {}, id));
            if (!metadata.seriesIndex.trimmed().isEmpty())
                seriesNodes.append(makeMeta(metaName, QStringLiteral("group-position"), metadata.seriesIndex, {}, id));
        }
        seriesNodes.append(makeMeta(metaName, {}, {}, {}, {}, {}, QStringLiteral("calibre:series"), metadata.series));
        if (!metadata.seriesIndex.trimmed().isEmpty())
            seriesNodes.append(makeMeta(metaName, {}, {}, {}, {}, {}, QStringLiteral("calibre:series_index"), metadata.seriesIndex));
        // Keep series near the other Calibre-style metadata at the end.
        for (const XmlNode &node : seriesNodes)
            nodes.append(node);
    }

    // Cover: update the manifest item and the legacy cover marker.
    if (cover.action != CoverPlan::Keep) {
        XmlNode *manifest = childElement(package, QStringLiteral("manifest"));
        if (!manifest) {
            if (error)
                *error = QStringLiteral("The package document has no manifest.");
            return false;
        }
        QList<XmlNode> &items = manifest->children;

        auto isCoverItem = [&](const XmlNode &node) {
            if (!isElement(node, QStringLiteral("item")))
                return false;
            if (!cover.oldItemId.isEmpty() && attr(node, QStringLiteral("id")) == cover.oldItemId)
                return true;
            return attr(node, QStringLiteral("properties")).split(QLatin1Char(' '), Qt::SkipEmptyParts)
                .contains(QStringLiteral("cover-image"));
        };

        if (cover.action == CoverPlan::Remove) {
            for (qsizetype i = items.size() - 1; i >= 0; --i)
                if (isCoverItem(items.at(i)))
                    items.removeAt(i);
            for (qsizetype i = nodes.size() - 1; i >= 0; --i)
                if (isMeta(nodes.at(i)) && attr(nodes.at(i), QStringLiteral("name")) == QStringLiteral("cover"))
                    nodes.removeAt(i);
        } else {
            qsizetype itemAt = -1;
            for (qsizetype i = 0; i < items.size(); ++i) {
                if (isElement(items.at(i), QStringLiteral("item")) && !cover.oldItemId.isEmpty()
                    && attr(items.at(i), QStringLiteral("id")) == cover.oldItemId) {
                    itemAt = i;
                    break;
                }
            }
            if (itemAt < 0 && cover.action == CoverPlan::Replace) {
                for (qsizetype i = 0; i < items.size(); ++i) {
                    if (isElement(items.at(i), QStringLiteral("item")) && attr(items.at(i), QStringLiteral("href")) == cover.href) {
                        itemAt = i;
                        break;
                    }
                }
            }
            QString itemId = itemAt >= 0 ? attr(items.at(itemAt), QStringLiteral("id")) : cover.itemId;
            if (itemAt >= 0) {
                setAttr(items[itemAt], QStringLiteral("href"), cover.href, QStringLiteral("href"));
                setAttr(items[itemAt], QStringLiteral("media-type"), cover.mediaType, QStringLiteral("media-type"));
                if (epub3) {
                    QStringList properties = attr(items[itemAt], QStringLiteral("properties")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
                    if (!properties.contains(QStringLiteral("cover-image")))
                        properties.append(QStringLiteral("cover-image"));
                    setAttr(items[itemAt], QStringLiteral("properties"), properties.join(QLatin1Char(' ')), QStringLiteral("properties"));
                }
            } else {
                if (epub3) {
                    itemId = uniqueId(usedIds, QStringLiteral("cover-image"));
                    usedIds.insert(itemId);
                } else {
                    itemId = uniqueId(usedIds, QStringLiteral("cover"));
                    usedIds.insert(itemId);
                }
                QList<QPair<QString, QString>> attrs{{QStringLiteral("id"), itemId},
                                                     {QStringLiteral("href"), cover.href},
                                                     {QStringLiteral("media-type"), cover.mediaType}};
                if (epub3)
                    attrs.append({QStringLiteral("properties"), QStringLiteral("cover-image")});
                items.append(makeElement(QStringLiteral("item"), {}, attrs));
            }
            // Both EPUB 2 readers and older tools look for this meta.
            bool found = false;
            for (XmlNode &node : nodes) {
                if (isMeta(node) && attr(node, QStringLiteral("name")) == QStringLiteral("cover")) {
                    setAttr(node, QStringLiteral("content"), itemId, QStringLiteral("content"));
                    found = true;
                    break;
                }
            }
            if (!found)
                nodes.append(makeMeta(metaName, {}, {}, {}, {}, {}, QStringLiteral("cover"), itemId));
        }
    }

    return true;
}

bool addStoredMimetype(zip_t *archive, QString *error) {
    static const QByteArray mime("application/epub+zip");
    zip_source_t *source = zip_source_buffer(archive, mime.constData(), static_cast<zip_uint64_t>(mime.size()), 0);
    if (!source) {
        if (error)
            *error = zipError(archive, 0);
        return false;
    }
    const zip_int64_t index = zip_file_add(archive, "mimetype", source, ZIP_FL_ENC_UTF_8);
    if (index < 0) {
        zip_source_free(source);
        if (error)
            *error = zipError(archive, 0);
        return false;
    }
    if (zip_set_file_compression(archive, static_cast<zip_uint64_t>(index), ZIP_CM_STORE, 0) != 0) {
        if (error)
            *error = zipError(archive, 0);
        return false;
    }
    return true;
}

} // namespace

namespace Epub {

EpubReadResult read(const QString &path) {
    EpubReadResult result;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        result.error = QStringLiteral("The file does not exist.");
        return result;
    }

    int errorCode = 0;
    zip_t *archive = zip_open(QFile::encodeName(info.absoluteFilePath()).constData(), ZIP_RDONLY, &errorCode);
    if (!archive) {
        result.error = QStringLiteral("This is not a readable EPUB (ZIP) file: %1")
                           .arg(zipErrorCode(errorCode));
        return result;
    }

    auto fail = [&](const QString &message) {
        result.error = message;
        zip_close(archive);
        return result;
    };

    // The mimetype must say application/epub+zip when it is present. A missing
    // mimetype is repaired on save, since old tools sometimes leave it out.
    if (zipHasEntry(archive, QStringLiteral("mimetype"))) {
        QByteArray mime;
        QString error;
        if (!readZipEntry(archive, QStringLiteral("mimetype"), 128, &mime, &error))
            return fail(QStringLiteral("The EPUB mimetype cannot be read: %1").arg(error));
        if (mime.trimmed() != "application/epub+zip")
            return fail(QStringLiteral("This file's mimetype is not application/epub+zip."));
    }

    QByteArray container;
    QString error;
    if (!readZipEntry(archive, QStringLiteral("META-INF/container.xml"), MaxContainerBytes, &container, &error))
        return fail(QStringLiteral("This EPUB has no META-INF/container.xml."));

    QString opfPath;
    {
        QXmlStreamReader reader(container);
        while (!reader.atEnd()) {
            reader.readNext();
            if (!reader.isStartElement())
                continue;
            const QString local = reader.name().toString();
            if (local != QStringLiteral("rootfile"))
                continue;
            const QXmlStreamAttributes attrs = reader.attributes();
            const QString fullPath = attrs.value(QStringLiteral("full-path")).toString();
            const QString mediaType = attrs.value(QStringLiteral("media-type")).toString();
            if (!fullPath.isEmpty() && (opfPath.isEmpty() || mediaType == QStringLiteral("application/oebps-package+xml")))
                opfPath = fullPath;
        }
        if (reader.hasError())
            return fail(QStringLiteral("META-INF/container.xml is malformed: %1").arg(reader.errorString()));
    }
    if (opfPath.isEmpty())
        return fail(QStringLiteral("META-INF/container.xml names no package document."));
    opfPath = QDir::cleanPath(opfPath);

    QByteArray opf;
    if (!readZipEntry(archive, opfPath, MaxOpfBytes, &opf, &error))
        return fail(QStringLiteral("The package document cannot be read: %1").arg(error));

    XmlNode package;
    QString xmlError;
    if (!parseDocument(opf, package, &xmlError))
        return fail(QStringLiteral("The package document is malformed: %1").arg(xmlError));
    if (!isElement(package, QStringLiteral("package")))
        return fail(QStringLiteral("The package document has no package root."));
    if (!attrExact(package, QStringLiteral("version")).isEmpty())
        result.book.packageVersion = attrExact(package, QStringLiteral("version"));
    else
        result.book.packageVersion = QStringLiteral("2.0");

    const XmlNode *metadataNode = childElement(package, QStringLiteral("metadata"));
    if (!metadataNode)
        return fail(QStringLiteral("The package document has no metadata section."));

    const CoverInfo cover = findCover(package, *metadataNode, archive, opfPath);

    result.book.filePath = info.absoluteFilePath();
    result.book.opfPath = opfPath;
    result.book.originalOpf = opf;
    result.book.metadata = extractMetadata(package, *metadataNode, cover);
    result.book.coverZipPath = cover.zipPath;
    result.book.coverHref = cover.href;
    result.book.coverItemId = cover.itemId;
    result.book.coverMediaType = cover.mediaType;
    result.book.fileSize = info.size();
    result.book.modified = info.lastModified();
    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; i < count; ++i) {
        const char *name = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0);
        if (name)
            result.book.zipEntries.append(QString::fromUtf8(name));
    }

    zip_close(archive);
    result.ok = true;
    return result;
}

QString writeCopy(const EpubBook &book, const EpubMetadata &metadata, const QString &outputPath) {
    if (book.filePath.isEmpty() || book.opfPath.isEmpty())
        return QStringLiteral("No EPUB is open.");
    if (metadata.title.trimmed().isEmpty())
        return QStringLiteral("A title is required.");
    if (metadata.identifier.trimmed().isEmpty())
        return QStringLiteral("An identifier is required.");
    if (metadata.language.trimmed().isEmpty())
        return QStringLiteral("A language is required.");
    if (!metadata.seriesIndex.trimmed().isEmpty() && metadata.series.trimmed().isEmpty())
        return QStringLiteral("A series name is required when a series index is set.");
    if (!metadata.seriesIndex.trimmed().isEmpty()
        && !QRegularExpression(QStringLiteral("^[0-9]+(\\.[0-9]+)?$")).match(metadata.seriesIndex.trimmed()).hasMatch())
        return QStringLiteral("The series index must be a number, such as 2 or 2.5.");

    const QFileInfo targetInfo(outputPath);
    const QString target = QDir::cleanPath(targetInfo.absoluteFilePath());
    const QFileInfo sourceInfo(book.filePath);
    const QString source = QDir::cleanPath(sourceInfo.absoluteFilePath());
    auto canonical = [](const QString &path) {
        const QFileInfo info(path);
        const QString resolved = info.canonicalFilePath();
        return resolved.isEmpty() ? path : resolved;
    };
    if (target == source || canonical(target) == canonical(source))
        return QStringLiteral("Choose a different file. EPUB Edit never overwrites the opened original.");

    if (!sourceInfo.exists())
        return QStringLiteral("The opened EPUB is no longer on disk.");
    if (sourceInfo.size() != book.fileSize || sourceInfo.lastModified() != book.modified)
        return QStringLiteral("The opened EPUB changed on disk. Open it again before saving.");

    const QFileInfo targetDir(targetInfo.absolutePath());
    if (!targetDir.exists() || !targetDir.isDir())
        return QStringLiteral("The destination folder does not exist.");

    int errorCode = 0;
    zip_t *archive = zip_open(QFile::encodeName(source).constData(), ZIP_RDONLY, &errorCode);
    if (!archive)
        return QStringLiteral("The opened EPUB cannot be read: %1").arg(zipErrorCode(errorCode));

    auto closeArchive = [&] { zip_close(archive); };

    // Decide what happens to the cover image and where a new one goes.
    const bool hadCover = !book.metadata.coverData.isEmpty();
    const bool hasCover = !metadata.coverData.isEmpty();
    CoverPlan cover;
    if (hadCover && !hasCover) {
        cover.action = CoverPlan::Remove;
        cover.oldItemId = book.coverItemId;
        cover.oldZipPath = book.coverZipPath;
    } else if (hasCover) {
        QString mime = metadata.coverMime;
        if (mime.isEmpty())
            mime = mimeForImage(metadata.coverData, {});
        if (hadCover) {
            cover.action = CoverPlan::Replace;
            cover.oldItemId = book.coverItemId;
            cover.oldZipPath = book.coverZipPath;
            cover.zipPath = book.coverZipPath;
            cover.href = book.coverHref;
            cover.mediaType = mime;
        } else {
            cover.action = CoverPlan::Add;
            cover.mediaType = mime;
            const QString extension = mime == QStringLiteral("image/png") ? QStringLiteral("png")
                                    : mime == QStringLiteral("image/gif") ? QStringLiteral("gif")
                                    : mime == QStringLiteral("image/webp") ? QStringLiteral("webp")
                                    : mime == QStringLiteral("image/svg+xml") ? QStringLiteral("svg") : QStringLiteral("jpg");
            const QString directory = book.opfPath.section(QLatin1Char('/'), 0, -2);
            QString base = directory.isEmpty() ? QStringLiteral("cover") : directory + QStringLiteral("/cover");
            QString candidate = base + QLatin1Char('.') + extension;
            for (int i = 2; zipHasEntry(archive, candidate) || book.zipEntries.contains(candidate); ++i)
                candidate = QStringLiteral("%1-%2.%3").arg(base).arg(i).arg(extension);
            cover.zipPath = candidate;
            cover.href = relativeHref(book.opfPath, candidate);
            cover.itemId = QStringLiteral("cover-image");
        }
    }

    XmlNode package;
    QString parseError;
    if (!parseDocument(book.originalOpf, package, &parseError)) {
        closeArchive();
        return QStringLiteral("The package document is malformed: %1").arg(parseError);
    }
    QString modifyError;
    if (!modifyPackage(package, metadata, book, cover, &modifyError)) {
        closeArchive();
        return modifyError;
    }
    const QByteArray newOpf = serializeDocument(package);
    if (newOpf.isEmpty()) {
        closeArchive();
        return QStringLiteral("The updated package document could not be written.");
    }

    QTemporaryFile temp(QDir(targetDir.absoluteFilePath()).filePath(QStringLiteral(".epubedit-XXXXXX.tmp")));
    temp.setAutoRemove(true);
    if (!temp.open()) {
        closeArchive();
        return QStringLiteral("Cannot write in the destination folder: %1").arg(temp.errorString());
    }
    const QString tempPath = temp.fileName();
    temp.close();

    zip_t *out = zip_open(QFile::encodeName(tempPath).constData(), ZIP_CREATE | ZIP_TRUNCATE, &errorCode);
    if (!out) {
        closeArchive();
        return QStringLiteral("Cannot create the EPUB copy: %1").arg(zipErrorCode(errorCode));
    }

    QString writeError;
    QList<QByteArray> buffers;
    auto addBuffer = [&](const QString &name, const QByteArray &data, bool stored, zip_int64_t *indexOut) -> bool {
        buffers.append(data);
        const QByteArray &kept = buffers.last();
        zip_source_t *source = zip_source_buffer(out, kept.constData(), static_cast<zip_uint64_t>(kept.size()), 0);
        if (!source) {
            writeError = zipError(out, 0);
            return false;
        }
        const zip_int64_t index = zip_file_add(out, name.toUtf8().constData(), source, ZIP_FL_ENC_UTF_8);
        if (index < 0) {
            zip_source_free(source);
            writeError = zipError(out, 0);
            return false;
        }
        if (stored && zip_set_file_compression(out, static_cast<zip_uint64_t>(index), ZIP_CM_STORE, 0) != 0) {
            writeError = zipError(out, 0);
            return false;
        }
        if (indexOut)
            *indexOut = index;
        return true;
    };

    bool ok = addStoredMimetype(out, &writeError);
    QSet<QString> written{QStringLiteral("mimetype")};

    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; ok && i < count; ++i) {
        const char *rawName = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0);
        if (!rawName)
            continue;
        const QString name = QString::fromUtf8(rawName);
        if (name.endsWith(QLatin1Char('/')) || written.contains(name))
            continue;

        zip_int64_t newIndex = -1;
        if (name == book.opfPath) {
            ok = addBuffer(name, newOpf, false, &newIndex);
        } else if (name == cover.zipPath && cover.action != CoverPlan::Remove && hasCover) {
            ok = addBuffer(name, metadata.coverData, false, &newIndex);
        } else {
            zip_source_t *source = zip_source_zip_file(out, archive, static_cast<zip_uint64_t>(i), 0, 0, -1, nullptr);
            if (!source) {
                writeError = zipError(out, 0);
                ok = false;
                break;
            }
            newIndex = zip_file_add(out, rawName, source, ZIP_FL_ENC_UTF_8);
            if (newIndex < 0) {
                zip_source_free(source);
                writeError = zipError(out, 0);
                ok = false;
                break;
            }
        }
        if (ok)
            written.insert(name);
    }

    if (ok && cover.action == CoverPlan::Add && !written.contains(cover.zipPath))
        ok = addBuffer(cover.zipPath, metadata.coverData, false, nullptr);

    if (zip_close(out) != 0) {
        ok = false;
        // zip_close leaves the archive open when it fails.
        zip_discard(out);
        if (writeError.isEmpty())
            writeError = QStringLiteral("could not finish the archive");
    }
    closeArchive();
    if (!ok)
        return QStringLiteral("Could not write the EPUB copy: %1").arg(writeError.isEmpty() ? QStringLiteral("archive error") : writeError);

    QFile tempFile(tempPath);
    QSaveFile destination(target);
    if (!tempFile.open(QIODevice::ReadOnly) || !destination.open(QIODevice::WriteOnly)) {
        return QStringLiteral("Could not create the destination file: %1")
            .arg(!tempFile.isOpen() ? tempFile.errorString() : destination.errorString());
    }
    QByteArray chunk;
    while (!(chunk = tempFile.read(256 * 1024)).isEmpty()) {
        if (destination.write(chunk) != chunk.size()) {
            destination.cancelWriting();
            return QStringLiteral("Could not write the destination file: %1").arg(destination.errorString());
        }
    }
    if (!destination.commit()) {
        destination.cancelWriting();
        return QStringLiteral("Could not finish the destination file: %1").arg(destination.errorString());
    }
    return {};
}

} // namespace Epub
