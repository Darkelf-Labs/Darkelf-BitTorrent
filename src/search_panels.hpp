// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QtWidgets>
#include "combo_popup.hpp"
#include <QtNetwork>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>
#include <QPageSize>
#include <QProcess>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QPointer>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <utility>
#include <functional>
#include <memory>
#include "catalog.hpp"
#include "media_catalog.hpp"

namespace darkelf::searchui {
inline void adjustable(QTableWidget *t) {
    auto *h=t->horizontalHeader();
    h->setStretchLastSection(false);
    h->setSectionResizeMode(QHeaderView::Interactive);
    h->setMinimumSectionSize(65);
    h->setSectionsMovable(false);
    t->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    t->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    t->setTextElideMode(Qt::ElideRight);
    // Once the widget is visible, size to the available width. Never override a manual drag.
    auto *timer=new QTimer(t);
    timer->setInterval(75);
    QObject::connect(timer,&QTimer::timeout,t,[t,timer]{
        if(!t->isVisible()||t->viewport()->width()<250)return;
        timer->stop();
        t->horizontalHeader()->setStretchLastSection(false);
        t->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        int remaining=t->viewport()->width();
        for(int i=1;i<t->columnCount();++i){
            const int w=qMax(110,remaining/(t->columnCount()+3));
            t->setColumnWidth(i,w);
        }
        int other=0;for(int i=1;i<t->columnCount();++i)other+=t->columnWidth(i);
        t->setColumnWidth(0,qMax(240,t->viewport()->width()-other));
        timer->deleteLater();
    });
    timer->start();
    QObject::connect(h,&QHeaderView::sectionHandleDoubleClicked,t,[t](int section){
        t->resizeColumnToContents(section);
    });
}
inline QTableWidget *resultsTable(const QStringList &headers) {
    auto *t=new QTableWidget(0,headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);t->setShowGrid(true);t->setGridStyle(Qt::SolidLine);
    t->verticalHeader()->hide();t->verticalHeader()->setDefaultSectionSize(34);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    adjustable(t);return t;
}
inline QTableWidgetItem *cell(QTableWidget *t,int row,int col,const QString &s) {
    auto *item=new QTableWidgetItem(s);item->setToolTip(s);t->setItem(row,col,item);return item;
}
inline void primary(QPushButton *b) { b->setProperty("primary",true);b->setObjectName("primary"); }
inline bool secure(const QUrl &u){ return u.isValid()&&u.scheme()=="https"&&!u.host().isEmpty()&&u.userInfo().isEmpty(); }
inline QNetworkRequest req(const QUrl &u) {
    QNetworkRequest r(u);
    r.setHeader(QNetworkRequest::UserAgentHeader,"DarkelfBitTorrent/0.1.5 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent)");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    r.setTransferTimeout(30000);r.setMaximumRedirectsAllowed(3);
    return r;
}
using Response=std::function<void(QByteArray,QString,QUrl)>;
inline QNetworkReply *get(QNetworkAccessManager &network,const QUrl &url,QObject *owner,
                          qint64 limit,Response handler,bool json=false) {
    auto request=req(url);
    if(json){request.setRawHeader("Accept","application/json");request.setRawHeader("Api-User-Agent","DarkelfBitTorrent/0.1.5 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent)");}
    auto *r=network.get(request);
    auto bytes=std::make_shared<QByteArray>();auto issue=std::make_shared<QString>();
    auto read=[r,bytes,issue,limit]{
        if(!issue->isEmpty())return;
        if(r->bytesAvailable()>limit-bytes->size()){*issue="Catalogue response exceeds size limit.";r->abort();return;}
        bytes->append(r->readAll());
    };
    QObject::connect(r,&QNetworkReply::readyRead,owner,read);
    QTimer::singleShot(40000,r,[r,issue]{if(!r->isFinished()){*issue="Request timed out.";r->abort();}});
    QObject::connect(r,&QNetworkReply::finished,owner,[r,bytes,issue,read,handler=std::move(handler)]{
        read();const int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(issue->isEmpty()&&(r->error()!=QNetworkReply::NoError||code!=200))
            *issue=QString("HTTP %1: %2").arg(code).arg(r->errorString());
        const auto finalUrl=r->url();r->deleteLater();handler(*bytes,*issue,finalUrl);
    });
    return r;
}
inline QJsonObject jsonObject(const QByteArray &bytes,QString &error) {
    if(!error.isEmpty())return {};
    QJsonParseError parse;const auto doc=QJsonDocument::fromJson(bytes,&parse);
    if(parse.error!=QJsonParseError::NoError||!doc.isObject()){error="Invalid JSON: "+parse.errorString();return {};}
    const auto object=doc.object();
    if(object.contains("error")){const auto e=object.value("error").toObject();error=e.value("code").toString()+": "+e.value("info").toString();}
    return object;
}
struct Endpoint {QString title,url,kind;};

class CataloguePanel final:public QWidget {
    QNetworkAccessManager network{this};
    QList<Endpoint> endpoints;
    QLineEdit *query;QComboBox *provider;QTableWidget *rows;QLabel *status;
    QPushButton *searchButton,*downloadButton;
    QList<QPointer<QNetworkReply>> pending;
    QSet<QString> seen;QStringList errors;quint64 revision=0;int active=0;bool started=false;
    std::function<void(QUrl,QString,QString)> download;
    void stop() {
        ++revision;active=0;auto old=pending;pending.clear();
        for(auto r:old)if(r)r->abort();
        searchButton->setText("Search");
    }
    void updateStatus() {
        status->setText(QString("%1 results · %2 pending · %3 failed").arg(rows->rowCount()).arg(active).arg(errors.size())+
            (errors.isEmpty()?QString():QString(" — ")+errors.constFirst()));
        status->setToolTip(errors.join("\n"));searchButton->setText(active?"Stop":"Search");
    }
    void run() {
        if(active){stop();status->setText("Search stopped.");return;}
        started=true;stop();const auto id=revision;seen.clear();errors.clear();rows->setRowCount(0);
        const auto term=query->text().trimmed().isEmpty()?QString("*"):query->text().trimmed();
        QList<Endpoint> chosen;for(int i=0;i<endpoints.size();++i)if(provider->currentIndex()==0||provider->currentIndex()==i+1)chosen.append(endpoints.at(i));
        active=chosen.size();updateStatus();
        for(const auto &p:chosen){
            auto *r=get(network,QUrl(p.url),this,48LL*1024*1024,[this,p,term,id](QByteArray bytes,QString issue,QUrl base){
                if(id!=revision)return;
                if(!issue.isEmpty())errors.append(p.title+": "+issue);
                else {
                    QRegularExpression re(R"re(href\s*=\s*["']([^"'<>]{1,2048}\.(?:zim|torrent))["'])re",QRegularExpression::CaseInsensitiveOption);
                    auto it=re.globalMatch(QString::fromUtf8(bytes));
                    while(it.hasNext()&&rows->rowCount()<10000) {
                        auto url=base.resolved(QUrl(it.next().captured(1)));
                        const QString name=url.fileName(), link=url.toString(QUrl::FullyEncoded);
                        const QString suffix=p.kind=="zim"?".zim":".torrent";
                        if(!secure(url)||url.host()!=base.host()||!name.endsWith(suffix,Qt::CaseInsensitive)||seen.contains(link)
                            ||!darkelf::matches(name.toStdString(),term.toStdString()))continue;
                        if(p.kind=="zim"&&name.startsWith("speedtest_",Qt::CaseInsensitive))continue;
                        seen.insert(link);const int row=rows->rowCount();rows->insertRow(row);
                        auto *item=cell(rows,row,0,name);item->setData(Qt::UserRole,link);item->setData(Qt::UserRole+1,p.kind);
                        cell(rows,row,1,"—");cell(rows,row,2,p.title);cell(rows,row,3,p.kind=="zim"?"Direct":"Torrent");
                    }
                }
                --active;if(!active)pending.clear();updateStatus();
            });pending.append(r);
        }
    }
    void selected() {
        auto *item=rows->item(rows->currentRow(),0);if(!item)return;
        download(QUrl(item->data(Qt::UserRole).toString()),item->text(),item->data(Qt::UserRole+1).toString());
    }
protected:
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        if(!started){started=true;QTimer::singleShot(0,this,[this]{if(!active&&rows->rowCount()==0)run();});}
    }
