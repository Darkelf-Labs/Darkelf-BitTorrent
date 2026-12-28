// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <initializer_list>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
namespace darkelf {
enum class NavIcon {Transfer,Search,Globe,Disc,Download,Providers,Settings,Log,Rss,Books,Pdf,Video,Create,Osint,Info};
inline QIcon navIcon(NavIcon kind,
                     const QColor &accent = QColor("#c39aea"),
                     const QColor &surface = QColor("#100d15")) {
    QIcon icon;
    for(int dpr:{1,2,3}){
        QPixmap pix(20*dpr,20*dpr);pix.setDevicePixelRatio(dpr);pix.fill(Qt::transparent);
        QPainter p(&pix);p.setRenderHint(QPainter::Antialiasing);
        p.scale(20.0/24,20.0/24);
        p.setPen(QPen(accent,1.75,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        auto line=[&](qreal x,qreal y,qreal a,qreal b){p.drawLine(QPointF(x,y),QPointF(a,b));};
        auto box=[&](qreal x,qreal y,qreal w,qreal h){p.drawRoundedRect(QRectF(x,y,w,h),2,2);};
        auto path=[&](std::initializer_list<QPointF> points){QPainterPath s;bool first=true;for(const auto &q:points){if(first){s.moveTo(q);first=false;}else s.lineTo(q);}p.drawPath(s);};
        switch(kind){
        case NavIcon::Transfer: line(7,3,7,20);path({{3,16},{7,20},{11,16}});line(17,21,17,4);path({{13,8},{17,4},{21,8}});break;
        case NavIcon::Search:p.drawEllipse(QRectF(3,3,13,13));line(14,14,21,21);break;
        case NavIcon::Globe:p.drawEllipse(QRectF(3,3,18,18));p.drawEllipse(QRectF(8,3,8,18));line(3,12,21,12);break;
        case NavIcon::Disc:p.drawEllipse(QRectF(3,3,18,18));p.drawEllipse(QRectF(10,10,4,4));line(14,10,18,6);break;
        case NavIcon::Download:line(12,3,12,15);path({{7,10},{12,15},{17,10}});path({{4,16},{4,21},{20,21},{20,16}});break;
        case NavIcon::Providers:box(3,3,7,7);box(14,3,7,7);box(3,14,7,7);box(14,14,7,7);break;
        case NavIcon::Settings:for(int y:{5,12,19})line(3,y,21,y);p.setBrush(surface);p.drawEllipse(QRectF(7,2,6,6));p.drawEllipse(QRectF(14,9,6,6));p.drawEllipse(QRectF(5,16,6,6));break;
        case NavIcon::Log:box(5,3,14,18);line(8,7,16,7);line(8,11,16,11);line(8,15,14,15);break;
        case NavIcon::Rss:p.drawArc(QRectF(-7,8,22,22),0,90*16);p.drawArc(QRectF(-13,2,34,34),0,90*16);p.setBrush(accent);p.drawEllipse(QRectF(3,17,3,3));break;
        case NavIcon::Books:path({{12,6},{3,3},{3,18},{12,21},{21,18},{21,3},{12,6},{12,21}});break;
        case NavIcon::Pdf:path({{5,3},{14,3},{19,8},{19,21},{5,21},{5,3}});path({{14,3},{14,8},{19,8}});line(8,13,16,13);line(8,17,14,17);break;
        case NavIcon::Video:box(3,5,18,14);path({{10,9},{15,12},{10,15},{10,9}});break;
        case NavIcon::Osint:p.drawEllipse(QRectF(3,3,18,18));path({{16,8},{14,14},{8,16},{10,10},{16,8}});break;
        case NavIcon::Info:p.drawEllipse(QRectF(3,3,18,18));line(12,11,12,17);p.setBrush(accent);p.drawEllipse(QRectF(11,7,2,2));break;
        case NavIcon::Create:box(3,3,18,18);line(12,7,12,17);line(7,12,17,12);break;
        }
        p.end();icon.addPixmap(pix,QIcon::Normal);icon.addPixmap(pix,QIcon::Selected);
    }
    return icon;
}
}
