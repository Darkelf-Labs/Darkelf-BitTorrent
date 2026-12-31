// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QUrl>
#include <QByteArray>
#include <functional>
namespace darkelf::rss {
using CaptureResult = std::function<void(QByteArray, QString, bool)>;
void captureWebpage(const QUrl &url, CaptureResult done);
std::function<void()> captureWikipedia(const QUrl &url, qint64 pageId, CaptureResult done);
#ifdef DARKELF_WEBPAGE_TEST
void captureFixture(CaptureResult done);
#endif
}
