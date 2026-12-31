// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "pdf_catalog.hpp"
#include <QBuffer>
#include <QDir>
#include <QPdfWriter>
#include <QTemporaryFile>
#include <QStringConverter>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextCursor>

namespace darkelf::rss {
inline constexpr int maxArticleBytes = 4 * 1024 * 1024;
inline constexpr int maxPdfBytes = 32 * 1024 * 1024;

// Keep only text and paragraph boundaries. Never pass publisher markup,
// style sheets, embedded objects or image URLs to the document renderer.
inline QString articleText(QString html) {
    using Rx = QRegularExpression;
    static const Rx ignored(R"((?is)<!--.*?-->|<(script|style|head|nav|aside|footer|form|noscript|svg|iframe|template)\b[^>]*>.*?</\1\s*>)");
    html.remove(ignored);
    for (const auto &tag : {"article", "main"}) {
        const auto hit = Rx(QStringLiteral("(?is)<%1\\b[^>]*>(.*?)</%1\\s*>").arg(tag)).match(html);
        if (hit.hasMatch()) { html = hit.captured(1); break; }
    }
    static const Rx block(R"((?i)</?(?:p|li|h[1-6]|br|div|section|blockquote|tr)\b[^>]*>)");
    static const Rx markup(R"(<[^>]*>)");
    html.replace('\n', ' ');
    html.replace('\r', ' ');
    html.replace(block, "\n");
    html.remove(markup);
    // Leave HTML entities intact for Qt to decode, but escape stray brackets.
    if (html.size() > 600000 || html.count('\n') > 15000) return {};
    html.replace('<', "&lt;");
    html.replace('>', "&gt;");
    html.replace('\n', "<br>");
    const auto text = QTextDocumentFragment::fromHtml(html).toPlainText();
    QStringList paragraphs;
    for (const auto &line : text.split('\n', Qt::SkipEmptyParts)) {
        const auto clean = line.simplified();
        if (!clean.isEmpty()) paragraphs.append(clean);
    }
    return paragraphs.join("\n\n");
}

inline QByteArray articlePdf(const QByteArray &data, QString type, const QString &title,
                             const QString &feed, const QUrl &url, QString &error) {
    type = type.section(';', 0, 0).trimmed().toLower();
    if (data.size() <= maxPdfBytes && pdf::signature(data) && data.right(1024).contains("%%EOF"))
        return data;
    const bool html = type == "text/html" || type == "application/xhtml+xml";
    if ((!html && type != "text/plain") || data.size() > maxArticleBytes) {
        error = "Unsupported, incomplete or oversized article response.";
        return {};
    }
    QString decoded;
    if (html) {
        auto decoder = QStringDecoder::decoderForHtml(data);
        decoded = decoder.isValid() ? QString(decoder(data)) : QString::fromUtf8(data);
    } else decoded = QString::fromUtf8(data);
    const auto body = html ? articleText(decoded) : decoded.trimmed();
    if (body.isEmpty() || body.size() > 300000) {
        error = "No readable article text or article too long. Use Copy link to access the source.";
        return {};
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&buffer);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setResolution(120);
        writer.setTitle(title);
        writer.setCreator("Darkelf BitTorrent");
        QTextDocument doc;
        doc.setDefaultFont(QFont("Arial", 11));
        QTextCursor cursor(&doc);
        QTextCharFormat heading;
        heading.setFontPointSize(19);
        heading.setFontWeight(QFont::Bold);
        cursor.insertText(title, heading);
        QTextCharFormat source;
        source.setFontPointSize(9);
        source.setForeground(QColor("#594282"));
        cursor.insertText("\n\n" + feed + "\n" + url.toString(QUrl::FullyEncoded), source);
        cursor.insertText("\n\n" + body, QTextCharFormat{});
        doc.print(&writer);
    }
    if (!pdf::signature(bytes) || !bytes.right(1024).contains("%%EOF")) {
        error = "Could not render the article PDF.";
        return {};
    }
    return bytes;
}

// Publish only complete files. QFile::rename never replaces an existing file.
inline QString savePdf(const QString &folder, const QString &title,
                       const QByteArray &bytes, QString &error) {
    if (bytes.isEmpty()) return {};
    QDir dir(folder);
    if (folder.isEmpty() || !dir.isAbsolute() || !dir.mkpath(".")) {
        error = "Cannot access the download folder.";
        return {};
    }
    QTemporaryFile file(dir.filePath(".darkelf-rss-XXXXXX"));
    if (!file.open() || file.write(bytes) != bytes.size() || !file.flush()) {
        error = file.errorString();
        return {};
    }
    file.close();
    const auto stem = pdf::pdfName(title).chopped(4);
    for (int i = 0; i < 1000; ++i) {
        const QString suffix = i ? QString(" (%1)").arg(i) : QString();
        const auto path = dir.filePath(stem + suffix + ".pdf");
        if (QFileInfo::exists(path)) continue;
        if (file.rename(path)) {
            file.setAutoRemove(false);
            return path;
        }
        error = file.errorString();
        return {};
    }
    error = "Too many files with the same article title.";
    return {};
}
}
