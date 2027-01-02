// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "download_menu.hpp"
#include <QtWidgets>
#include "combo_popup.hpp"
#include <QtNetwork>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <memory>

namespace darkelf {
inline QString publicDomain(QString domain) {
    domain=domain.trimmed();
    if(domain.endsWith('.'))domain.chop(1);
    if(domain.contains('/')||domain.contains(':')||domain.contains('@'))return {};
    const auto host=QString::fromLatin1(QUrl::toAce(domain)).toLower();
    if(host.size()>253||!host.contains('.'))return {};
    const QRegularExpression label("^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$");
    for(const auto &part:host.split('.'))if(!label.match(part).hasMatch())return {};
    const auto tld=host.section('.',-1);
    if(!tld.contains(QRegularExpression("[a-z]"))||QStringList{"local","localhost","internal","lan","home","test","invalid","onion"}.contains(tld))return {};
    return host;
}
inline bool publicIp(const QHostAddress &ip) {
    if(!ip.isGlobal()||!ip.scopeId().isEmpty())return false;
    if(ip.protocol()==QAbstractSocket::IPv6Protocol&&!ip.isInSubnet(QHostAddress("2000::"),3))return false;
    for(const auto &subnet:QStringList{"10.0.0.0/8","172.16.0.0/12","192.168.0.0/16","100.64.0.0/10","127.0.0.0/8","169.254.0.0/16","192.0.0.0/24","192.0.2.0/24","198.18.0.0/15","198.51.100.0/24","203.0.113.0/24","224.0.0.0/4","240.0.0.0/4","fc00::/7","fe80::/10","ff00::/8","2001:db8::/32","::ffff:0:0/96"}){
        const auto range=QHostAddress::parseSubnet(subnet);
        if(ip.protocol()==range.first.protocol()&&ip.isInSubnet(range))return false;
    }
    return true;
}
class OsintPanel final : public QWidget {
    QNetworkAccessManager network{this};
    QPointer<QNetworkReply> reply;
    QPointer<QDnsLookup> dns;
    QComboBox *mode;
    QLineEdit *query;
    QLabel *status;
    QTableWidget *results;
    QPushButton *go,*stop;
    quint64 revision=0;
    void row(const QString &field,const QString &value,const QString &source){
        if(value.isEmpty()||results->rowCount()>=250)return;
        const auto n=results->rowCount();results->insertRow(n);
        const QStringList values{field,value,source};
        for(int i=0;i<values.size();++i){
            auto *item=new QTableWidgetItem(values[i].left(3000));
            item->setToolTip(values[i].left(3000));results->setItem(n,i,item);
        }
    }
    void idle(const QString &message){status->setText(message);go->setEnabled(true);stop->setEnabled(false);}
    void cancel(){
        ++revision;
        if(reply){auto *r=reply.data();reply.clear();disconnect(r,nullptr,this,nullptr);r->abort();r->deleteLater();}
        if(dns){auto *d=dns.data();dns.clear();disconnect(d,nullptr,this,nullptr);d->abort();d->deleteLater();}
        go->setEnabled(true);stop->setEnabled(false);
    }
    void dnsSearch(const QString &host,QDnsLookup::Type type){
        auto *d=new QDnsLookup(this);dns=d;d->setName(host);d->setType(type);
        const auto id=revision;
        connect(d,&QDnsLookup::finished,this,[this,d,id,host]{
            if(id!=revision)return;
            dns.clear();
            const QString source="DNS resolver · "+host;
            if(d->error()!=QDnsLookup::NoError){idle("DNS lookup failed: "+d->errorString());d->deleteLater();return;}
            for(const auto &r:d->hostAddressRecords())row("Address",r.value().toString(),source);
            for(const auto &r:d->mailExchangeRecords())row("MX",QString::number(r.preference())+" "+r.exchange(),source);
            for(const auto &r:d->nameServerRecords())row("NS",r.value(),source);
            for(const auto &r:d->canonicalNameRecords())row("CNAME",r.value(),source);
            d->deleteLater();idle(QString::number(results->rowCount())+" DNS records.");
        });
        QTimer::singleShot(15000,this,[this,id]{if(id==revision&&dns){cancel();idle("DNS lookup timed out.");}});
        d->lookup();
    }
    void jsonSearch(const QUrl &url,const QString &term,bool kev){
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setMaximumRedirectsAllowed(5);req.setTransferTimeout(20000);
        req.setRawHeader("User-Agent","Darkelf BitTorrent/0.1.7");
        req.setRawHeader("Accept",kev?"application/json":"application/rdap+json, application/json");
        auto *r=network.get(req);reply=r;
        auto body=std::make_shared<QByteArray>();
        auto tooLarge=std::make_shared<bool>(false);
        const auto id=revision;
        auto read=[r,body,tooLarge]{
            constexpr qsizetype cap=12*1024*1024;
            if(r->bytesAvailable()>cap-body->size()){*tooLarge=true;r->abort();return;}
            *body+=r->readAll();
        };
        connect(r,&QNetworkReply::readyRead,this,read);
        connect(r,&QNetworkReply::finished,this,[this,r,body,tooLarge,id,term,kev]{
            if(id!=revision)return;
            reply.clear();
            constexpr qsizetype cap=12*1024*1024;
            if(r->bytesAvailable()>cap-body->size())*tooLarge=true;
            else *body+=r->readAll();
            const auto source=r->url().host();
            const auto error=r->error();const auto errorText=r->errorString();
            const auto code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool secure=r->url().scheme()=="https";r->deleteLater();
            if(*tooLarge){idle("Catalogue exceeded 12 MiB limit.");return;}
            if(error!=QNetworkReply::NoError||!secure||code!=200){idle("Provider request failed ("+QString::number(code)+"): "+errorText);return;}
            QJsonParseError parseError;
            const auto doc=QJsonDocument::fromJson(*body,&parseError);
            if(parseError.error!=QJsonParseError::NoError||!doc.isObject()){idle("Provider returned invalid JSON.");return;}
            const auto object=doc.object();
            if(kev){
                const auto records=object.value("vulnerabilities");
                if(!records.isArray()){idle("Unexpected CISA catalogue format.");return;}
                const auto words=term.simplified().split(' ',Qt::SkipEmptyParts);
                for(const auto &entry:records.toArray()){
                    const auto v=entry.toObject();
                    const auto cve=v.value("cveID").toString();
                    const auto product=v.value("vendorProject").toString()+" "+v.value("product").toString();
                    const auto haystack=cve+" "+product;
                    bool match=true;for(const auto &word:words)if(!haystack.contains(word,Qt::CaseInsensitive)){match=false;break;}
                    if(match)row(cve,product+" · Added "+v.value("dateAdded").toString(),"CISA KEV");
                    if(results->rowCount()>=250)break;
                }
            }else{
                // Deliberately omit entity/contact/vCard information.
                for(const auto &key:QStringList{"ldhName","unicodeName","handle","name","type","startAddress","endAddress","ipVersion","country"})
                    row(key,object.value(key).toString(),source);
                for(const auto &entry:object.value("status").toArray())row("Status",entry.toString(),source);
                for(const auto &entry:object.value("events").toArray()){
                    const auto e=entry.toObject();row(e.value("eventAction").toString(),e.value("eventDate").toString(),source);
                }
                for(const auto &entry:object.value("nameservers").toArray())row("Nameserver",entry.toObject().value("ldhName").toString(),source);
            }
            idle(QString::number(results->rowCount())+(results->rowCount()==250?" results (limit reached).":" results."));
        });
        QTimer::singleShot(30000,this,[this,id]{if(id==revision&&reply){cancel();idle("Provider request timed out.");}});
    }
    void search(){
        cancel();results->setRowCount(0);
        const auto term=query->text().trimmed();
        if(term.isEmpty()||term.size()>253){idle("Enter a valid search term (up to 253 characters).");return;}
        const auto kind=mode->currentData().toString();
        go->setEnabled(false);stop->setEnabled(true);status->setText("Searching…");
        if(kind=="kev"){
            jsonSearch(QUrl("https://raw.githubusercontent.com/cisagov/kev-data/develop/known_exploited_vulnerabilities.json"),term,true);return;
        }
        if(kind=="ip"){
            QHostAddress ip;
            if(!ip.setAddress(term)||!publicIp(ip)){idle("Enter a public IPv4 or IPv6 address.");return;}
            QUrl url("https://rdap.org");url.setPath("/ip/"+ip.toString());jsonSearch(url,term,false);return;
        }
        const auto domain=publicDomain(term);
        if(domain.isEmpty()){idle("Enter a public domain name, without a URL or path.");return;}
        if(kind=="domain"){QUrl url("https://rdap.org");url.setPath("/domain/"+domain);jsonSearch(url,term,false);return;}
        const auto type=kind=="a"?QDnsLookup::A:kind=="aaaa"?QDnsLookup::AAAA:kind=="mx"?QDnsLookup::MX:QDnsLookup::NS;
        dnsSearch(domain,type);
    }
public:
    explicit OsintPanel(QWidget *parent=nullptr):QWidget(parent){
        auto *layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(12);
        auto *hint=new QLabel("Public domain, network registration and defensive vulnerability research. Queries go to your DNS resolver, RDAP registries or CISA’s public catalogue mirror.");
        hint->setWordWrap(true);layout->addWidget(hint);
        auto *controls=new QHBoxLayout;mode=new darkelf::ComboBox;
        mode->addItem("Domain registration (RDAP)","domain");mode->addItem("Public IP registration (RDAP)","ip");
        mode->addItem("DNS · IPv4 (A)","a");mode->addItem("DNS · IPv6 (AAAA)","aaaa");mode->addItem("DNS · Mail (MX)","mx");mode->addItem("DNS · Nameservers (NS)","ns");mode->addItem("CISA · Known vulnerabilities","kev");
        controls->addWidget(mode);query=new QLineEdit;query->setClearButtonEnabled(true);query->setPlaceholderText("example.com");controls->addWidget(query,1);
        go=new QPushButton("Search");go->setObjectName("primary");controls->addWidget(go);
        stop=new QPushButton("Stop");stop->setEnabled(false);controls->addWidget(stop);layout->addLayout(controls);
        status=new QLabel("Search results are kept only in memory.");status->setTextFormat(Qt::PlainText);status->setWordWrap(true);layout->addWidget(status);
        results=new QTableWidget(0,3);results->setHorizontalHeaderLabels({"Record","Value","Source"});
        results->verticalHeader()->hide();results->verticalHeader()->setDefaultSectionSize(34);
        results->setAlternatingRowColors(true);results->setShowGrid(true);results->setGridStyle(Qt::SolidLine);results->setEditTriggers(QAbstractItemView::NoEditTriggers);
        results->setSelectionBehavior(QAbstractItemView::SelectRows);results->setSelectionMode(QAbstractItemView::SingleSelection);
        results->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);results->setColumnWidth(0,170);results->setColumnWidth(2,180);
        layout->addWidget(results,1);
        auto *actions=new QHBoxLayout;
        auto *clear=new QPushButton("Clear results");actions->addWidget(clear);
        auto *copy=new QPushButton("Copy selected record");actions->addWidget(copy);actions->addStretch();layout->addLayout(actions);
        connect(go,&QPushButton::clicked,this,[this]{search();});
        connect(query,&QLineEdit::returnPressed,this,[this]{if(go->isEnabled())search();});
        connect(stop,&QPushButton::clicked,this,[this]{cancel();idle("Search stopped.");});
        connect(clear,&QPushButton::clicked,this,[this]{cancel();query->clear();results->setRowCount(0);idle("Results cleared.");});
        darkelf::actions::bindRows(results,[this,copy](darkelf::actions::Menu &m,int row){
            m.button(copy);darkelf::actions::hideResult(m,results,row);
        });
        connect(copy,&QPushButton::clicked,this,[this]{const auto n=results->currentRow();if(n<0)return;QStringList fields;for(int c=0;c<3;++c)fields<<results->item(n,c)->text();QApplication::clipboard()->setText(fields.join(" · "));});
        connect(mode,&QComboBox::currentIndexChanged,this,[this](int){cancel();results->setRowCount(0);query->clear();const auto kind=mode->currentData().toString();query->setPlaceholderText(kind=="kev"?"CVE identifier, vendor or product":kind=="ip"?"8.8.8.8":"example.com");idle("Ready to search.");});
    }
    ~OsintPanel() override {cancel();}
};
}