public:
    CataloguePanel(QList<Endpoint> sources,bool zim,std::function<void(QUrl,QString,QString)> action,QWidget *parent=nullptr)
        :QWidget(parent),endpoints(std::move(sources)),download(std::move(action)) {
        auto *layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(10);
        auto *line=new QHBoxLayout;
        query=new QLineEdit;query->setPlaceholderText(zim?"Language, collection, edition or *":"Distribution, version, architecture or *");
        line->addWidget(query,1);searchButton=new QPushButton("Search");primary(searchButton);line->addWidget(searchButton);layout->addLayout(line);
        provider=new darkelf::ComboBox;provider->addItem(zim?"All ZIM archives":"All Linux distributions");
        for(const auto &source:endpoints)provider->addItem(source.title);
        layout->addWidget(provider);
        status=new QLabel("Loading catalogue…");status->setWordWrap(true);status->setTextFormat(Qt::PlainText);layout->addWidget(status);
        rows=resultsTable({"Name","Size","Provider","Transfer type"});layout->addWidget(rows,1);
        auto *footer=new QHBoxLayout;auto *copy=new QPushButton("Copy selected link");footer->addWidget(copy);footer->addStretch();
        downloadButton=new QPushButton("Download selected");primary(downloadButton);downloadButton->setEnabled(false);footer->addWidget(downloadButton);layout->addLayout(footer);
        connect(searchButton,&QPushButton::clicked,this,[this]{run();});
        connect(query,&QLineEdit::returnPressed,this,[this]{if(active)stop();run();});
        connect(provider,&QComboBox::currentIndexChanged,this,[this](int){if(active)stop();run();});
        connect(rows,&QTableWidget::itemSelectionChanged,this,[this]{downloadButton->setEnabled(rows->currentRow()>=0&&rows->item(rows->currentRow(),0));});
        connect(rows,&QTableWidget::cellDoubleClicked,this,[this](int,int){selected();});
        connect(downloadButton,&QPushButton::clicked,this,[this]{selected();});
        connect(copy,&QPushButton::clicked,this,[this]{if(auto *item=rows->item(rows->currentRow(),0))QApplication::clipboard()->setText(item->data(Qt::UserRole).toString());});
    }
};

