// SPDX-License-Identifier: LGPL-3.0-only
#include "rss_pdf.hpp"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <iostream>
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: "<<#x<<" at "<<__LINE__<<"\n";return 1;}}while(false)
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    using namespace darkelf::rss;
    const QByteArray html=R"(<head><title>Site</title></head><nav>Links</nav>
        <main><article><p>News &amp; updates</p><p>Today <b>in detail</b>.</p>
        <script>unwanted()</script><img src="file:///tmp/private"></article></main>)";
    CHECK(articleText(QString::fromUtf8(html))=="News & updates\n\nToday in detail.");
    QString error;
    const QUrl url("https://example.org/article");
    auto render=[&](const QByteArray &body,const QString &type){
        return articlePdf(body,type,"Test article","Feed",url,error);
    };
    auto bytes=render(html,"text/html; charset=UTF-8");
    CHECK(bytes.startsWith("%PDF-") && bytes.right(1024).contains("%%EOF"));
    CHECK(render(bytes,"application/pdf")==bytes);
    CHECK(render("%PDF-truncated","application/pdf").isEmpty());
    CHECK(render("<script>no text</script>","text/html").isEmpty());
    CHECK(render("not a page","application/octet-stream").isEmpty());
    CHECK(render(QByteArray(maxArticleBytes+1,'x'),"text/plain").isEmpty());
    QTemporaryDir dir;
    CHECK(dir.isValid());
    auto path=savePdf(dir.path(),"Story",bytes,error);
    CHECK(path==dir.filePath("Story.pdf"));
    CHECK(savePdf(dir.path(),"Story",bytes,error)==dir.filePath("Story (1).pdf"));
    CHECK(QFileInfo(savePdf(dir.path(),"../story",bytes,error)).absolutePath()==dir.path());
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly) && file.readAll()==bytes);
}
