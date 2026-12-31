// SPDX-License-Identifier: LGPL-3.0-only
#include "zim_reader.hpp"
#include <zim/writer/creator.h>
#include <zim/writer/item.h>
#include <iostream>
#define CHECK_ZIM(expr) do{if(!(expr)){std::cerr<<"Failed at "<<__LINE__<<": "<<#expr<<'\n';return 1;}}while(false)
int main(int argc,char **argv){
    QApplication app(argc,argv);
    using namespace darkelf::offline;
    QTemporaryDir dir;
    CHECK_ZIM(dir.isValid());
    QCoreApplication::setOrganizationName("DarkelfTests");
    QCoreApplication::setApplicationName("OfflineReader");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,dir.path());
    CHECK_ZIM(findLocal(dir.path(),"../outside.zim").isEmpty());
    const auto layout=readingLayout("<table width='1'><tr><td style='width:1px'><a href='Forest'>Forest</a></td></tr></table>");
    CHECK_ZIM(!layout.contains("<table") && !layout.contains("width") && layout.contains("href='Forest'"));
    CHECK_ZIM(!openArchive(dir.filePath("missing.zim")).error.isEmpty());
    for(bool indexed:{false,true}){
        auto file=dir.filePath(indexed?"full.zim":"titles.zim");
        {
            using namespace zim::writer;
            Creator writer;
            writer.configIndexing(indexed,"eng");
            writer.startZimCreation(file.toStdString());
            writer.setMainPath("Home");
            writer.addItem(StringItem::create("Home","text/html","Home",Hints{},"<html><body>Welcome <a href='Forest'>Forest</a></body></html>"));
            writer.addItem(StringItem::create("Forest","text/html","Forest",Hints{},"<html><body>Evergreen trees and mushrooms<img src='tree.png'></body></html>"));
            QImage image(8,8,QImage::Format_RGB32);
            image.fill(Qt::green);
            QBuffer b;b.open(QIODevice::WriteOnly);image.save(&b,"PNG");
            writer.addItem(StringItem::create("tree.png","image/png","Tree",Hints{},b.data().toStdString()));
            writer.finishZimCreation();
        }
        CHECK_ZIM(findLocal(dir.path(),QFileInfo(file).fileName())==file);
        remember("catalogue.zim",file);
        CHECK_ZIM(findLocal(dir.path(),"catalogue.zim")==file);
        auto r=openArchive(file);
        CHECK_ZIM(r.archive && r.home=="Home" && r.indexed==indexed);
        auto titles=search(r.archive,"For",false);
        CHECK_ZIM(titles.hits.size()==1 && titles.hits.first().path=="Forest");
        CHECK_ZIM(search(r.archive,"absent",false).hits.isEmpty());
        if(indexed){
            auto full=search(r.archive,"mushrooms",true);
            CHECK_ZIM(full.hits.size()==1 && full.hits.first().path=="Forest");
        }
        QLabel status;
        Page page(r.archive,&status);
        page.navigate(address(r.home));
        CHECK_ZIM(page.toPlainText().contains("Welcome"));
        page.anchorClicked(QUrl("Forest"));
        CHECK_ZIM(page.toPlainText().contains("mushrooms"));
        CHECK_ZIM(!page.loadResource(QTextDocument::ImageResource,address("tree.png")).value<QImage>().isNull());
        page.navigate(QUrl("https://example.org/"));
        CHECK_ZIM(status.text().contains("blocked"));
        CHECK_ZIM(page.loadResource(QTextDocument::ImageResource,QUrl("file:///tmp/demo")).toByteArray().isEmpty());
        page.backward();CHECK_ZIM(page.toPlainText().contains("Welcome"));
        page.forward();CHECK_ZIM(page.toPlainText().contains("mushrooms"));
    }
    std::cout<<"Offline reader tests passed\n";
}