class WikiArticles final:public QWidget {
    QNetworkAccessManager network{this};
    QLineEdit *query;QComboBox *language;QTableWidget *rows;QLabel *status;
    QPushButton *searchButton,*nextButton,*saveButton;
    QPointer<QNetworkReply> pending;
    quint64 revision=0;QString term,host;QString continuation;int offset=0;
    std::function<QString()> destination;
    QString articleUrl(qint64 id)const {return "https://"+host+"/?curid="+QString::number(id);}
    QUrl api(const QList<QPair<QString,QString>> &args)const {
        auto params=args;params.append(QPair<QString, QString>{"action","query"});params.append(QPair<QString, QString>{"format","json"});params.append(QPair<QString, QString>{"formatversion","2"});
        return darkelf::media::queryUrl("https://"+host+"/w/api.php",params);
    }
    void cancel() {++revision;if(pending){auto *old=pending.data();pending.clear();old->abort();}searchButton->setText("Search");}
    void controls() { nextButton->setEnabled(!pending&&!continuation.isEmpty());saveButton->setEnabled(!pending&&rows->item(rows->currentRow(),0)!=nullptr); }
    void run(bool more=false) {
        if(pending){cancel();status->setText("Stopped.");controls();return;}
        if(!more){term=query->text().trimmed();host=language->currentData().toString()+".wikipedia.org";offset=0;continuation.clear();rows->setRowCount(0);}
        if(term.isEmpty()){status->setText("Enter an article title or topic.");controls();return;}
        const auto id=++revision;searchButton->setText("Stop");status->setText("Searching Wikipedia…");
        QList<QPair<QString,QString>> params{{"list","search"},{"srnamespace","0"},{"srsearch",term},{"srlimit","50"},{"srprop","wordcount|timestamp"}};
        if(more){params.append(QPair<QString, QString>{"sroffset",QString::number(offset)});params.append(QPair<QString, QString>{"continue",continuation});}
        pending=get(network,api(params),this,4*1024*1024,[this,id](QByteArray bytes,QString issue,QUrl){
            if(id!=revision)return;
            pending.clear();searchButton->setText("Search");auto object=jsonObject(bytes,issue);
            if(!issue.isEmpty()){status->setText("Wikipedia: "+issue);controls();return;}
            const auto response=object.value("query").toObject().value("search").toArray();
            const auto c=object.value("continue").toObject();continuation=c.value("continue").toString();offset=c.value("sroffset").toInt();
            for(const auto &v:response){
                const auto o=v.toObject();const auto title=o.value("title").toString();const auto pageId=o.value("pageid").toInteger();
                if(title.isEmpty()||pageId<=0)continue;const int row=rows->rowCount();rows->insertRow(row);
                auto *item=cell(rows,row,0,title);item->setData(Qt::UserRole,QVariant::fromValue(pageId));
                cell(rows,row,1,QString::number(o.value("wordcount").toInt()));cell(rows,row,2,o.value("timestamp").toString().left(10));cell(rows,row,3,"PDF");
            }
            status->setText(rows->rowCount()?QString("%1 articles%2").arg(rows->rowCount()).arg(continuation.isEmpty()?"":" · More available"):"No articles found. Try a broader search.");
            controls();
        },true);controls();
    }
    void save() {
        if(pending)return;auto *item=rows->item(rows->currentRow(),0);if(!item)return;
        const auto pageId=item->data(Qt::UserRole).toLongLong();const auto id=++revision;
        status->setText("Fetching article for text PDF…");searchButton->setText("Stop");
        pending=get(network,api({{"pageids",QString::number(pageId)},{"prop","extracts|info"},{"explaintext","1"}}),this,16*1024*1024,
            [this,id,pageId](QByteArray bytes,QString issue,QUrl){
                if(id!=revision)return;pending.clear();searchButton->setText("Search");
                const auto o=jsonObject(bytes,issue);
                if(!issue.isEmpty()){status->setText("PDF export: "+issue);controls();return;}
                const auto pages=o.value("query").toObject().value("pages").toArray();
                const auto p=pages.isEmpty()?QJsonObject():pages.first().toObject();
                const auto title=p.value("title").toString(),extract=p.value("extract").toString();
                const auto rev=p.value("lastrevid").toInteger();
                if(extract.trimmed().isEmpty()||rev<=0){status->setText("Wikipedia did not return an article text extract.");controls();return;}
                QString name=title;name.replace(QRegularExpression(R"([/\\:*?"<>|\x00-\x1f])"),"_");name=name.left(120).trimmed();
                if(name.isEmpty()||name=="."||name=="..")name="Wikipedia article";
                while(name.toUtf8().size()>200)name.chop(1);
                const QString dir=destination();QString path=QDir(dir).filePath(name+".pdf");
                for(int i=1;QFileInfo::exists(path);++i)path=QDir(dir).filePath(name+" ("+QString::number(i)+").pdf");
                // Text-only print output: no HTML resources, browser, or network-loaded images.
                QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){status->setText("Cannot save PDF: "+file.errorString());controls();return;}
                const QString source="https://"+host+"/w/index.php?oldid="+QString::number(rev);
                QTextDocument doc;doc.setDefaultFont(QFont("Arial",11));
                doc.setPlainText(title+"\n\n"+extract+"\n\nSource: Wikipedia contributors\n"+source+
                    "\nArticle and revision history: "+articleUrl(pageId)+"\nText license: CC BY-SA 4.0 — https://creativecommons.org/licenses/by-sa/4.0/\n"+
                    "Text-only extract formatted by Darkelf BitTorrent; images, tables, references or other elements may be omitted.\n");
                {QPdfWriter writer(&file);writer.setPageSize(QPageSize(QPageSize::A4));writer.setResolution(120);writer.setTitle(title);writer.setCreator("Darkelf BitTorrent");doc.print(&writer);}
                if(file.error()!=QFileDevice::NoError||!file.commit())status->setText("Cannot save PDF: "+file.errorString());
                else status->setText("Saved PDF: "+path);
                controls();
            },true);controls();
    }
