// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "download_menu.hpp"
#include <QtWidgets>
#include "combo_popup.hpp"
#include <zim/archive.h>
#include <zim/item.h>
#include <zim/search.h>
#include <zim/suggestion.h>
#include <memory>

namespace darkelf::offline {
inline bool isZim(const QString &path){
    const auto suffix=QFileInfo(path).suffix().toLower();
    return suffix=="zim" || suffix=="zimaa";
}
inline bool available(const QString &path){
    const QFileInfo file(path);
    return isZim(path) && file.isFile() && file.isReadable() && file.size()>0;
}
inline QString recordKey(const QString &name){
    return "OfflineZim/"+QString::fromLatin1(name.toUtf8().toHex());
}
inline void remember(const QString &name,const QString &path){
    QSettings().setValue(recordKey(name),QFileInfo(path).absoluteFilePath());
}
inline QString findLocal(const QString &folder,const QString &name){
    if(!isZim(name) || QFileInfo(name).fileName()!=name || name.contains('\\'))return {};
    const auto saved=QSettings().value(recordKey(name)).toString();
    if(available(saved))return saved;
    const auto path=QDir(folder).absoluteFilePath(name);
    return available(path)?path:QString();
}

// QTextBrowser doesn't support Wikipedia's responsive grid styles. Reflow
// nested portal tables into reading order, retaining links and inline images.
inline QString readingLayout(QString html){
    static const QRegularExpression style(R"re(<style\b[^>]*>.*?</style\s*>)re",
        QRegularExpression::CaseInsensitiveOption|QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression tag(R"re(<(/?)([a-zA-Z][a-zA-Z0-9:-]*)\b(?:[^<>"']+|"[^"]*"|'[^']*')*+>)re");
    static const QRegularExpression appearance(R"re(\s+(style|width|height|bgcolor|color|background|cellspacing|cellpadding|align)\s*=\s*(?:"[^"]*"|'[^']*'|[^\s>]+))re",
        QRegularExpression::CaseInsensitiveOption);
    html.remove(style);
    QString output;
    output.reserve(html.size());
    qsizetype pos=0;
    auto matches=tag.globalMatch(html);
    while(matches.hasNext()){
        const auto m=matches.next();
        output+=QStringView(html).mid(pos,m.capturedStart()-pos);
        pos=m.capturedEnd();
        const auto name=m.captured(2).toLower();
        if(name=="table" || name=="tr" || name=="td" || name=="th" || name=="caption")
            output+=m.captured(1).isEmpty()?"<div>":"</div>";
        else if(name!="tbody" && name!="thead" && name!="tfoot" && name!="colgroup" &&
                name!="col" && name!="base" && name!="link"){
            auto token=m.captured();
            output+=token.remove(appearance);
        }
    }
    output+=QStringView(html).mid(pos);
    return output;
}

using Archive = std::shared_ptr<zim::Archive>;
struct Hit { QString title, path; };
struct Result {
    Archive archive;
    QList<Hit> hits;
    QString home, error;
    bool indexed=false;
};

inline Result openArchive(const QString &file) {
    Result result;
    try {
        result.archive=std::make_shared<zim::Archive>(file.toStdString());
        result.indexed=result.archive->hasFulltextIndex();
        try {
            result.home=QString::fromStdString(result.archive->getMainEntry().getItem(true).getPath());
        } catch(const std::exception &) {} // Some collections have no front page.
    } catch(const std::exception &e) {
        result.error=QString::fromUtf8(e.what());
    }
    return result;
}

inline Result search(Archive archive, QString term, bool full) {
    Result result;
    try {
        const auto query=term.trimmed().toStdString();
        if(query.empty())return result;
        if(full && archive->hasFulltextIndex()){
            zim::Searcher engine(*archive);
            auto search=engine.search(zim::Query(query));
            auto hits=search.getResults(0,100);
            for(auto it=hits.begin();it!=hits.end();++it)
                result.hits.append(Hit{QString::fromStdString(it.getTitle()),QString::fromStdString(it.getPath())});
        } else {
            zim::SuggestionSearcher engine(*archive);
            auto search=engine.suggest(query);
            auto hits=search.getResults(0,100);
            for(auto it=hits.begin();it!=hits.end();++it)
                result.hits.append(Hit{QString::fromStdString(it->getTitle()),QString::fromStdString(it->getPath())});
        }
    } catch(const std::exception &e) {result.error=QString::fromUtf8(e.what());}
    return result;
}

inline QUrl address(const QString &path){
    QUrl url("zim://archive/");
    url.setPath("/"+path,QUrl::DecodedMode);
    return url;
}
inline bool internal(const QUrl &url){
    return url.isValid() && url.scheme()=="zim" && url.authority()=="archive";
}

// Only serve archive resources. Never fall back to Qt's filesystem loader.
class Page final : public QTextBrowser {
    Archive archive;
    qsizetype imageBudget=0;
    QLabel *status;
public:
    Page(Archive book,QLabel *label):archive(std::move(book)),status(label){
        document()->setDocumentMargin(20);
        document()->setDefaultStyleSheet("body{font-size:16px;} a{color:#9975dc;} p{margin-bottom:12px;}");
        setLineWrapMode(QTextEdit::WidgetWidth);
        setOpenLinks(false);
        setOpenExternalLinks(false);
        setSearchPaths({});
        connect(this,&QTextBrowser::anchorClicked,this,[this](QUrl link){
            navigate(source().resolved(link));
        });
    }
    void navigate(QUrl url){
        if(!internal(url)){status->setText("External link blocked in offline mode.");return;}
        try {
            const auto item=archive->getEntryByPath(url.path(QUrl::FullyDecoded).mid(1).toStdString()).getItem(true);
            auto target=address(QString::fromStdString(item.getPath()));
            target.setFragment(url.fragment());
            status->setText(QString::fromStdString(item.getTitle()));
            setSource(target,QTextDocument::HtmlResource);
        } catch(const std::exception &){status->setText("Page unavailable in this archive.");}
    }
    QVariant loadResource(int type,const QUrl &name) override {
        const bool html=type==QTextDocument::HtmlResource;
        if(html)imageBudget=48*1024*1024;
        if(internal(name) && (html || type==QTextDocument::ImageResource)){
            try {
                auto item=archive->getEntryByPath(name.path(QUrl::FullyDecoded).mid(1).toStdString()).getItem(true);
                auto mime=QString::fromStdString(item.getMimetype()).section(';',0,0).trimmed().toLower();
                if(html && (mime=="text/html" || mime=="application/xhtml+xml" || mime=="text/plain")
                   && item.getSize()<=12*1024*1024){
                    auto data=item.getData();
                    auto body=QString::fromUtf8(data.data(),qsizetype(data.size()));
                    return mime=="text/plain" ? "<pre>"+body.toHtmlEscaped()+"</pre>" : readingLayout(body);
                }
                if(!html && (mime=="image/jpeg" || mime=="image/png" || mime=="image/webp" || mime=="image/gif")
                    && item.getSize()<=8*1024*1024 && imageBudget>0){
                    auto data=item.getData();
                    QByteArray bytes(data.data(),qsizetype(data.size()));
                    QBuffer buffer(&bytes);
                    buffer.open(QIODevice::ReadOnly);
                    QImageReader reader(&buffer,mime.mid(6).toLatin1());
                    reader.setAutoDetectImageFormat(false);
                    const auto size=reader.size();
                    const qint64 pixels=qint64(size.width())*size.height();
                    if(!size.isEmpty() && pixels<=imageBudget/8){
                        imageBudget-=pixels*8;
                        return reader.read();
                    }
                }
            } catch(const std::exception &) {}
        }
        if(html)return QStringLiteral("<p>This entry is unavailable, unsupported or exceeds 12 MiB.</p>");
        return QByteArray("");
    }
};

inline darkelf::ComboBox *searchMode(bool indexed){
    auto *mode=new darkelf::ComboBox;
    mode->setAccessibleName("Offline search mode");
    mode->addItem("Titles");
    if(indexed)mode->addItem("Full text");
    else mode->setToolTip("This archive has no full-text index.");
    mode->setMinimumWidth(qMax(128,mode->fontMetrics().horizontalAdvance("Full text")+56));
    mode->setEnabled(indexed);
    return mode;
}

inline void showReader(QWidget *owner,const QString &file){
    if(!available(file)){
        QMessageBox::information(owner,"Offline reader","The downloaded archive is no longer available.");return;
    }
    auto *dialog=new QDialog(owner,Qt::Window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Offline reader — "+QFileInfo(file).fileName());
    dialog->resize(1080,720);
    auto *layout=new QVBoxLayout(dialog);
    auto *status=new QLabel("Opening archive…");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    dialog->show();
    // Worker results are handed back on the GUI thread. Closing the dialog
    // disconnects its callback without destroying a running thread.
    auto run=[dialog](auto work, auto done){
        auto result=std::make_shared<Result>();
        auto *worker=QThread::create([work,result]{*result=work();});
        QObject::connect(worker,&QThread::finished,dialog,[result,done]{done(*result);});
        QObject::connect(worker,&QThread::finished,worker,&QObject::deleteLater);
        worker->start();
    };
    run([file]{return openArchive(file);},[=](const Result &result){
        if(!result.error.isEmpty() || !result.archive){
            status->setText("Unable to open ZIM. Check that the download is complete. "+result.error);return;
        }
        const auto archive=result.archive;
        auto *tools=new QHBoxLayout;
        layout->insertLayout(0,tools);
        auto *back=new QPushButton("Back");
        auto *forward=new QPushButton("Forward");
        auto *edit=new QLineEdit;
        edit->setMaxLength(256);
        edit->setPlaceholderText("Search this archive offline");
        auto *mode=searchMode(result.indexed);
        auto *go=new QPushButton("Search");
        go->setObjectName("primary");
        for(auto *b:{back,forward,go})b->setAutoDefault(false);
        tools->addWidget(back);tools->addWidget(forward);tools->addWidget(edit,1);
        tools->addWidget(mode);tools->addWidget(go);
        auto *split=new QSplitter;
        auto *list=new QListWidget;
        auto *page=new Page(archive,status);
        split->addWidget(list);split->addWidget(page);split->setSizes({280,760});list->hide();
        layout->addWidget(split,1);
        back->setEnabled(false);forward->setEnabled(false);
        QObject::connect(back,&QPushButton::clicked,page,&QTextBrowser::backward);
        QObject::connect(forward,&QPushButton::clicked,page,&QTextBrowser::forward);
        QObject::connect(page,&QTextBrowser::backwardAvailable,back,&QPushButton::setEnabled);
        QObject::connect(page,&QTextBrowser::forwardAvailable,forward,&QPushButton::setEnabled);
        QObject::connect(page,&QTextBrowser::sourceChanged,status,[status](QUrl url){
            status->setText(url.path(QUrl::FullyDecoded).mid(1));
        });
        QObject::connect(list,&QListWidget::currentItemChanged,page,[page](QListWidgetItem *item){
            if(item)page->navigate(address(item->data(Qt::UserRole).toString()));
        });
        QObject::connect(edit,&QLineEdit::returnPressed,go,&QPushButton::click);
        QObject::connect(go,&QPushButton::clicked,dialog,[=]{
            const auto term=edit->text().trimmed();
            if(term.isEmpty()){status->setText("Enter a search term.");return;}
            const bool full=mode->currentIndex()==1;
            list->clear();go->setEnabled(false);edit->setEnabled(false);mode->setEnabled(false);
            status->setText("Searching offline…");
            run([archive,term,full]{return search(archive,term,full);},[=](const Result &r){
                go->setEnabled(true);edit->setEnabled(true);mode->setEnabled(mode->count()>1);edit->setFocus();
                if(!r.error.isEmpty()){status->setText("Search failed. "+r.error);return;}
                list->setVisible(!r.hits.isEmpty());
                for(const auto &hit:r.hits){
                    auto *item=new QListWidgetItem(hit.title,list);
                    item->setData(Qt::UserRole,hit.path);item->setToolTip(hit.title);
                }
                status->setText(r.hits.isEmpty()?"No matches in this archive.":
                    QString("Showing %1 results (up to 100). Select an article.").arg(r.hits.size()));
            });
        });
        if(result.home.isEmpty())status->setText("Archive ready. Search for a title.");
        else page->navigate(address(result.home));
        edit->setFocus();
    });
}
inline void showDownloads(QWidget *owner,const QString &folder){
    QStringList files;
    const auto entries=QDir(folder).entryInfoList({"*.zim","*.zimaa"},QDir::Files|QDir::Readable,QDir::Time);
    for(const auto &file:entries)if(available(file.absoluteFilePath()))files.append(file.absoluteFilePath());
    QSettings saved;
    saved.beginGroup("OfflineZim");
    for(const auto &key:saved.childKeys()){
        const auto path=saved.value(key).toString();
        if(available(path) && !files.contains(path))files.append(path);
    }
    if(files.isEmpty()){
        QMessageBox::information(owner,"Downloaded ZIMs","No archives found. Download a ZIM from ZIM Archives first.");
        return;
    }
    if(files.size()==1){showReader(owner,files.first());return;}
    auto *dialog=new QDialog(owner);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Downloaded ZIMs");
    dialog->resize(660,400);
    auto *layout=new QVBoxLayout(dialog);
    auto *list=new QListWidget;
    layout->addWidget(list);
    for(const auto &file:files){
        auto *entry=new QListWidgetItem(QFileInfo(file).fileName(),list);
        entry->setData(Qt::UserRole,file);entry->setToolTip(file);
    }
    list->setCurrentRow(0);
    auto *open=new QPushButton("Open in reader");
    open->setObjectName("primary");layout->addWidget(open);
    darkelf::actions::bindRows(list,[list,open,dialog](darkelf::actions::Menu &menu,int row){
        const auto path=list->item(row)->data(Qt::UserRole).toString();
        const QPersistentModelIndex index(list->model()->index(row,0));
        menu.button(open);
        darkelf::actions::fileActions(menu,list,{path,darkelf::actions::snapshot(path)},[list,index,dialog]{
            if(index.isValid())delete list->takeItem(index.row());
            if(!list->count())dialog->close();
        });
    });
    QObject::connect(list,&QListWidget::itemDoubleClicked,open,&QPushButton::click);
    QObject::connect(open,&QPushButton::clicked,dialog,[=]{
        if(!list->currentItem())return;
        const auto path=list->currentItem()->data(Qt::UserRole).toString();
        dialog->close();showReader(owner,path);
    });
    dialog->show();
}
}
