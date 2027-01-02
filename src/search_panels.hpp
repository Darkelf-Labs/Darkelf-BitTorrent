// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "download_menu.hpp"
#include <QtWidgets>
#ifdef Q_OS_MACOS
#include "rss_pdf.hpp"
#include "rss_webpage.hpp"
#endif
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
    r.setHeader(QNetworkRequest::UserAgentHeader,"DarkelfBitTorrent/0.1.9 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent)");
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    r.setTransferTimeout(30000);r.setMaximumRedirectsAllowed(3);
    return r;
}
using Response=std::function<void(QByteArray,QString,QUrl)>;
inline QNetworkReply *get(QNetworkAccessManager &network,const QUrl &url,QObject *owner,
                          qint64 limit,Response handler,bool json=false) {
    auto request=req(url);
    if(json){request.setRawHeader("Accept","application/json");request.setRawHeader("Api-User-Agent","DarkelfBitTorrent/0.1.9 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent)");}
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

using TransferNotice = std::function<void(QString,bool)>;
using CatalogueAction = std::function<bool(QUrl,QString,QString,TransferNotice)>;

class CataloguePanel final:public QWidget {
    QNetworkAccessManager network{this};
    QList<Endpoint> endpoints;
    const bool zimMode;
    QLineEdit *query;QComboBox *provider;QTableWidget *rows;QLabel *status;
    QPushButton *searchButton,*downloadButton;
    QList<QPointer<QNetworkReply>> pending;
    QSet<QString> seen;QStringList errors;quint64 revision=0;int active=0;bool started=false;
    CatalogueAction download;
    std::function<QString(QString)> localPath;
    std::function<void(QString)> readLocal;
    QLabel *feedback=nullptr;
    QHash<QString,QString> transferState;
    QSet<QString> downloading;
    void refreshDownload() {
        const auto *item=rows->item(rows->currentRow(),0);
        const bool chosen=item && item->isSelected();
        const auto link=chosen?item->data(Qt::UserRole).toString():QString();
        const bool busy=downloading.contains(link);
        downloadButton->setEnabled(chosen && !busy);
        if(!feedback)return;
        const auto state=transferState.value(link);
        const bool ready=chosen && !busy && localPath && !localPath(item->text()).isEmpty();
        if(ready){
            feedback->setText("Available offline");
            downloadButton->setText("Open in reader");
            return;
        }
        feedback->setText(state=="Download complete"?QString():state);
        downloadButton->setText(busy ? (state=="Connecting…" ? "Connecting…" : "Downloading…") : "Download selected");
    }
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
    void resetCatalogue() {
        stop();
        seen.clear();
        errors.clear();
        rows->setRowCount(0);
        refreshDownload();
        status->setToolTip({});
        if(zimMode)status->setText("Enter a search term or * to list all ZIM archives.");
    }
    void run() {
        if(active){stop();status->setText("Search stopped.");return;}
        started=true;
        resetCatalogue();
        const auto id=revision;
        auto term=query->text().trimmed();
        if(zimMode){
            // The shared matcher treats an empty set of search words as a wildcard.
            if(term!="*" && darkelf::normalize(term.toStdString()).find_first_not_of(" *")==std::string::npos)return;
        }else if(term.isEmpty())term="*";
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
        if(!item->isSelected())return;
        const auto link=item->data(Qt::UserRole).toString();
        const auto kind=item->data(Qt::UserRole+1).toString();
        if(kind!="zim"){download(QUrl(link),item->text(),kind,{});return;}
        if(downloading.contains(link))return;
        if(localPath && readLocal){
            const auto file=localPath(item->text());
            if(!file.isEmpty()){readLocal(file);return;}
            if(downloadButton->text()=="Open in reader"){
                refreshDownload();
                feedback->setText("File missing. Download again to read.");
                return;
            }
        }
        QPointer<CataloguePanel> panel(this);
        auto notify=[panel,link](QString message,bool finished){
            if(!panel)return;
            if(finished)panel->downloading.remove(link);
            panel->transferState.insert(link,message);
            panel->refreshDownload();
        };
        downloading.insert(link);
        notify("Connecting…",false);
        if(!download(QUrl(link),item->text(),kind,notify))
            notify("Could not start. Check the Execution Log.",true);
    }
protected:
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        if(feedback)refreshDownload();
        if(!zimMode && !started){started=true;QTimer::singleShot(0,this,[this]{if(!active&&rows->rowCount()==0)run();});}
    }
public:
    void setReader(std::function<QString(QString)> locate, std::function<void(QString)> open){
        localPath=std::move(locate);readLocal=std::move(open);
        refreshDownload();
    }
    CataloguePanel(QList<Endpoint> sources,bool zim,CatalogueAction action,QWidget *parent=nullptr)
        :QWidget(parent),endpoints(std::move(sources)),zimMode(zim),download(std::move(action)) {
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
        if(zim){
            feedback=new QLabel;
            resetCatalogue();
            connect(query,&QLineEdit::textChanged,this,[this](const QString &text){
                if(text.trimmed().isEmpty())resetCatalogue();
            });
            feedback->setTextFormat(Qt::PlainText);
            feedback->setWordWrap(true);
            footer->insertWidget(2,feedback);
            downloadButton->setCursor(Qt::PointingHandCursor);
            downloadButton->setMinimumWidth(downloadButton->sizeHint().width());
            downloadButton->setStyleSheet(
                "QPushButton#primary:enabled:pressed {"
                "background:palette(dark);border:2px inset palette(highlight);"
                "padding:9px 11px 5px 11px;}"
            );
        }
        connect(searchButton,&QPushButton::clicked,this,[this]{run();});
        connect(query,&QLineEdit::returnPressed,this,[this]{if(active)stop();run();});
        connect(provider,&QComboBox::currentIndexChanged,this,[this](int){if(active)stop();run();});
        connect(rows,&QTableWidget::itemSelectionChanged,this,[this]{refreshDownload();});
        connect(rows,&QTableWidget::currentCellChanged,this,[this]{refreshDownload();});
        darkelf::actions::bindRows(rows,[this,copy](darkelf::actions::Menu &m,int row){
            refreshDownload();
            m.button(downloadButton);m.button(copy);
            const auto name=rows->item(row,0)->text();
            const auto file=localPath?localPath(name):QString();
            if(!file.isEmpty())darkelf::actions::fileActions(m,rows,{file,darkelf::actions::snapshot(file)},[this]{refreshDownload();});
            darkelf::actions::hideResult(m,rows,row);
        });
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
    std::function<void()> stopCapture;
    bool busy()const { return pending || bool(stopCapture); }
    quint64 revision=0;QString term,host;QString continuation;int offset=0;
    std::function<QString()> destination;
    QString articleUrl(qint64 id)const {return "https://"+host+"/?curid="+QString::number(id);}
    QUrl api(const QList<QPair<QString,QString>> &args)const {
        auto params=args;params.append(QPair<QString, QString>{"action","query"});params.append(QPair<QString, QString>{"format","json"});params.append(QPair<QString, QString>{"formatversion","2"});
        return darkelf::media::queryUrl("https://"+host+"/w/api.php",params);
    }
    void cancel() {++revision;
        if(stopCapture){auto stop=std::exchange(stopCapture,std::function<void()>{});stop();}
        if(pending){auto *old=pending.data();pending.clear();old->abort();}searchButton->setText("Search");}
    void controls() { nextButton->setEnabled(!busy()&&!continuation.isEmpty());saveButton->setEnabled(!busy()&&rows->item(rows->currentRow(),0)!=nullptr); }
    void run(bool more=false) {
        if(busy()){cancel();status->setText("Stopped.");controls();return;}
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
                if(title.isEmpty()||pageId<=0)continue;
                const int row=rows->rowCount();rows->insertRow(row);
                auto *item=cell(rows,row,0,title);item->setData(Qt::UserRole,QVariant::fromValue(pageId));
                cell(rows,row,1,QString::number(o.value("wordcount").toInt()));cell(rows,row,2,o.value("timestamp").toString().left(10));cell(rows,row,3,"PDF");
            }
            status->setText(rows->rowCount()?QString("%1 articles%2").arg(rows->rowCount()).arg(continuation.isEmpty()?"":" · More available"):"No articles found. Try a broader search.");
            controls();
        },true);controls();
    }
    void save() {
        if(busy())return;
        auto *item=rows->item(rows->currentRow(),0);if(!item)return;
        const auto pageId=item->data(Qt::UserRole).toLongLong();const auto id=++revision;
#ifdef Q_OS_MACOS
        const QString dir=destination();
        status->setText("Getting Wikipedia revision…");
        searchButton->setText("Stop");
        pending=get(network,api({{"pageids",QString::number(pageId)},{"prop","info"}}),this,1024*1024,
            [this,id,pageId,dir](QByteArray bytes,QString issue,QUrl){
                if(id!=revision)return;
                pending.clear();
                const auto object=jsonObject(bytes,issue);
                const auto pages=object.value("query").toObject().value("pages").toArray();
                const auto page=pages.isEmpty()?QJsonObject():pages.first().toObject();
                const auto title=page.value("title").toString();
                const auto rev=page.value("lastrevid").toInteger();
                if(!issue.isEmpty() || title.isEmpty() || rev<=0 || page.value("pageid").toInteger()!=pageId){
                    status->setText(issue.isEmpty()?"Wikipedia revision unavailable.":"PDF export: "+issue);
                    searchButton->setText("Search");controls();return;
                }
                const QUrl source("https://"+host+"/w/index.php?oldid="+QString::number(rev));
                status->setText("Rendering full Wikipedia page — "+title);
                QPointer<WikiArticles> panel(this);
                stopCapture=darkelf::rss::captureWikipedia(source,pageId,
                    [panel,id,dir,title,pageId](QByteArray bytes,QString error,bool direct){
                        if(!panel || panel->revision!=id)return;
                        panel->stopCapture={};
                        panel->searchButton->setText("Search");
                        if(direct || (bytes.isEmpty() && error.isEmpty()))error="No Wikipedia page returned.";
                        const auto path=darkelf::rss::savePdf(dir,title,bytes,error);
                        darkelf::actions::remember(panel->articleUrl(pageId),path);
                        panel->status->setText(path.isEmpty()?"PDF export: "+error:"Saved full-page PDF: "+path);
                        panel->controls();
                    });
                controls();
            },true);
        controls();
#else
        status->setText("Fetching article for text PDF…");searchButton->setText("Stop");
        pending=get(network,api({{"pageids",QString::number(pageId)},{"prop","extracts|info"},{"explaintext","1"}}),this,16*1024*1024,
            [this,id,pageId](QByteArray bytes,QString issue,QUrl){
                if(id!=revision)return;
                pending.clear();searchButton->setText("Search");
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
                else {darkelf::actions::remember(articleUrl(pageId),path);status->setText("Saved PDF: "+path);}
                controls();
            },true);controls();
#endif
    }
