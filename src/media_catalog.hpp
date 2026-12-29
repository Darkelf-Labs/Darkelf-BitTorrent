// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QJsonArray>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QPair>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QFileInfo>
#include <QVariant>

namespace darkelf::media {
struct Result {
    QString title, creator, format, rights, provider, action;
    QUrl url, source;
    QString filename;
};
struct Batch {
    QList<Result> rows;
    QString next;
};
inline bool httpsHost(const QUrl &u,const QString &host) {
    return u.isValid() && u.scheme()=="https" && u.userInfo().isEmpty() && u.host()==host && (u.port()==-1||u.port()==443);
}
inline QUrl queryUrl(const QString &base,const QList<QPair<QString,QString>> &pairs) {
    QByteArray out=base.toUtf8();out+='?';
    for(const auto &pair:pairs){
        if(!out.endsWith('?'))out+='&';
        out+=QUrl::toPercentEncoding(pair.first);out+='=';out+=QUrl::toPercentEncoding(pair.second);
    }
    return QUrl::fromEncoded(out,QUrl::StrictMode);
}
inline QString textValue(const QJsonValue &v) {
    if(v.isString())return v.toString();
    QStringList parts;for(const auto &item:v.toArray())if(item.isString())parts.append(item.toString());
    return parts.join(", ");
}
inline QString cleanText(QString t) {
    return t.replace("&quot;","\"").replace("&#39;","'").replace("&lt;","<").replace("&gt;",">").replace("&amp;","&").trimmed();
}
inline bool safeId(const QString &s) {
    return QRegularExpression("^[A-Za-z0-9][A-Za-z0-9_.-]{0,99}$").match(s).hasMatch();
}
inline bool safeFile(const QString &s) {
    return !s.isEmpty() && s!="." && s!=".." && !s.contains('/') && !s.contains('\\') &&
        !s.contains(':') && s.toUtf8().size()<=220 && !s.contains(QRegularExpression("[\\x00-\\x1f\\x7f]"));
}
inline QString publicRights(const QJsonValue &value) {
    // Accept explicit PD/CC0 only; no inference from "free" or an upload date.
    QStringList values;
    if(value.isString())values.append(value.toString());else for(const auto &v:value.toArray())if(v.isString())values.append(v.toString());
    if(values.isEmpty())return {};
    QString label;
    for(const auto &entry:values){
        auto u=QUrl(entry.trimmed());
        if((u.scheme()!="https"&&u.scheme()!="http")||u.host()!="creativecommons.org"||!u.userInfo().isEmpty())return {};
        if(u.path()=="/publicdomain/zero/1.0/"||u.path()=="/publicdomain/zero/1.0")label="CC0";
        else if(u.path()=="/publicdomain/mark/1.0/"||u.path()=="/publicdomain/mark/1.0")label="Public domain";
        else return {};
    }
    return label;
}
inline bool blocked(const QJsonValue &v){
    if(v.isUndefined()||v.isNull())return false;
    if(v.isBool())return v.toBool();
    const auto s=v.toVariant().toString().trimmed().toLower();
    return !s.isEmpty()&&s!="false"&&s!="0"&&s!="no";
}
inline Batch gutenberg(const QJsonObject &obj) {
    Batch result;
    QUrl next(obj.value("next").toString());
    if(next.scheme()=="http"&&next.host()=="gutendex.com")next.setScheme("https");
    if(httpsHost(next,"gutendex.com")&&next.path()=="/books/")result.next=next.toString(QUrl::FullyEncoded);
    for(const auto &entry:obj.value("results").toArray()){
        const auto book=entry.toObject();const auto copyright=book.value("copyright");
        if(!copyright.isBool()||copyright.toBool())continue;
        auto title=book.value("title").toString();auto id=book.value("id").toInt();
        if(title.isEmpty()||id<=0)continue;
        QStringList authors;for(const auto &a:book.value("authors").toArray())authors.append(a.toObject().value("name").toString());
        const auto formats=book.value("formats").toObject();
        for(auto it=formats.begin();it!=formats.end();++it){
            QString ext;
            if(it.key()=="application/epub+zip")ext="epub";
            else if(it.key().startsWith("text/plain"))ext="txt";
            else if(it.key()=="application/pdf")ext="pdf";
            else continue;
            QUrl u(it.value().toString());
            if(u.scheme()=="http"&&(u.host()=="www.gutenberg.org"||u.host()=="gutenberg.org"))u.setScheme("https");
            if(!httpsHost(u,"www.gutenberg.org")&&!httpsHost(u,"gutenberg.org"))continue;
            // Exclude HTML or compressed/text wrapper endpoints.
            if(!u.path().endsWith("."+ext,Qt::CaseInsensitive)&&!(ext=="txt"&&u.path().endsWith(".txt.utf-8"))&&
               !(ext=="epub"&&QRegularExpression("\\.epub3?\\.(?:images|noimages)$").match(u.path()).hasMatch()))continue;
            const auto filename=QString("gutenberg-%1.%2").arg(id).arg(ext);
            result.rows.append({title,authors.join("; "),ext.toUpper(),"Public domain (US)","Gutenberg","download",u,QUrl(QString("https://www.gutenberg.org/ebooks/%1").arg(id)),filename});
        }
    }
    return result;
}
inline Batch archiveItems(const QJsonObject &obj,int page) {
    Batch result;auto response=obj.value("response").toObject();
    if(response.value("numFound").toInt()>page*40&&page<250)result.next=QString::number(page+1);
    for(const auto &entry:response.value("docs").toArray()){
        auto item=entry.toObject();auto id=item.value("identifier").toString();
        auto rights=publicRights(item.value("licenseurl"));auto title=textValue(item.value("title"));
        if(rights.isEmpty()||title.isEmpty()||!safeId(id)||blocked(item.value("access-restricted-item")))continue;
        result.rows.append({title,textValue(item.value("creator")),"Select files",rights,"Internet Archive","archive",QUrl("https://archive.org/metadata/"+id),QUrl("https://archive.org/details/"+id),{}});
    }
    return result;
}
// The native torrent provider only advertises explicitly PD/CC0 items
// whose metadata contains a public Archive-generated torrent file.
inline QUrl archiveTorrentQuery(QString input,const QString &category) {
    const QHash<QString,QString> types{{"movies","movies"},{"music","audio"},
        {"books","texts"},{"software","software"},{"pictures","image"},
        {"anime","movies"},{"tv","movies"},{"games","software"}};
    QString q="format:\"Archive BitTorrent\" AND licenseurl:http*publicdomain*";
    if(types.contains(category))q+=" AND mediatype:"+types.value(category);
    if(input.trimmed()!="*"){
        input=input.left(160).replace(QRegularExpression("[^\\p{L}\\p{N}\\s]")," ");
        auto words=input.simplified().split(' ',Qt::SkipEmptyParts);
        if(words.isEmpty())return {};
        for(auto &word:words)word="\""+word+"\"";
        q+=" AND ("+words.join(" AND ")+")";
    }
    return queryUrl("https://archive.org/advancedsearch.php",{{"q",q},{"fl[]","identifier"},
        {"fl[]","title"},{"fl[]","licenseurl"},{"fl[]","access-restricted-item"},
        {"rows","12"},{"page","1"},{"output","json"}});
}
inline QUrl archiveTorrentFile(const QJsonObject &obj,const QString &id) {
    const auto meta=obj.value("metadata").toObject();
    if(!safeId(id)||meta.value("identifier").toString()!=id||publicRights(meta.value("licenseurl")).isEmpty()||
        blocked(meta.value("access-restricted-item"))||blocked(obj.value("is_dark")))return {};
    for(const auto &entry:obj.value("files").toArray()){
        const auto file=entry.toObject();
        if(file.value("name").toString()!=id+"_archive.torrent"||
            file.value("format").toString()!="Archive BitTorrent"||blocked(file.value("private")))continue;
        return QUrl("https://archive.org/download/"+id+"/"+id+"_archive.torrent");
    }
    return {};
}
inline Batch archiveFiles(const QJsonObject &obj,const QString &id) {
    Batch result;auto metadata=obj.value("metadata").toObject();
    auto rights=publicRights(metadata.value("licenseurl"));
    if(!safeId(id)||metadata.value("identifier").toString()!=id||rights.isEmpty()||blocked(metadata.value("access-restricted-item"))||blocked(obj.value("is_dark")))return result;
    const QStringList allowed{"pdf","epub","cbz","cbr","txt","djvu"};
    for(const auto &entry:obj.value("files").toArray()){
        const auto f=entry.toObject();const auto file=f.value("name").toString();
        auto ext=QFileInfo(file).suffix().toLower();
        if(!safeFile(file)||!allowed.contains(ext)||blocked(f.value("private"))||file.endsWith("_files.txt"))continue;
        auto url=QUrl::fromEncoded("https://archive.org/download/"+QUrl::toPercentEncoding(id)+"/"+QUrl::toPercentEncoding(file),QUrl::StrictMode);
        result.rows.append({file,textValue(metadata.value("creator")),ext.toUpper(),rights,"Internet Archive","download",url,QUrl("https://archive.org/details/"+id),file});
        if(result.rows.size()>=100)break;
    }
    return result;
}
inline Batch commons(const QJsonObject &obj,bool video,bool openPdf=false) {
    Batch result;
    auto continuation=obj.value("continue").toObject();
    if(continuation.contains("gsroffset"))result.next=QString::fromUtf8(QJsonDocument(continuation).toJson(QJsonDocument::Compact));
    for(const auto &entry:obj.value("query").toObject().value("pages").toArray()){
        auto item=entry.toObject();const auto infos=item.value("imageinfo").toArray();
        if(infos.isEmpty())continue;
        const auto info=infos.at(0).toObject();auto metadata=info.value("extmetadata").toObject();
        const auto value=[&](const QString &k){return metadata.value(k).toObject().value("value").toString();};
        auto license=publicRights(value("LicenseUrl"));
        if(license.isEmpty()&&openPdf&&!video){
            const QUrl cc(value("LicenseUrl"));
            const auto match=QRegularExpression("^/licenses/(by|by-sa|by-nc|by-nc-sa|by-nd|by-nc-nd)/(1\\.0|2\\.0|2\\.5|3\\.0|4\\.0)/?$").match(cc.path());
            if((cc.scheme()=="https"||cc.scheme()=="http")&&cc.host()=="creativecommons.org"&&cc.userInfo().isEmpty()&&match.hasMatch())
                license="CC "+match.captured(1).toUpper()+" "+match.captured(2);
        }
        if(license.isEmpty()&&value("Copyrighted").toLower()=="false"&&value("LicenseShortName").toLower()=="public domain")license="Public domain";
        auto mime=info.value("mime").toString();QUrl u(info.value("url").toString()),source(info.value("descriptionurl").toString());
        if(license.isEmpty()||!httpsHost(u,"upload.wikimedia.org")||!httpsHost(source,"commons.wikimedia.org"))continue;
        const auto ext=QFileInfo(u.fileName()).suffix().toLower();
        if(video?(!mime.startsWith("video/")||!QStringList{"webm","ogv","mp4"}.contains(ext)):(mime!="application/pdf"||ext!="pdf"))continue;
        if(!safeFile(u.fileName()))continue;
        QString title=item.value("title").toString();
        if(title.startsWith("File:"))title.remove(0,5);
        auto artist=value("Artist");artist.remove(QRegularExpression("<[^>]*>"));
        result.rows.append({cleanText(title),cleanText(artist),ext.toUpper(),license,"Wikimedia Commons","download",u,source,u.fileName()});
    }
    return result;
}
inline Batch youtube(const QJsonObject &obj) {
    Batch result;result.next=obj.value("nextPageToken").toString();
    for(const auto &entry:obj.value("items").toArray()){
        const auto item=entry.toObject();const auto id=item.value("id").toObject().value("videoId").toString();
        if(!QRegularExpression("^[A-Za-z0-9_-]{11}$").match(id).hasMatch())continue;
        const auto sn=item.value("snippet").toObject();
        auto title=cleanText(sn.value("title").toString());
        if(title.isEmpty())continue;
        auto url=queryUrl("https://www.youtube.com/watch",{{"v",id}});
        result.rows.append({title,cleanText(sn.value("channelTitle").toString()),"Video","YouTube viewing only","YouTube","view",url,url,{}});
    }
    return result;
}
}
