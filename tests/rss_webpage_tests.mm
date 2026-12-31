// SPDX-License-Identifier: LGPL-3.0-only
#import <Cocoa/Cocoa.h>
#import <PDFKit/PDFKit.h>
#include "rss_webpage.hpp"
#include <QGuiApplication>
#include <QTimer>
#include <iostream>
int main(int argc, char **argv) {
    QGuiApplication app(argc,argv);
    QTimer::singleShot(0,&app,[&app]{
        darkelf::rss::captureFixture([&app](QByteArray data,QString error,bool direct){
            PDFDocument *doc = [[PDFDocument alloc] initWithData:data.toNSData()];
            bool ok = !direct && error.isEmpty() && doc.pageCount>=2 &&
                [[doc pageAtIndex:0] boundsForBox:kPDFDisplayBoxMediaBox].size.height>2000 &&
                [[doc pageAtIndex:0].string containsString:@"Top of page"] &&
                [doc.string containsString:@"Rendered footer"] && [doc.string containsString:@"Wikipedia contributors"];
            if(!ok) std::cerr<<"Full-page WebKit capture failed: "<<error.toStdString()<<"\n";
            app.exit(ok ? 0 : 1);
        });
    });
    return app.exec();
}