public:
    WikiArticles(std::function<QString()> folder,QWidget *parent=nullptr):QWidget(parent),destination(std::move(folder)) {
        auto *layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(10);
        auto *line=new QHBoxLayout;query=new QLineEdit;query->setPlaceholderText("Search Wikipedia articles by title or topic");line->addWidget(query,1);
        searchButton=new QPushButton("Search");primary(searchButton);line->addWidget(searchButton);layout->addLayout(line);
        line=new QHBoxLayout;language=new darkelf::ComboBox;
        const QList<QPair<QString,QString>> languages{{"English","en"},{"Vietnamese","vi"},{"Spanish","es"},{"French","fr"},{"German","de"},{"Chinese","zh"},{"Japanese","ja"},{"Portuguese","pt"},{"Arabic","ar"},{"Russian","ru"}};
        for(const auto &l:languages)language->addItem(l.first,l.second);line->addWidget(language,1);
        nextButton=new QPushButton("Next page");nextButton->setEnabled(false);line->addWidget(nextButton);layout->addLayout(line);
        status=new QLabel("Search online, then save a text PDF for offline reading.");status->setTextFormat(Qt::PlainText);status->setWordWrap(true);layout->addWidget(status);
        rows=resultsTable({"Article","Words","Updated","Format"});layout->addWidget(rows,1);
        auto *footer=new QHBoxLayout;auto *copy=new QPushButton("Copy source");footer->addWidget(copy);footer->addStretch();
        saveButton=new QPushButton("Save selected PDF");primary(saveButton);saveButton->setEnabled(false);footer->addWidget(saveButton);layout->addLayout(footer);
        connect(searchButton,&QPushButton::clicked,this,[this]{run();});connect(query,&QLineEdit::returnPressed,this,[this]{if(pending)cancel();run();});
        connect(language,&QComboBox::currentIndexChanged,this,[this](int){cancel();continuation.clear();rows->setRowCount(0);if(!query->text().trimmed().isEmpty())run();else controls();});
        connect(nextButton,&QPushButton::clicked,this,[this]{run(true);});connect(saveButton,&QPushButton::clicked,this,[this]{save();});
        connect(rows,&QTableWidget::itemSelectionChanged,this,[this]{controls();});
        connect(rows,&QTableWidget::cellDoubleClicked,this,[this](int,int){save();});
        connect(copy,&QPushButton::clicked,this,[this]{if(auto *item=rows->item(rows->currentRow(),0))QApplication::clipboard()->setText(articleUrl(item->data(Qt::UserRole).toLongLong()));});
    }
};
inline void openKiwix(QWidget *parent,QLabel *status,const QString &folder) {
    auto path=QFileDialog::getOpenFileName(parent,"Open local ZIM in Kiwix",folder,"ZIM archives (*.zim)");
    if(path.isEmpty())return;
#ifdef Q_OS_MACOS
    auto *process=new QProcess(parent);
    QObject::connect(process,&QProcess::errorOccurred,status,[process,status](QProcess::ProcessError){status->setText("Could not launch Kiwix. Install the native Kiwix app first.");process->deleteLater();});
    QObject::connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),status,[process,status](int code,QProcess::ExitStatus){
        status->setText(code==0?"Archive sent to Kiwix. Search inside the native reader.":"Kiwix could not be opened. Install Kiwix for macOS.");process->deleteLater();
    });
    process->start("/usr/bin/open",{"-a","Kiwix",path});
#else
    const QString executable=QStandardPaths::findExecutable("kiwix-desktop");
    if(executable.isEmpty()||!QProcess::startDetached(executable,{path}))status->setText("Install Kiwix Desktop to open local ZIM archives.");
    else status->setText("Archive sent to Kiwix Desktop.");
#endif
}
} // namespace darkelf::searchui