public:
    ~WikiArticles() override { if(stopCapture)stopCapture(); }
    WikiArticles(std::function<QString()> folder,QWidget *parent=nullptr):QWidget(parent),destination(std::move(folder)) {
        auto *layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(10);
        auto *line=new QHBoxLayout;query=new QLineEdit;query->setPlaceholderText("Search Wikipedia articles by title or topic");line->addWidget(query,1);
        searchButton=new QPushButton("Search");primary(searchButton);line->addWidget(searchButton);layout->addLayout(line);
        line=new QHBoxLayout;language=new darkelf::ComboBox;
        const QList<QPair<QString,QString>> languages{{"English","en"},{"Vietnamese","vi"},{"Spanish","es"},{"French","fr"},{"German","de"},{"Chinese","zh"},{"Japanese","ja"},{"Portuguese","pt"},{"Arabic","ar"},{"Russian","ru"}};
        for(const auto &l:languages)language->addItem(l.first,l.second);
        line->addWidget(language,1);
        nextButton=new QPushButton("Next page");nextButton->setEnabled(false);line->addWidget(nextButton);layout->addLayout(line);
        status=new QLabel("Search online, then save a text PDF for offline reading.");status->setTextFormat(Qt::PlainText);status->setWordWrap(true);layout->addWidget(status);
        rows=resultsTable({"Article","Words","Updated","Format"});layout->addWidget(rows,1);
        auto *footer=new QHBoxLayout;auto *copy=new QPushButton("Copy source");footer->addWidget(copy);footer->addStretch();
        saveButton=new QPushButton("Save selected PDF");primary(saveButton);saveButton->setEnabled(false);footer->addWidget(saveButton);layout->addLayout(footer);
#ifdef Q_OS_MACOS
        status->setText("Search online, then save the full webpage for offline reading.");
        saveButton->setText("Save full-page PDF");
#endif
        connect(searchButton,&QPushButton::clicked,this,[this]{run();});connect(query,&QLineEdit::returnPressed,this,[this]{if(busy())cancel();run();});
        connect(language,&QComboBox::currentIndexChanged,this,[this](int){cancel();continuation.clear();rows->setRowCount(0);if(!query->text().trimmed().isEmpty())run();else controls();});
        connect(nextButton,&QPushButton::clicked,this,[this]{run(true);});connect(saveButton,&QPushButton::clicked,this,[this]{save();});
        connect(rows,&QTableWidget::itemSelectionChanged,this,[this]{controls();});
        darkelf::actions::bindRows(rows,[this,copy](darkelf::actions::Menu &m,int row){
            controls();
            m.button(saveButton);m.button(copy);
            const auto key=articleUrl(rows->item(row,0)->data(Qt::UserRole).toLongLong());
            darkelf::actions::fileActions(m,rows,darkelf::actions::files.value(key),[this]{status->setText("PDF moved to Trash.");});
            darkelf::actions::hideResult(m,rows,row);
        });
        connect(rows,&QTableWidget::cellDoubleClicked,this,[this](int,int){save();});
        connect(copy,&QPushButton::clicked,this,[this]{if(auto *item=rows->item(rows->currentRow(),0))QApplication::clipboard()->setText(articleUrl(item->data(Qt::UserRole).toLongLong()));});
    }
};
} // namespace darkelf::searchui
