// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QXmlStreamReader>
#include <QUrl>
#include <QList>
#include <QString>
#include <QStringList>

namespace darkelf::rss {
struct Entry {QString title, link, kind; qint64 bytes=-1; QString summary,published;};
struct Feed {QString title, error; QList<Entry> items;};
inline bool secure(const QUrl &url) {
    return url.isValid()&&url.scheme()=="https"&&!url.host().isEmpty()&&url.userInfo().isEmpty();
}
inline QString normalizeLink(const QString &value,const QUrl &base){
    if(value.trimmed().isEmpty())return {};
    QUrl link(value.trimmed(),QUrl::StrictMode);
    if(!link.isValid())return {};
    if(link.scheme().compare("magnet",Qt::CaseInsensitive)==0&&link.isValid()&&link.hasQuery())return link.toString(QUrl::FullyEncoded);
    link=base.resolved(link);
    return secure(link)?link.toString(QUrl::FullyEncoded):QString{};
}
inline bool torrentLink(const QString &link,const QString &mime={}){
    const QUrl u(link);
    return u.scheme().compare("magnet",Qt::CaseInsensitive)==0||
        (secure(u)&&(u.path().endsWith(".torrent",Qt::CaseInsensitive)||mime.section(';',0,0).trimmed().compare("application/x-bittorrent",Qt::CaseInsensitive)==0));
}
inline Feed parse(const QByteArray &data,const QUrl &base){
    QXmlStreamReader xml(data);Feed out;Entry item;QString alternate, preferred;bool entry=false,rootSeen=false;int depth=0,entryDepth=0;
    while(!xml.atEnd()){
        auto token=xml.readNext();
        if(token==QXmlStreamReader::DTD){out.error="RSS DTD is not supported.";out.items.clear();return out;}
        if(token==QXmlStreamReader::StartElement){
            ++depth;auto name=xml.name().toString().toLower();
            if(!rootSeen){rootSeen=true;if(name!="rss"&&name!="feed"&&name!="rdf"){out.error="Response is not an RSS or Atom feed.";return out;}}
            if(!entry&&(name=="item"||name=="entry")){
                entry=true;entryDepth=depth;item=Entry{};alternate.clear();preferred.clear();
            }else if(entry&&depth==entryDepth+1&&name=="title"){
                item.title=xml.readElementText(QXmlStreamReader::SkipChildElements).simplified().left(1000);--depth;
            }else if(entry&&depth==entryDepth+1&&(name=="summary"||name=="description"||name=="content"||name=="encoded")){
                auto value=xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed().left(8000);--depth;
                if(item.summary.isEmpty())item.summary=value;
            }else if(entry&&depth==entryDepth+1&&(name=="pubdate"||name=="published"||name=="updated"||name=="date")){
                auto value=xml.readElementText(QXmlStreamReader::SkipChildElements).simplified().left(80);--depth;
                if(item.published.isEmpty())item.published=value;
            }else if(!entry&&name=="title"&&out.title.isEmpty()){
                out.title=xml.readElementText(QXmlStreamReader::SkipChildElements).simplified().left(120);--depth;
            }else if(entry&&depth<=entryDepth+2&&(name=="enclosure"||name=="link"||name=="magneturi"||name=="magnet")){
                const auto attrs=xml.attributes();
                auto mime=attrs.value("type").toString();
                auto length=attrs.value("length").toString().toLongLong();
                auto rel=attrs.value("rel").toString().toLower();
                QString value=attrs.value("url").toString();
                if(value.isEmpty())value=attrs.value("href").toString();
                if(value.isEmpty()){value=xml.readElementText(QXmlStreamReader::SkipChildElements);--depth;}
                auto link=normalizeLink(value,base);
                if(link.isEmpty())continue;
                if(torrentLink(link,mime)){
                    if(preferred.isEmpty()||link.startsWith("magnet:",Qt::CaseInsensitive)){
                        preferred=link;item.bytes=length>0?length:-1;
                    }
                }else if(alternate.isEmpty()&&(rel.isEmpty()||rel=="alternate")&&name=="link")alternate=link;
            }
        }else if(token==QXmlStreamReader::EndElement){
            if(entry&&depth==entryDepth){
                entry=false;item.link=preferred.isEmpty()?alternate:preferred;
                item.kind=preferred.isEmpty()?"rss-link":"torrent";
                if(!item.title.isEmpty()&&!item.link.isEmpty()&&out.items.size()<500)out.items.append(item);
            }
            --depth;
        }
    }
    if(xml.hasError()||!rootSeen){out.items.clear();out.error="Invalid or incomplete RSS/Atom XML.";}
    return out;
}
}
