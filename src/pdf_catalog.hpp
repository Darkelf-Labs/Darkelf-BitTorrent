// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "media_catalog.hpp"
#include "pdf_signature.hpp"
#include <QXmlStreamReader>
namespace darkelf::pdf {
using namespace darkelf::media;
inline bool signature(const QByteArray &head) {
    // Reject error pages, disguised archives, and empty responses; not a full PDF validator.
    return has_pdf_signature(std::string_view(head.constData(),size_t(head.size())));
}
inline QString pdfName(QString title) {
    title=title.simplified().left(70);
    title.replace(QRegularExpression("[^\\p{L}\\p{N}._ -]"),"_");
    if(title.endsWith(".pdf",Qt::CaseInsensitive))title.chop(4);
    while(title.startsWith('.'))title.remove(0,1);
    while(title.endsWith('.'))title.chop(1);
    while(title.toUtf8().size()>190)title.chop(1);
    return (title.trimmed().isEmpty()?QString("document"):title.trimmed())+".pdf";
}
inline QString queryTerms(QString value) {
    value.replace(QRegularExpression("[^\\p{L}\\p{N}\\s]")," ");
    return value.simplified();
}
inline Batch arxiv(const QByteArray &data,int start,QString *error=nullptr) {
    Batch out;QXmlStreamReader xml(data);
    bool root=false,entry=false;int depth=0,entryDepth=0,count=0,total=-1;
    QString title,id,pdf;QStringList authors;
    while(!xml.atEnd()){
        const auto token=xml.readNext();
        if(token==QXmlStreamReader::DTD){if(error)*error="Invalid Atom response (DTD).";return {};}
        if(token==QXmlStreamReader::StartElement){
            ++depth;const auto name=xml.name().toString();
            if(!root){root=true;if(name!="feed"){if(error)*error="Not an arXiv Atom feed.";return {};}}
            if(!entry&&name=="totalResults"){
                total=xml.readElementText().toInt();--depth;
            }else if(!entry&&name=="entry"){
                entry=true;entryDepth=depth;title.clear();id.clear();pdf.clear();authors.clear();
            }else if(entry&&depth==entryDepth+1&&(name=="title"||name=="id")){
                const auto v=xml.readElementText(QXmlStreamReader::SkipChildElements).simplified();--depth;
                if(name=="title")title=v;else id=v;
            }else if(entry&&depth==entryDepth+2&&name=="name"){
                authors.append(xml.readElementText(QXmlStreamReader::SkipChildElements).simplified());--depth;
            }else if(entry&&depth==entryDepth+1&&name=="link"){
                const auto a=xml.attributes();
                if(a.value("type").toString()=="application/pdf"||a.value("title").toString()=="pdf")pdf=a.value("href").toString();
            }
        }else if(token==QXmlStreamReader::EndElement){
            if(entry&&depth==entryDepth){
                entry=false;++count;
                QUrl source(id),u(pdf);
                for(auto *v:{&source,&u})if(v->scheme()=="http"&&(v->host()=="arxiv.org"||v->host()=="export.arxiv.org"))v->setScheme("https");
                const auto valid=[](const QUrl &v){return httpsHost(v,"arxiv.org")||httpsHost(v,"export.arxiv.org");};
                if(title.isEmpty()||!valid(source)||!valid(u)||!source.path().startsWith("/abs/")||!u.path().startsWith("/pdf/")){--depth;continue;}
                if(out.rows.size()<40)out.rows.append({title.left(1000),authors.join("; ").left(1000),"PDF","Public preprint","arXiv","download",u,source,pdfName(title)});
            }
            --depth;
        }
    }
    if(xml.hasError()||!root){if(error)*error="Invalid arXiv Atom response.";return {};}
    if(count>0&&start+count<total&&start+count<1000)out.next=QString::number(start+count);
    return out;
}
inline Batch europe(const QJsonObject &obj,const QString &cursor) {
    Batch out;
    const auto next=obj.value("nextCursorMark").toString();
    if(!next.isEmpty()&&next!=cursor&&next.size()<2048)out.next=next;
    for(const auto &entry:obj.value("resultList").toObject().value("result").toArray()){
        const auto item=entry.toObject();
        if(item.value("isOpenAccess").toString()!="Y")continue;
        const auto title=item.value("title").toString();
        auto id=item.value("pmcid").toString();
        if(title.isEmpty()||!QRegularExpression("^PMC[0-9]{1,12}$").match(id).hasMatch())continue;
        for(const auto &v:item.value("fullTextUrlList").toObject().value("fullTextUrl").toArray()){
            const auto f=v.toObject();
            if(f.value("documentStyle").toString().compare("pdf",Qt::CaseInsensitive)!=0||f.value("availabilityCode").toString()!="OA")continue;
            QUrl u(f.value("url").toString(),QUrl::StrictMode);
            if(u.scheme()=="http"&&(u.host()=="europepmc.org"||u.host()=="www.europepmc.org"))u.setScheme("https");
            if(!u.isValid()||u.scheme()!="https"||!u.userInfo().isEmpty()||u.host().isEmpty()||(u.port()!=-1&&u.port()!=443))continue;
            const QUrl source("https://europepmc.org/articles/"+id);
            out.rows.append({title.left(1000),item.value("authorString").toString().left(1000),"PDF","Open access","Europe PMC","download",u,source,pdfName(title)});
            break;
        }
        if(out.rows.size()>=40)break;
    }
    return out;
}
inline void onlyPdf(Batch &batch) {
    batch.rows.removeIf([](const Result &r){return r.action!="archive"&&r.format!="PDF";});
}
}
