// SPDX-License-Identifier: LGPL-3.0-only
#include "catalog.hpp"
#include "direct_history.hpp"
#ifdef DARKELF_ZIM_READER
#include "zim_reader.hpp"
#endif
#include "search_panels.hpp"
#include "media_catalog.hpp"
#include "rss_catalog.hpp"
#include "rss_pdf.hpp"
#ifdef Q_OS_MACOS
#include "rss_webpage.hpp"
#endif
#include "rss_directory.hpp"
#include "pdf_catalog.hpp"
#include "nav_icons.hpp"
#include "accent_theme.hpp"
#include "panel_widgets.hpp"
#include "eta.hpp"
#include "osint_panel.hpp"
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QtWidgets>
#include "combo_popup.hpp"
#include <QIcon>
#include <QPainter>
#include <QHelpEvent>
#include <QtNetwork>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDesktopServices>
#include <QUrlQuery>
#include <QProcess>
#include <QLockFile>
#include <QUuid>
#include <libtorrent/session.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/add_torrent_params.hpp>
#include <QThread>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/load_torrent.hpp>
#include <libtorrent/create_torrent.hpp>
#include <libtorrent/bencode.hpp>
#include <libtorrent/version.hpp>
#include <iterator>
#include <libtorrent/magnet_uri.hpp>
#include <libtorrent/torrent_status.hpp>
#include <libtorrent/torrent_flags.hpp>
#include <memory>
#include <vector>
#include <algorithm>
#include <functional>
#include <QXmlStreamReader>
#include <QDirIterator>
#include <QPointer>
#ifdef Q_OS_MACOS
void darkelfWindowChrome(QWidget *window,const QColor &chrome);
extern "C" int darkelfBtAppMenu_install(void (*callback)(int)) noexcept;
extern "C" int darkelfBtAppMenu_accent(const char *hex) noexcept;
extern "C" void darkelfBtAppMenu_uninstall() noexcept;
#endif

namespace lt = libtorrent;
struct Transfer { lt::torrent_handle handle; QString source, folder; bool paused=false; };
struct Provider { QString name, endpoint, kind; };
static const QList<Provider> catalogs{
    {"Kiwix — Wikipedia ZIM","https://lb.download.kiwix.org/zim/wikipedia/","zim"},
    {"Debian — ARM64","https://cdimage.debian.org/debian-cd/current/arm64/bt-cd/","torrent"},
    {"Debian — AMD64","https://cdimage.debian.org/debian-cd/current/amd64/bt-cd/","torrent"},
    {"Debian — ARMHF","https://cdimage.debian.org/debian-cd/current/armhf/bt-cd/","torrent"},
    {"Debian — PPC64EL","https://cdimage.debian.org/debian-cd/current/ppc64el/bt-cd/","torrent"},
    {"Debian — RISCV64","https://cdimage.debian.org/debian-cd/current/riscv64/bt-cd/","torrent"},
    {"Debian — S390X","https://cdimage.debian.org/debian-cd/current/s390x/bt-cd/","torrent"},
    {"Ubuntu 24.04 LTS","https://releases.ubuntu.com/24.04/","torrent"},
    {"Internet Archive (PD / CC0)","https://archive.org/advancedsearch.php","archive"}
};
static lt::settings_pack engineSettings(bool strict, bool localDiscovery) {
    lt::settings_pack p;
    p.set_str(lt::settings_pack::user_agent,"Darkelf BitTorrent/0.1.9");
    p.set_bool(lt::settings_pack::enable_upnp,false);
    p.set_bool(lt::settings_pack::enable_natpmp,false);
    p.set_bool(lt::settings_pack::enable_lsd,localDiscovery);
    p.set_int(lt::settings_pack::in_enc_policy,strict?lt::settings_pack::pe_forced:lt::settings_pack::pe_enabled);
    p.set_int(lt::settings_pack::out_enc_policy,strict?lt::settings_pack::pe_forced:lt::settings_pack::pe_enabled);
    p.set_int(lt::settings_pack::allowed_enc_level,strict?lt::settings_pack::pe_rc4:lt::settings_pack::pe_both);
    p.set_bool(lt::settings_pack::prefer_rc4,false);
    return p;
}
static QString fmt(qint64 n) {
    if(n<0) return "—";
    return QLocale().formattedDataSize(n,1,QLocale::DataSizeTraditionalFormat);
}
static QString etaText(qint64 total,qint64 done,qint64 rate) {
    const auto eta=darkelf::etaSeconds(total,done,rate);
    if(!eta)return "—";
    const auto n=*eta;
    if(n==0)return "Done";
    if(n>=86400)return QString::number(n/86400)+"d "+QString::number(n/3600%24)+"h";
    if(n>=3600)return QString::number(n/3600)+"h "+QString::number(n/60%60)+"m";
    if(n>=60)return QString::number(n/60)+"m "+QString::number(n%60)+"s";
    return QString::number(n)+"s";
}
static bool https(const QUrl &u) {
    return u.isValid() && u.scheme()=="https" && !u.host().isEmpty() && u.userInfo().isEmpty();
}
static QNetworkRequest request(const QUrl &url) {
    QNetworkRequest r(url);
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setHeader(QNetworkRequest::UserAgentHeader,"Darkelf BitTorrent/0.1.9");
    r.setTransferTimeout(45000);
    return r;
}
static QLabel *heading(const QString &t) { auto *l=new QLabel(t); l->setObjectName("heading"); return l; }
// Shared presentation for search, catalogue and download tables.
class DarkelfDownloadRowDelegate final : public QStyledItemDelegate {
public:
    enum { DownloadPercentRole = Qt::UserRole + 927 };
    explicit DarkelfDownloadRowDelegate(QObject *parent) : QStyledItemDelegate(parent) {}
    bool helpEvent(QHelpEvent *event,QAbstractItemView *view,
                   const QStyleOptionViewItem &option,const QModelIndex &index) override {
        if(event && view && index.isValid() && event->type()==QEvent::ToolTip &&
           index.data(Qt::ToolTipRole).toString().isEmpty()) {
            const QString text=index.data(Qt::DisplayRole).toString();
            if(!text.isEmpty() && option.fontMetrics.horizontalAdvance(text)>option.rect.width()-12) {
                QToolTip::showText(event->globalPos(),QString("<qt>")+text.toHtmlEscaped()+"</qt>",view);
                return true;
            }
        }
        return QStyledItemDelegate::helpEvent(event,view,option,index);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt,index);
        const auto heading=index.model()->headerData(index.column(),Qt::Horizontal).toString();
        const bool progress=heading=="Progress";
        bool ok=false;
        double percent=0;
        if(progress) {
            const QVariant amount=index.data(DownloadPercentRole);
            if(amount.isValid()) percent=amount.toDouble(&ok);
            else if(opt.text.endsWith('%')) percent=opt.text.chopped(1).trimmed().toDouble(&ok);
        }
        p->save();
        p->setClipRect(opt.rect);
        if(progress && ok) {
            const QString label=opt.text;
            opt.text.clear();
            auto *style=opt.widget?opt.widget->style():QApplication::style();
            style->drawControl(QStyle::CE_ItemViewItem,&opt,p,opt.widget);
            const QRect track=opt.rect.adjusted(5,5,-5,-5);
            if(track.width()>0 && track.height()>0) {
                p->setRenderHint(QPainter::Antialiasing,true);
                p->setPen(Qt::NoPen);
                p->setBrush(QColor("#302637"));
                p->drawRoundedRect(track,4,4);
                const int width=qRound(track.width()*qBound(0.0,percent,100.0)/100.0);
                if(width>0) {
                    p->setBrush(QColor("#70438f"));
                    p->drawRoundedRect(QRect(track.left(),track.top(),width,track.height()),4,4);
                }
                p->setFont(opt.font);
                p->setPen(QColor("#ffffff"));
                p->drawText(track.adjusted(3,0,-3,0),Qt::AlignCenter,
                    opt.fontMetrics.elidedText(label,Qt::ElideMiddle,qMax(0,track.width()-6)));
            }
        } else {
            QStyledItemDelegate::paint(p,opt,index);
        }
        p->restore();
    }
};

// Fit the visible viewport without losing the minimum readable column widths.
static std::vector<int> darkelfTableWidths(const std::vector<int> &minimum,
                                           const std::vector<int> &preferred,
                                           int available) {
    auto widths=minimum;
    int minTotal=0, preferredTotal=0;
    for(size_t i=0;i<widths.size();++i) {
        minTotal+=minimum[i];
        preferredTotal+=preferred[i];
    }
    if(available<=minTotal || widths.empty()) return widths;
    const bool expand=available>=preferredTotal;
    const int extra=expand?available-preferredTotal:available-minTotal;
    const int weightTotal=expand?preferredTotal:preferredTotal-minTotal;
    int previous=0;
    long long cumulative=0;
    for(size_t i=0;i<widths.size();++i) {
        cumulative+=expand?preferred[i]:preferred[i]-minimum[i];
        const int assigned=weightTotal>0
            ?int((static_cast<long long>(extra)*cumulative)/weightTotal):0;
        widths[i]=(expand?preferred[i]:minimum[i])+assigned-previous;
        previous=assigned;
    }
    return widths;
}
class DarkelfFullWidthTable final : public QObject {
    QTableWidget *table_;
    std::vector<int> preferred_, minimum_;
    int lastWidth_=-1;
    bool queued_=false, fitting_=false;
    void schedule() {
        if(queued_ || fitting_) return;
        queued_=true;
        QTimer::singleShot(0,this,[this]{queued_=false;fit();});
    }
    void fit() {
        if(!table_->isVisible()) return;
        auto *header=table_->horizontalHeader();
        const int available=table_->viewport()->width();
        if(available<=0 || available==lastWidth_ || header->count()==0) return;
        fitting_=true;
        lastWidth_=available;
        if(preferred_.size()!=static_cast<size_t>(header->count())) {
            preferred_.clear();
            minimum_.clear();
            const QFontMetrics metrics(header->font());
            for(int c=0;c<header->count();++c) {
                const auto name=table_->model()->headerData(c,Qt::Horizontal).toString();
                int floor=64;
                if(c==0 || name=="Name" || name=="File" || name=="Title" || name=="Feed") floor=160;
                else if(name=="Location" || name=="Destination" || name=="Source") floor=120;
                else if(name=="Progress") floor=90;
                else if(name=="Status") floor=94;
                else if(name=="Size" || name=="Down" || name=="Up" || name=="Speed") floor=76;
                else if(name=="Peers" || name=="ETA") floor=52;
                floor=qMax(floor,metrics.horizontalAdvance(name)+24);
                floor=qMax(floor,header->minimumSectionSize());
                minimum_.push_back(floor);
                preferred_.push_back(qMax(floor,header->sectionSize(c)));
            }
        }
        const auto widths=darkelfTableWidths(minimum_,preferred_,available);
        header->setStretchLastSection(false);
        for(int c=0;c<header->count();++c)
            header->resizeSection(c,widths[static_cast<size_t>(c)]);
        // The final column takes up any remaining pixels after manual resizing.
        header->setStretchLastSection(true);
        fitting_=false;
        if(table_->viewport()->width()!=available) schedule();
    }
protected:
    bool eventFilter(QObject *obj,QEvent *event) override {
        if((obj==table_ || obj==table_->viewport()) &&
           (event->type()==QEvent::Resize || event->type()==QEvent::Show)) schedule();
        return QObject::eventFilter(obj,event);
    }
public:
    explicit DarkelfFullWidthTable(QTableWidget *table)
        :QObject(table),table_(table) {
        table_->installEventFilter(this);
        table_->viewport()->installEventFilter(this);
        schedule();
    }
};

static QTableWidget *table(const QStringList &columns) {
    auto *t=new QTableWidget(0,columns.size());
    t->setHorizontalHeaderLabels(columns);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setAlternatingRowColors(true);
    t->verticalHeader()->hide();
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    // Compact single-line rows; Qt paints the table grid.
    t->setItemDelegate(new DarkelfDownloadRowDelegate(t));
    t->setWordWrap(false);
    t->setTextElideMode(Qt::ElideMiddle);
    t->setShowGrid(true);
    t->setGridStyle(Qt::SolidLine);
    t->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    t->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    t->verticalHeader()->setDefaultSectionSize(qMax(30,t->fontMetrics().height()+12));
    auto *header=t->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setMinimumSectionSize(48);
    header->setStretchLastSection(false);
    const bool direct=columns.contains("Destination");
    for(int c=0;c<columns.size();++c) {
        const QString name=columns.at(c);
        int width=c==0?270:126;
        if(name=="Name" || name=="File" || name=="Title") width=280;
        else if(name=="Status") width=120;
        else if(name=="Progress") width=direct?190:104;
        else if(name=="Size") width=88;
        else if(name=="Down" || name=="Up" || name=="Speed") width=100;
        else if(name=="Peers") width=58;
        else if(name=="ETA") width=75;
        else if(name=="Location" || name=="Destination") width=240;
        else if(name=="Source") width=280;
        else if(name=="Format") width=105;
        header->resizeSection(c,width);
    }
    // Balance the columns when the viewport first appears or changes size.
    new DarkelfFullWidthTable(t);
    t->setMouseTracking(true);
    return t;
}
static void put(QTableWidget *t,int row,int column,const QString &value) {
    auto *item=t->item(row,column);
    if(!item){ item=new QTableWidgetItem; t->setItem(row,column,item); }
    item->setText(value); item->setToolTip(value);
}
// Keep page IDs stable when regrouping the sidebar.
class Sidebar final : public QListWidget {
    enum { PageRole = Qt::UserRole+1 };
    class Delegate final : public QStyledItemDelegate {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        QSize sizeHint(const QStyleOptionViewItem &opt,const QModelIndex &idx) const override {
            const bool page=idx.data(PageRole).isValid();
            return {0,page?qMax(36,opt.fontMetrics.height()+12):qMax(30,opt.fontMetrics.height()+8)};
        }
        void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &idx) const override {
            if(idx.data(PageRole).isValid()){
                QStyledItemDelegate::paint(p,opt,idx);
                return;
            }
            p->save();
            auto font=opt.font;
            font.setPixelSize(11);
            font.setWeight(QFont::DemiBold);
            font.setLetterSpacing(QFont::AbsoluteSpacing,1.1);
            p->setFont(font);
            p->setPen(QColor("#ada5c2"));
            p->drawText(opt.rect.adjusted(12,4,-4,0),Qt::AlignLeft|Qt::AlignVCenter,idx.data().toString());
            p->restore();
        }
    };
    QHash<int,QListWidgetItem*> byPage;
public:
    explicit Sidebar(const QString &accentId) {
        setObjectName("navigation");
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setIconSize(QSize(20,20));
        setTextElideMode(Qt::ElideRight);
        setMouseTracking(true);
        viewport()->setMouseTracking(true);
        setItemDelegate(new Delegate(this));
        setStyleSheet("QListWidget#navigation::item {padding:4px 10px;margin:1px 0;}");
        using NI=darkelf::NavIcon;
        auto section=[this](const QString &title){
            auto *heading=new QListWidgetItem(title,this);
            heading->setFlags(Qt::NoItemFlags);
        };
        auto link=[this](int page,const QString &title,NI icon){
            auto *entry=new QListWidgetItem(title,this);
            entry->setData(PageRole,page);
            entry->setData(Qt::UserRole,static_cast<int>(icon));
            entry->setToolTip(title);
            byPage.insert(page,entry);
        };
        section("DOWNLOADS");
        link(0,"Transfers",NI::Transfer);
        link(4,"Direct Downloads",NI::Download);
        section("TORRENTS");
        link(1,"Torrent Search",NI::Search);
        link(12,"Create Torrent",NI::Create);
        link(5,"Search Providers",NI::Providers);
        link(3,"Linux Distributions",NI::Disc);
        section("LIBRARY & RESEARCH");
        link(2,"Offline Wikipedia",NI::Globe);
        link(8,"RSS Feeds",NI::Rss);
        link(9,"Books and Comics",NI::Books);
        link(10,"PDF Documents",NI::Pdf);
        link(11,"Video and YouTube",NI::Video);
        link(13,"OSINT Research",NI::Osint);
        section("APPLICATION");
        link(6,"Settings",NI::Settings);
        link(7,"Execution Log",NI::Log);
        link(14,"About",NI::Info);
        updateIcons(accentId);
    }
    void updateIcons(const QString &id){
        for(auto *entry:byPage)
            entry->setIcon(darkelf::navIcon(static_cast<darkelf::NavIcon>(entry->data(Qt::UserRole).toInt()),
                darkelf::accentInk(id),darkelf::accentTint(QColor("#100d15"),id)));
    }
    void selectPage(int page){
        if(auto *entry=byPage.value(page))setCurrentItem(entry);
    }
    int pageAt(int row) const {
        auto *entry=item(row);
        return entry && entry->data(PageRole).isValid()?entry->data(PageRole).toInt():-1;
    }
};

class Window final : public QMainWindow {
    QSettings settings;
    QString storage, folder, python;
    QStringList plugins, disabledPlugins, rssFeeds;
    QHash<QString,qint64> cooldown;
    QHash<QString,QString> providerIssue;
    QCheckBox *includeRss=nullptr;
    QTableWidget *rssList=nullptr,*rssDirectory=nullptr,*rssArticles=nullptr;
    QLineEdit *rssFilter=nullptr,*rssQuery=nullptr;
    QComboBox *rssCategory=nullptr,*rssScope=nullptr;
    QLabel *rssDirectoryStatus=nullptr,*rssSavedStatus=nullptr,*rssStatus=nullptr;
    QPushButton *rssReadButton=nullptr,*rssSavePreview=nullptr;
    QTextEdit *rssArticlePreview=nullptr;
    QList<QPair<QString,QString>> rssPending;
    int rssInFlight=0;
    QTabWidget *rssTabs=nullptr;
    QString previewFeed;
    bool rssMode=false;
    QSet<QString> pendingDownloads;
    lt::session engine{engineSettings(settings.value("strictPeerEncryption",false).toBool(), settings.value("localPeerDiscovery",false).toBool())};
    std::vector<Transfer> transfers;
    QNetworkAccessManager network{this};
    QStackedWidget *pages=nullptr;
    Sidebar *nav=nullptr;
    QScrollArea *appearanceScroll=nullptr;

    QTableWidget *queue=nullptr,*results=nullptr,*providers=nullptr,*jobs=nullptr;
    QLineEdit *term=nullptr,*directUrl=nullptr;
    QComboBox *scope=nullptr,*category=nullptr;
    QLabel *searchStatus=nullptr,*directStatus=nullptr,*providerStatus=nullptr,*searchHeading=nullptr;
    QTextEdit *logView=nullptr;
    QPushButton *searchButton=nullptr;
    QHash<QNetworkReply*,QByteArray> catalogueBodies;
    QList<QProcess*> processes;
    QList<QThread*> creators;
    int active=0, failures=0, skipped=0;
    quint64 generation=0;
    QSet<QString> seen;
    bool loading=false;
    void appendLogMessage(const QString &s) {
        if(logView && settings.value("sessionLogging",true).toBool()) logView->append(QDateTime::currentDateTime().toString("hh:mm:ss  ")+s.toHtmlEscaped());
        statusBar()->showMessage(s,8000);
    }
    QWidget *page(const QString &title,QVBoxLayout **out) {
        auto *w=new QWidget; w->setObjectName("workspace"); auto *v=new QVBoxLayout(w);
        v->setContentsMargins(24,20,24,20); v->setSpacing(12);
        v->addWidget(heading(title)); *out=v; pages->addWidget(w); return w;
    }
    QPushButton *button(const QString &t,QHBoxLayout *row,const std::function<void()> &fn,bool primary=false) {
        auto *b=new QPushButton(t); if(primary)b->setObjectName("primary");
        connect(b,&QPushButton::clicked,this,fn); row->addWidget(b); return b;
    }
    QString uniqueMetadata() const { return storage+"/metadata/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".torrent"; }
    void saveQueue() {
        if(loading)return;
        QJsonArray a;
        for(const auto &x:transfers) a.append(QJsonObject{{"source",x.source},{"folder",x.folder},{"paused",x.paused}});
        settings.setValue("transfers",QJsonDocument(a).toJson(QJsonDocument::Compact)); settings.sync();
    }
    bool addSource(const QString &source,const QString &location,bool paused=false) {
        lt::error_code ec; lt::add_torrent_params p;
        try {
            if(source.startsWith("magnet:",Qt::CaseInsensitive)) p=lt::parse_magnet_uri(source.toStdString(),ec);
            else p=lt::load_torrent_file(source.toStdString());
            if(ec){appendLogMessage("Cannot read torrent: "+QString::fromStdString(ec.message()));return false;}
            p.save_path=location.toStdString();
            p.flags &= ~lt::torrent_flags::auto_managed;
            if(paused)p.flags |= lt::torrent_flags::paused; else p.flags &= ~lt::torrent_flags::paused;
            p.flags |= lt::torrent_flags::duplicate_is_error;
            auto h=engine.add_torrent(std::move(p),ec);
            if(ec || !h.is_valid()){appendLogMessage("Torrent not added: "+QString::fromStdString(ec.message()));return false;}
            transfers.push_back({h,source,location,paused}); saveQueue(); refresh();
            return true;
        } catch(const std::exception &e){appendLogMessage(QString::fromUtf8(e.what()));return false;}
    }
    bool addBytes(const QByteArray &torrentBytes) {
        if(torrentBytes.isEmpty()||torrentBytes.size()>16*1024*1024) {appendLogMessage("Invalid torrent metadata size.");return false;}
        auto path=uniqueMetadata(); QSaveFile f(path);
        if(!f.open(QIODevice::WriteOnly)||f.write(torrentBytes)!=torrentBytes.size()||!f.commit()){appendLogMessage("Unable to store torrent metadata.");return false;}
        if(!addSource(path,folder)){QFile::remove(path);return false;}
        pages->setCurrentIndex(0); nav->selectPage(0); return true;
    }
    void addFile() {
        const auto paths=QFileDialog::getOpenFileNames(this,"Add torrent files",folder,"Torrent files (*.torrent)");
        for(const auto &p:paths) {
            QFile f(p);
            if(f.size()>16*1024*1024 || !f.open(QIODevice::ReadOnly)){appendLogMessage("Cannot open "+p);continue;}
            addBytes(f.readAll());
        }
    }
    void createTorrent(QString source,QString tracker,QString dest) {
        source=source.trimmed(); tracker=tracker.trimmed(); dest=dest.trimmed();
        const QFileInfo info(source);
        if(!info.exists() || info.isSymLink() || info.fileName().isEmpty()){appendLogMessage("Select a normal file or folder.");return;}
        if(!tracker.isEmpty()){
            QUrl u(tracker,QUrl::StrictMode);
            if(!u.isValid()||u.host().isEmpty()||!(u.scheme()=="https"||u.scheme()=="http"||u.scheme()=="udp")){appendLogMessage("Invalid tracker URL.");return;}
        }
        if(dest.isEmpty())dest=QDir(folder).filePath(info.fileName()+".torrent");
        if(!QDir::isAbsolutePath(dest)){appendLogMessage("Enter an absolute output path.");return;}
        if(!dest.endsWith(".torrent",Qt::CaseInsensitive))dest+=".torrent";
        if(QFileInfo::exists(dest)){appendLogMessage("Metadata file already exists. Choose another destination.");return;}
        if(QFileInfo(dest).absoluteFilePath()==info.absoluteFilePath() || (info.isDir()&&QFileInfo(dest).absoluteFilePath().startsWith(info.absoluteFilePath()+"/"))){appendLogMessage("Save metadata outside the file or folder being shared.");return;}
        auto outcome=std::make_shared<QString>();
        auto *thread=QThread::create([source,info,tracker,dest,outcome]{
            try {
                auto accept=[](const std::string &p){QFileInfo f(QString::fromStdString(p));return !f.isSymLink()&&!f.fileName().startsWith(".");};
#if LIBTORRENT_VERSION_NUM >= 20100
                auto files=lt::list_files(source.toStdString(),accept);
                if(files.empty()){*outcome="No shareable files found.";return;}
                lt::create_torrent torrent(std::move(files));
#else
                lt::file_storage files;
                lt::add_files(files,source.toStdString(),accept);
                if(files.num_files()==0){*outcome="No shareable files found.";return;}
                lt::create_torrent torrent(files);
#endif
                torrent.set_creator("Darkelf BitTorrent");
                if(!tracker.isEmpty())torrent.add_tracker(tracker.toStdString());
                lt::error_code ec;
                lt::set_piece_hashes(torrent,info.absolutePath().toStdString(),ec);
                if(ec){*outcome=QString::fromStdString(ec.message());return;}
                std::vector<char> bytes;lt::bencode(std::back_inserter(bytes),torrent.generate());
                QSaveFile out(dest);
                if(!out.open(QIODevice::WriteOnly)||out.write(bytes.data(),qint64(bytes.size()))!=qint64(bytes.size())||!out.commit())
                    *outcome="Cannot save metadata: "+out.errorString();
            }catch(const std::exception &e){*outcome=QString::fromUtf8(e.what());}
        });
        thread->setParent(this);creators.append(thread);
        connect(thread,&QThread::finished,this,[this,thread,outcome,dest]{creators.removeAll(thread);appendLogMessage(outcome->isEmpty()?"Created torrent: "+dest:"Torrent creation failed: "+*outcome);thread->deleteLater();});
        appendLogMessage("Hashing selected content in background…");thread->start();
    }
    void addLink(const QString &input) {
        const QString s=input.trimmed();
        if(s.startsWith("magnet:",Qt::CaseInsensitive)){if(addSource(s,folder)){nav->selectPage(0);}return;}
        QUrl u(s,QUrl::StrictMode);
        if(!https(u)){appendLogMessage("Use a magnet or HTTPS torrent metadata URL.");return;}
        auto *r=network.get(request(u)); auto body=std::make_shared<QByteArray>();
        connect(r,&QNetworkReply::readyRead,this,[r,body]{
            *body+=r->readAll(); if(body->size()>16*1024*1024)r->abort();
        });
        connect(r,&QNetworkReply::finished,this,[this,r,body]{
            *body+=r->readAll();
            if(r->error()==QNetworkReply::NoError && https(r->url()))addBytes(*body);
            else appendLogMessage("Torrent URL failed: "+r->errorString());
            r->deleteLater();
        });
    }
    void refresh() {
        const int selected=queue->currentRow();
        queue->setRowCount(int(transfers.size()));
        for(int i=0;i<int(transfers.size());++i) {
            const auto &x=transfers[size_t(i)];
            if(!x.handle.is_valid())continue;
            try {
                auto s=x.handle.status();
                put(queue,i,0,QString::fromStdString(s.name));
                auto state=s.errc?QString::fromStdString(s.errc.message()):x.paused?"Paused":s.is_seeding?"Seeding":s.is_finished?"Complete":s.has_metadata?"Transferring":"Fetching metadata";
                put(queue,i,1,state);
                put(queue,i,2,QString::number(s.progress*100.0,'f',1)+"%");
                put(queue,i,3,fmt(s.total_wanted));
                put(queue,i,4,fmt(s.download_rate)+"/s");
                put(queue,i,5,fmt(s.upload_rate)+"/s");
                put(queue,i,6,QString::number(s.num_peers));
                put(queue,i,7,s.is_finished||s.is_seeding?"Done":x.paused||s.errc||!s.has_metadata?"—":etaText(s.total_wanted,s.total_wanted_done,s.download_payload_rate));
                put(queue,i,8,x.folder);
            }catch(const std::exception &e){put(queue,i,1,QString::fromUtf8(e.what()));}
        }
        if(selected>=0 && selected<queue->rowCount() && queue->currentRow()!=selected)queue->selectRow(selected);
    }
    void pause(bool value) {
        int i=queue->currentRow(); if(i<0||i>=int(transfers.size()))return;
        auto &x=transfers[size_t(i)]; if(!x.handle.is_valid())return;
        if(value)x.handle.pause(); else x.handle.resume();
        x.paused=value; saveQueue(); refresh();
    }
    void remove() {
        int i=queue->currentRow(); if(i<0||i>=int(transfers.size()))return;
        const auto x=transfers[size_t(i)]; engine.remove_torrent(x.handle);
        transfers.erase(transfers.begin()+i); saveQueue(); refresh();
    }
    void appendResult(QString title,QString size,QString source,QString link,QString kind,QString summary={},QString published={}) {
        auto *target=rssMode?rssArticles:results;
        if(!target||target->rowCount()>=2500||title.isEmpty()||seen.contains(link))return;
        if(!link.startsWith("magnet:",Qt::CaseInsensitive)&&!https(QUrl(link,QUrl::StrictMode)))return;
        seen.insert(link); int row=target->rowCount();target->insertRow(row);
        put(target,row,0,title);put(target,row,1,rssMode&&kind=="rss-link"&&!published.isEmpty()?published:size);put(target,row,2,source);put(target,row,3,kind=="direct"?"Direct":kind=="rss-link"?"Article":"Torrent");
        target->item(row,0)->setData(Qt::UserRole,link);
        target->item(row,0)->setData(Qt::UserRole+1,kind);
        target->item(row,0)->setData(Qt::UserRole+2,summary);
    }
    static bool temporaryNetwork(QNetworkReply *r) {
        const int status=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(status==408||status==500||status==502||status==503||status==504)return true;
        if(status>=400)return false;
        using E=QNetworkReply::NetworkError;
        switch(r->error()){
        case E::TimeoutError:case E::RemoteHostClosedError:case E::TemporaryNetworkFailureError:
        case E::ConnectionRefusedError:case E::ProxyTimeoutError:return true;
        default:return false;
        }
    }
    static QString networkIssue(QNetworkReply *r,bool oversized,bool deadline) {
        if(oversized)return "Response exceeds the catalogue size limit.";
        if(deadline)return "Request deadline exceeded.";
        const int status=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(status==403)return "HTTP 403 — server denied access.";
        if(status==429)return "HTTP 429 — provider rate limit.";
        if(status>=400)return QString("HTTP %1 — provider request failed.").arg(status);
        if(status>=300&&status<400)return QString("HTTP %1 — redirect rejected.").arg(status);
        if(status>0&&status!=200&&r->error()==QNetworkReply::NoError)return QString("HTTP %1 — unexpected catalogue response.").arg(status);
        using E=QNetworkReply::NetworkError;
        switch(r->error()){
        case E::HostNotFoundError:return "DNS lookup failed.";
        case E::TimeoutError:case E::ProxyTimeoutError:return "Network response timed out.";
        case E::SslHandshakeFailedError:return "TLS handshake failed; verification remains enabled.";
        case E::ConnectionRefusedError:return "Connection refused.";
        case E::RemoteHostClosedError:return "Server closed the connection.";
        case E::TemporaryNetworkFailureError:return "Temporary network failure.";
        case E::OperationCanceledError:return "Request cancelled.";
        case E::TooManyRedirectsError:return "Too many redirects.";
        case E::InsecureRedirectError:return "Insecure redirect rejected.";
        default:return QString("Network error %1.").arg(int(r->error()));
        }
    }
    using SearchBody=std::function<QString(const QByteArray &,const QUrl &)>;
    void fetchSearch(QUrl url,qint64 limit,QString name,quint64 id,SearchBody parse,int attempt=0,std::function<void()> completed={}) {
        if(id!=generation)return;
        auto req=request(url);req.setTransferTimeout(attempt?23000:16000);
        auto *r=network.get(req);catalogueBodies.insert(r,{});
        auto deadline=std::make_shared<bool>(false),oversized=std::make_shared<bool>(false);
        QTimer::singleShot(attempt?30000:22000,r,[r,deadline]{if(!r->isFinished()){*deadline=true;r->abort();}});
        connect(r,&QNetworkReply::readyRead,this,[this,r,limit,oversized]{
            auto it=catalogueBodies.find(r);if(it==catalogueBodies.end()){r->readAll();return;}
            *it+=r->readAll();if(it->size()>limit){*oversized=true;r->abort();}
        });
        connect(r,&QNetworkReply::finished,this,[this,r,limit,url,name,id,parse,attempt,deadline,oversized,completed]{
            QByteArray bytes=catalogueBodies.take(r)+r->readAll();
            if(id!=generation){r->deleteLater();return;}
            *oversized=*oversized||bytes.size()>limit;
            if(r->error()!=QNetworkReply::NoError||!https(r->url())||*oversized||r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200){
                if(!attempt&&!*oversized&&(*deadline||temporaryNetwork(r))){
                    r->deleteLater();QTimer::singleShot(650,this,[this,url,limit,name,id,parse,completed]{fetchSearch(url,limit,name,id,parse,1,completed);});return;
                }
                const auto msg=networkIssue(r,*oversized,*deadline);
                finishedSearch(id,false,name+": "+msg);r->deleteLater();if(completed)completed();return;
            }
            auto issue=parse(bytes,r->url());
            finishedSearch(id,issue.isEmpty(),name+": "+issue);r->deleteLater();if(completed)completed();
        });
    }
    static QString directoryText(std::string_view value) {
        return QString::fromUtf8(value.data(),qsizetype(value.size()));
    }
    QString feedLabel(const QString &url) const {
        for(const auto &entry:darkelf::rss::directory)
            if(url==directoryText(entry.url))return directoryText(entry.name);
        const int index=rssFeeds.indexOf(url);
        return index<0?QUrl(url).host():QString("RSS %1 · %2").arg(index+1).arg(QUrl(url).host());
    }
    QString selectedFeed(QTableWidget *view) const {
        if(!view)return {};
        auto *item=view->item(view->currentRow(),0);
        return item?item->data(Qt::UserRole).toString():QString{};
    }
    void refreshDirectory() {
        if(!rssDirectory)return;
        const QString selected=selectedFeed(rssDirectory);
        rssDirectory->setRowCount(0);
        const auto categoryName=rssCategory->currentData().toString();
        const auto query=rssFilter->text().simplified();
        const auto words=query.split(' ',Qt::SkipEmptyParts);
        for(const auto &entry:darkelf::rss::directory){
            const auto name=directoryText(entry.name),cat=directoryText(entry.category),url=directoryText(entry.url);
            if(!categoryName.isEmpty()&&cat!=categoryName)continue;
            const auto haystack=name+" "+cat+" "+url;
            bool match=true;for(const auto &word:words)if(!haystack.contains(word,Qt::CaseInsensitive)){match=false;break;}
            if(!match)continue;
            int r=rssDirectory->rowCount();rssDirectory->insertRow(r);
            put(rssDirectory,r,0,name);put(rssDirectory,r,1,cat);put(rssDirectory,r,2,rssFeeds.contains(url)?"Subscribed":"Available");
            rssDirectory->item(r,0)->setData(Qt::UserRole,url);
            rssDirectory->item(r,0)->setToolTip(name+"\n"+url);
            if(url==selected)rssDirectory->selectRow(r);
        }
        rssDirectoryStatus->setText(QString("%1 of %2 feeds · %3 saved").arg(rssDirectory->rowCount()).arg(std::size(darkelf::rss::directory)).arg(rssFeeds.size()));
    }
    void refreshFeedList() {
        if(!rssList)return;
        const auto selected=selectedFeed(rssList);
        rssList->setRowCount(0);
        for(const auto &url:rssFeeds){
            int r=rssList->rowCount();rssList->insertRow(r);
            put(rssList,r,0,feedLabel(url));put(rssList,r,1,QUrl(url).host());
            rssList->item(r,0)->setData(Qt::UserRole,url);
            if(url==selected)rssList->selectRow(r);
        }
        rssSavedStatus->setText(rssFeeds.isEmpty()?"No saved feeds. Choose a source in Discover, or add your own URL.":QString("%1 saved subscriptions").arg(rssFeeds.size()));
        const auto current=rssScope->currentData().toString();
        const QSignalBlocker block(rssScope);
        rssScope->clear();rssScope->addItem("All saved feeds",QString());
        for(const auto &url:rssFeeds)rssScope->addItem(feedLabel(url),url);
        if(!previewFeed.isEmpty()&&!rssFeeds.contains(previewFeed))rssScope->addItem("Preview: "+feedLabel(previewFeed),previewFeed);
        const int idx=rssScope->findData(current);rssScope->setCurrentIndex(idx<0?0:idx);
        refreshDirectory();
        const auto url=rssScope->currentData().toString();
        if(rssSavePreview)rssSavePreview->setEnabled(!url.isEmpty()&&!rssFeeds.contains(url));
    }
    bool subscribe(const QString &value,bool quiet=false) {
        QUrl u(value.trimmed(),QUrl::StrictMode);
        if(!https(u)||u.hasFragment()){if(!quiet)appendLogMessage("Enter an HTTPS RSS or Atom subscription URL (no fragment).");return false;}
        const auto url=u.toString(QUrl::FullyEncoded);
        if(rssFeeds.contains(url)){if(!quiet)appendLogMessage("This RSS feed is already registered.");return false;}
        if(rssFeeds.size()>=64){if(!quiet)appendLogMessage("RSS subscription limit is 64.");return false;}
        rssFeeds.append(url);
        if(!quiet){settings.setValue("rssFeeds",rssFeeds);settings.sync();refreshFeedList();fillProviders();appendLogMessage("RSS feed added: "+feedLabel(url));}
        return true;
    }
    void addFeed(QLineEdit *input) {
        if(subscribe(input->text()))input->clear();
    }
    void addStarterFeeds() {
        int added=0;
        for(const auto &entry:darkelf::rss::directory)if(entry.starter&&subscribe(directoryText(entry.url),true))++added;
        settings.setValue("rssFeeds",rssFeeds);settings.sync();refreshFeedList();fillProviders();
        appendLogMessage(QString("%1 recommended feeds added.").arg(added));
    }
    void readFeeds() {
        if(active){if(rssMode){stopSearch();return;}stopSearch();}
        rssMode=true;++generation;failures=0;skipped=0;seen.clear();rssArticles->setRowCount(0);
        const auto query=rssQuery->text().trimmed();
        const auto selected=rssScope->currentData().toString();
        if(selected.isEmpty()){for(const auto &feed:rssFeeds)startFeed(feed,query,generation);}
        else if(rssFeeds.contains(selected)||selected==previewFeed)startFeed(selected,query,generation);
        showSearchStatus();
        if(!active)rssStatus->setText("Subscribe to a feed in Discover before searching all saved feeds.");
    }
    void openFeeds(const QString &url) {
        if(active)stopSearch();
        previewFeed=url;refreshFeedList();
        rssScope->setCurrentIndex(qMax(0,rssScope->findData(url)));
        rssTabs->setCurrentIndex(2);
        rssQuery->clear();readFeeds();
    }
    void pumpFeeds(quint64 id) {
        while(id==generation&&rssInFlight<4&&!rssPending.isEmpty()){
            const auto pending=rssPending.takeFirst();
            const auto feed=pending.first,query=pending.second,label=feedLabel(feed);
            ++rssInFlight;
            fetchSearch(QUrl(feed),8*1024*1024,label,id,[this,query,label](const QByteArray &bytes,const QUrl &base){
                auto parsed=darkelf::rss::parse(bytes,base);
                if(!parsed.error.isEmpty())return parsed.error;
                const auto words=query.simplified().split(' ',Qt::SkipEmptyParts);
                for(const auto &item:parsed.items){
                    const auto plain=QTextDocumentFragment::fromHtml(item.summary).toPlainText().simplified();
                    const auto haystack=rssMode?item.title+" "+plain:item.title;
                    bool match=true;
                    for(const auto &word:words)if(word!="*"&&!haystack.contains(word,Qt::CaseInsensitive)){match=false;break;}
                    if(!match)continue;
                    appendResult(item.title,item.bytes>=0?fmt(item.bytes):"—",label,item.link,item.kind,plain,item.published);
                }
                return QString{};
            },0,[this,id]{if(id!=generation)return;--rssInFlight;pumpFeeds(id);});
        }
    }
    void startFeed(const QString &feed,const QString &query,quint64 id) {
        ++active;rssPending.append(qMakePair(feed,query));pumpFeeds(id);
    }
    void showSearchStatus() {
        auto *target=rssMode?rssArticles:results;
        auto *status=rssMode?rssStatus:searchStatus;
        auto *action=rssMode?rssReadButton:searchButton;
        status->setText(QString("%1 results · %2 pending · %3 failed · %4 cooling down").arg(target->rowCount()).arg(active).arg(failures).arg(skipped));
        if(!active){
            action->setText(rssMode?"Search / refresh":"Search");
            if(!target->rowCount()&&!failures&&!skipped)status->setText("No matching results. Try a broader term or *.");
        }else action->setText("Stop");
    }
    void updateProviderRow(const QString &path) {
        int idx=plugins.indexOf(path);
        if(idx<0||!providers)return;
        QString state=disabledPlugins.contains(path)?"Disabled":"Enabled";
        if(!disabledPlugins.contains(path)&&cooldown.value(path)>QDateTime::currentSecsSinceEpoch())state=providerIssue.value(path,"Cooling down");
        int row=int(catalogs.size())+idx;
        if(row<providers->rowCount())put(providers,row,3,state);
    }
    void finishedSearch(quint64 id,bool ok,const QString &message={}) {
        if(id!=generation)return;
        if(!ok){++failures;appendLogMessage(message);}
        if(active>0)--active;
        showSearchStatus();
    }
    void startArchiveTorrents(const Provider &p,const QString &query,quint64 id) {
        const auto url=darkelf::media::archiveTorrentQuery(query,category->currentData().toString());
        if(!https(url)){++failures;appendLogMessage("Internet Archive: enter a title or *.");return;}
        ++active;
        fetchSearch(url,2*1024*1024,p.name,id,[this,p,id](const QByteArray &bytes,const QUrl &base){
            if(!darkelf::media::httpsHost(base,"archive.org"))return QString("Unexpected archive response host.");
            QJsonParseError error;
            const auto doc=QJsonDocument::fromJson(bytes,&error);
            if(error.error!=QJsonParseError::NoError||!doc.isObject()||!doc.object().value("response").toObject().value("docs").isArray())
                return QString("Invalid catalogue response.");
            const auto batch=darkelf::media::archiveItems(doc.object(),1);
            int count=0;
            for(const auto &item:batch.rows){
                if(count++>=12)break;
                const auto archiveId=item.url.fileName();
                ++active;
                fetchSearch(item.url,4*1024*1024,p.name,id,[this,p,item,archiveId](const QByteArray &metadataBytes,const QUrl &metadataUrl){
                    if(!darkelf::media::httpsHost(metadataUrl,"archive.org"))return QString("Unexpected metadata host.");
                    QJsonParseError e;
                    const auto metadata=QJsonDocument::fromJson(metadataBytes,&e);
                    if(e.error!=QJsonParseError::NoError||!metadata.isObject())return QString("Invalid item metadata.");
                    const auto torrent=darkelf::media::archiveTorrentFile(metadata.object(),archiveId);
                    if(!torrent.isEmpty())appendResult(item.title,"—",p.name,torrent.toString(QUrl::FullyEncoded),"torrent",item.rights);
                    return QString{};
                });
            }
            return QString{};
        });
    }
    void startCatalog(const Provider &p,const QString &query,quint64 id) {
        if(p.kind=="archive"){startArchiveTorrents(p,query,id);return;}
        ++active;
        fetchSearch(QUrl(p.endpoint),48*1024*1024,p.name,id,[this,p,query](const QByteArray &bytes,const QUrl &base){
            const QString html=QString::fromUtf8(bytes);
            const QRegularExpression re(R"re(href\s*=\s*["']([^"'<>]{1,2048}\.(?:zim|torrent))["'])re",QRegularExpression::CaseInsensitiveOption);
            auto it=re.globalMatch(html);
            while(it.hasNext()&&results->rowCount()<2500){
                auto url=base.resolved(QUrl(it.next().captured(1)));
                if(!https(url)||url.host()!=base.host())continue;
                const QString name=url.fileName();
                if(p.kind=="zim"&&!name.endsWith(".zim",Qt::CaseInsensitive))continue;
                if(p.kind=="torrent"&&!name.endsWith(".torrent",Qt::CaseInsensitive))continue;
                if(!darkelf::matches(name.toStdString(),query.toStdString()))continue;
                appendResult(name,"—",p.name,url.toString(QUrl::FullyEncoded),p.kind=="zim"?"direct":"torrent");
            }
            return QString{};
        });
    }
    QString managedProviderRoot() const { return QDir(storage).filePath("providers"); }
    bool isManagedPlugin(const QString &path) const {
        return QDir::cleanPath(path).startsWith(QDir::cleanPath(managedProviderRoot())+"/");
    }
    bool pluginReady(const QString &path) const {
        return isManagedPlugin(path)&&!disabledPlugins.contains(path);
    }
    QString copyProvider(const QString &path) {
        const QFileInfo info(path);
        if(!info.isFile()||info.suffix()!="py"||info.baseName().contains("jackett",Qt::CaseInsensitive))return {};
        QFile input(info.absoluteFilePath());
        constexpr qint64 limit=2*1024*1024;
        if(!input.open(QIODevice::ReadOnly)||input.size()>limit)return {};
        const auto providerBytes=input.read(limit+1);
        if(providerBytes.isEmpty()||providerBytes.size()>limit||input.error()!=QFileDevice::NoError||!input.atEnd())return {};
        const auto digest=QString::fromLatin1(QCryptographicHash::hash(providerBytes,QCryptographicHash::Sha256).toHex());
        const auto dir=QDir(managedProviderRoot()).filePath(digest);
        if(!QDir().mkpath(dir))return {};
        const auto local=QDir(dir).filePath(info.fileName());
        if(QFileInfo::exists(local)){
            QFile existing(local);
            if(!existing.open(QIODevice::ReadOnly)||existing.size()!=providerBytes.size()||existing.read(providerBytes.size()+1)!=providerBytes)return {};
            return local;
        }
        QSaveFile output(local);
        if(!output.open(QIODevice::WriteOnly)||output.write(providerBytes)!=providerBytes.size()||!output.commit())return {};
        return local;
    }
    int migrateProviders() {
        int registrationFailures=0;
        for(auto &path:plugins){
            if(isManagedPlugin(path))continue;
            const auto local=copyProvider(path);
            if(local.isEmpty()){++registrationFailures;continue;}
            if(disabledPlugins.removeAll(path)&&!disabledPlugins.contains(local))disabledPlugins.append(local);
            path=local;
        }
        plugins.removeDuplicates();
        settings.setValue("plugins",plugins);
        settings.setValue("disabledPlugins",disabledPlugins);
        settings.setValue("managedProviderMigrationV1",true);
        settings.sync();
        return registrationFailures;
    }
    QString hostScript() const {
        auto dir=QCoreApplication::applicationDirPath();
        QString p=QDir(dir).absoluteFilePath("../Resources/plugin_host.py");
        return QFileInfo::exists(p)?p:QDir(dir).filePath("plugin_host.py");
    }
    void startPlugin(const QString &path,const QString &query,quint64 id,bool manual=false) {
        if(!manual&&cooldown.value(path)>QDateTime::currentSecsSinceEpoch()){++skipped;return;}
        if(cooldown.value(path)<=QDateTime::currentSecsSinceEpoch()){cooldown.remove(path);providerIssue.remove(path);updateProviderRow(path);}
        ++active;
        auto *proc=new QProcess(this);processes.append(proc);
        auto outputBuffer=std::make_shared<QByteArray>();auto err=std::make_shared<QByteArray>();
        auto complete=std::make_shared<bool>(false);auto timedOut=std::make_shared<bool>(false);
        auto consume=[this,path,id,outputBuffer] {
            while(outputBuffer->contains('\n')){
                auto line=outputBuffer->left(outputBuffer->indexOf('\n'));outputBuffer->remove(0,line.size()+1);
                if(id!=generation)continue;
                auto obj=QJsonDocument::fromJson(line).object();
                auto link=obj.value("link").toString();
                appendResult(obj.value("name").toString(),obj.value("size").toString(),QFileInfo(path).baseName(),link,"torrent");
            }
        };
        connect(proc,&QProcess::readyReadStandardOutput,this,[proc,outputBuffer,consume]{
            *outputBuffer+=proc->readAllStandardOutput();if(outputBuffer->size()>4*1024*1024){proc->kill();return;}consume();
        });
        connect(proc,&QProcess::readyReadStandardError,this,[proc,err]{*err+=proc->readAllStandardError();if(err->size()>8192)*err=err->right(8192);});
        auto done=[this,proc,outputBuffer,err,consume,complete,id,path,timedOut](bool ok){
            if(*complete)return;
            *complete=true;
            *outputBuffer+=proc->readAllStandardOutput(); if(outputBuffer->size()<4*1024*1024)consume();
            *err+=proc->readAllStandardError();
            if(id==generation){
                QString code,message;
                for(const auto &line:err->split('\n')){
                    const QByteArray prefix="DARKELF_PROVIDER_STATUS ";
                    if(line.startsWith(prefix)){
                        auto obj=QJsonDocument::fromJson(line.mid(prefix.size())).object();
                        code=obj.value("code").toString();message=obj.value("message").toString();
                    }
                }
                if(*timedOut){code="timeout";message="Provider exceeded its search deadline.";}
                if(ok){cooldown.remove(path);providerIssue.remove(path);}
                else {
                    if(message.isEmpty())message=proc->error()==QProcess::FailedToStart?"Python provider runner could not start.":"Provider exited without a valid result (check its compatibility).";
                    const int seconds=(code=="forbidden"||code=="rate_limit")?900:(code=="timeout"||code=="temporary"||code=="connection"||code=="dns")?120:0;
                    if(seconds){cooldown.insert(path,QDateTime::currentSecsSinceEpoch()+seconds);providerIssue.insert(path,code=="forbidden"?"403 · cooling down":code=="rate_limit"?"429 · cooling down":"Temporary · cooling down");}
                }
                updateProviderRow(path);
                finishedSearch(id,ok,QFileInfo(path).baseName()+": "+message);
            }
            processes.removeAll(proc);proc->deleteLater();
        };
        connect(proc,&QProcess::finished,this,[done](int code,QProcess::ExitStatus status){done(code==0&&status==QProcess::NormalExit);});
        connect(proc,&QProcess::errorOccurred,this,[done](QProcess::ProcessError e){if(e==QProcess::FailedToStart)done(false);});
        proc->setWorkingDirectory(QFileInfo(path).absolutePath());
        proc->start(python,{hostScript(),path,query,category->currentData().toString()});
        QTimer::singleShot(70000,proc,[proc,timedOut]{if(proc->state()!=QProcess::NotRunning){*timedOut=true;proc->kill();}});
    }
    void stopSearch() {
        ++generation;rssPending.clear();rssInFlight=0;
        auto replies=catalogueBodies.keys(); for(auto *r:replies)r->abort();
        auto running=processes;for(auto *p:running)p->kill();
        active=0;
        if(rssMode){rssReadButton->setText("Search / refresh");rssStatus->setText("Search stopped.");}
        else{searchButton->setText("Search");searchStatus->setText("Search stopped.");}
    }
    void search() {
        if(active){stopSearch();return;}
        rssMode=false;
        auto q=term->text().trimmed();if(q.isEmpty()){searchStatus->setText("Enter a search term or * for all.");return;}
        ++generation; failures=0; skipped=0; seen.clear();results->setRowCount(0);
        QString key=scope->currentData().toString();
        for(int i=0;i<catalogs.size();++i){
            const auto &p=catalogs[i];
            const auto selectedCategory=category->currentData().toString();
            if(key==QString::number(i)||(key=="linux"&&p.kind=="torrent")||
               (key=="external"&&(p.kind=="archive"||(p.kind=="torrent"&&(selectedCategory=="all"||selectedCategory=="software")))))
                startCatalog(p,q,generation);
        }
        if(key=="external") {
            for(const auto &p:plugins)if(pluginReady(p))startPlugin(p,q,generation);
            if(includeRss&&includeRss->isChecked())for(const auto &feed:rssFeeds)startFeed(feed,q,generation);
        } else if(key.startsWith("plugin:")&&plugins.contains(key.mid(7))&&pluginReady(key.mid(7)))startPlugin(key.mid(7),q,generation,true);
        else if(key=="rss")for(const auto &feed:rssFeeds)startFeed(feed,q,generation);
        else if(key.startsWith("feed:")&&rssFeeds.contains(key.mid(5)))startFeed(key.mid(5),q,generation);
        searchButton->setText(active?"Stop":"Search");showSearchStatus();
        if(!active&&!skipped)searchStatus->setText(key=="rss"?"Add an RSS feed URL below to search subscriptions.":"No enabled provider selected or installed.");
    }
    bool download(const QUrl &u,QString suggested={},bool showQueue=true,bool rejectHtml=false,bool requirePdf=false,darkelf::searchui::TransferNotice notice={}) {
        if(rejectHtml&&(u.host()=="youtu.be"||u.host()=="youtube.com"||u.host().endsWith(".youtube.com"))){appendLogMessage("Use an authorized direct media file URL, not a YouTube viewing link.");return false;}
        if(!https(u)){directStatus->setText("Enter a valid HTTPS file URL.");appendLogMessage("Direct downloads require HTTPS.");return false;}
        if(suggested.isEmpty())suggested=u.fileName();
        if(requirePdf)suggested=darkelf::pdf::pdfName(suggested.isEmpty()?u.fileName():suggested);
        if(!darkelf::safe_filename(suggested.toStdString()))suggested=requirePdf?"document.pdf":"download";
        QString dest=QDir(folder).filePath(suggested);
        const QFileInfo file(suggested);
        for(int i=1;QFileInfo::exists(dest)||pendingDownloads.contains(dest);++i)
            dest=QDir(folder).filePath(file.completeBaseName()+" ("+QString::number(i)+")"+(file.suffix().isEmpty()?QString():QStringLiteral(".")+file.suffix()));
        auto f=std::make_shared<QSaveFile>(dest);
        if(!f->open(QIODevice::WriteOnly)){appendLogMessage(f->errorString());return false;}
        pendingDownloads.insert(dest);
        const int initial=jobs->rowCount();jobs->insertRow(initial);
        const QPersistentModelIndex job(jobs->model()->index(initial,1));
        put(jobs,initial,0,QFileInfo(dest).fileName());put(jobs,initial,1,"Connecting");put(jobs,initial,2,"—");put(jobs,initial,3,dest);
        auto *r=network.get(request(u));auto failed=std::make_shared<bool>(false);
        darkelf::history::activeReplies.insert(dest,r);
        auto head=std::make_shared<QByteArray>();auto wrongPdf=std::make_shared<bool>(false);
        connect(r,&QNetworkReply::readyRead,this,[r,f,failed,requirePdf,head,wrongPdf]{
            auto b=r->readAll();
            if(requirePdf&&head->size()<5){
                *head+=b.left(5-head->size());
                if(head->size()==5&&!darkelf::pdf::signature(*head)){*wrongPdf=true;r->abort();return;}
            }
            if(f->write(b)!=b.size()){*failed=true;r->abort();}
        });
        struct RateSample { qint64 got=0,total=-1,previous=0; QElapsedTimer clock; };
        auto sample=std::make_shared<RateSample>();sample->clock.start();
        auto *rateTimer=new QTimer(r);rateTimer->start(1000);
        put(jobs,initial,4,"—");put(jobs,initial,5,"—");
        connect(r,&QNetworkReply::downloadProgress,this,[this,job,sample,notice](qint64 got,qint64 total){
            if(!job.isValid())return;
            const int row=job.row();
            sample->got=got;sample->total=total;
            if(notice && got>0){
                const auto progress=total>0
                    ? QString("%1% · %2 / %3").arg(qBound(0,int(100.0*got/total),100)).arg(fmt(got),fmt(total))
                    : fmt(got)+" received";
                notice(progress,false);
            }
            put(jobs,row,1,"Downloading");put(jobs,row,2,fmt(got)+(total>0?" / "+fmt(total):""));
            if(auto *cell=jobs->item(row,2)) {
                cell->setData(DarkelfDownloadRowDelegate::DownloadPercentRole,
                    total>0?QVariant(qBound(0.0,100.0*double(got)/double(total),100.0)):QVariant());
            }
        });
        connect(rateTimer,&QTimer::timeout,this,[this,job,sample]{
            if(!job.isValid())return;
            const int row=job.row();
            const auto ms=qMax<qint64>(1,sample->clock.restart());
            const auto delta=qMax<qint64>(0,sample->got-sample->previous);
            sample->previous=sample->got;
            const auto rate=static_cast<qint64>(double(delta)*1000.0/double(ms));
            put(jobs,row,4,fmt(rate)+"/s");
            put(jobs,row,5,sample->total>sample->got?etaText(sample->total,sample->got,rate):"—");
        });
        connect(r,&QNetworkReply::finished,this,[this,r,f,failed,job,dest,rejectHtml,requirePdf,head,wrongPdf,rateTimer,notice,suggested,u]{
            rateTimer->stop();
            pendingDownloads.remove(dest);
            darkelf::history::activeReplies.remove(dest);
            if(!job.isValid()){f->cancelWriting();r->deleteLater();return;}
            const int row=job.row();
            put(jobs,row,4,"—");put(jobs,row,5,"—");
            if(r->property("userCancelled").toBool()){
                f->cancelWriting();put(jobs,row,1,"Cancelled");
                if(notice)notice("Download cancelled",true);
                r->deleteLater();return;
            }
            auto b=r->readAll();if(f->write(b)!=b.size())*failed=true;
            if(requirePdf&&head->size()<5)*head+=b.left(5-head->size());
            const bool pdfOk=!requirePdf||(!*wrongPdf&&darkelf::pdf::signature(*head)&&r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200);
            if(pdfOk&&!*failed&&r->error()==QNetworkReply::NoError&&https(r->url())&&(!rejectHtml||!r->header(QNetworkRequest::ContentTypeHeader).toString().contains("text/html",Qt::CaseInsensitive))&&f->commit()){
                put(jobs,row,1,"Complete");put(jobs,row,5,"Done");
                darkelf::actions::remember(u.toString(),dest);
                jobs->item(row,1)->setData(darkelf::history::SavedFileRole,darkelf::history::snapshot(dest));
#ifdef DARKELF_ZIM_READER
                if(darkelf::offline::isZim(dest))darkelf::offline::remember(suggested,dest);
#endif
                if(notice)notice("Download complete",true);
            }
            else{f->cancelWriting();if(notice)notice("Download failed. Check the Execution Log.",true);put(jobs,row,1,"Failed");appendLogMessage(!pdfOk?"PDF download rejected: expected HTTP 200 and a PDF file header.":"Direct download failed: "+r->errorString()+" "+f->errorString());}
            r->deleteLater();
        });
        if(showQueue)nav->selectPage(4);
        directStatus->setText("Destination: "+folder);
        return true;
    }
    bool articleBusy=false;
    QLabel *articleProgress=nullptr;
    void downloadArticle(QTableWidget *sourceTable=nullptr) {
        if(!sourceTable)sourceTable=rssArticles;
        auto *item=sourceTable->item(sourceTable->currentRow(),0);
        if(!item)return;
        if(item->data(Qt::UserRole+1).toString()!="rss-link"){chooseResult(sourceTable);return;}
        if(articleBusy){appendLogMessage("An article download is already in progress.");return;}
        const QUrl url(item->data(Qt::UserRole).toString(),QUrl::StrictMode);
        if(!darkelf::rss::secure(url)){appendLogMessage("Article downloads require HTTPS.");return;}
        const QString title=item->text(), feed=sourceTable->item(item->row(),2)->text(), dir=folder;
        articleBusy=true;
#ifdef Q_OS_MACOS
        articleProgress->setText("Rendering full page…");
        QPointer<Window> window(this);
        darkelf::rss::captureWebpage(url,[window,url,title,feed,dir](QByteArray pdf,QString error,bool direct){
            if(!window)return;
            if(direct){window->downloadArticleData(url,title,feed,dir);return;}
            window->finishArticle(dir,title,pdf,error,url);
        });
#else
        downloadArticleData(url,title,feed,dir);
#endif
    }
    void finishArticle(const QString &dir,const QString &title,const QByteArray &pdf,QString error,const QUrl &url) {
        articleBusy=false;
        const auto path=darkelf::rss::savePdf(dir,title,pdf,error);
        darkelf::actions::remember(url.toString(),path);
        articleProgress->setText(path.isEmpty()?"PDF download failed":"PDF saved");
        articleProgress->setToolTip(path.isEmpty()?error:path);
        appendLogMessage(path.isEmpty()?"Article PDF failed: "+error:"Saved article PDF: "+path);
    }
    void downloadArticleData(const QUrl &url,const QString &title,const QString &feed,const QString &dir) {
        auto req=request(url);
        req.setMaximumRedirectsAllowed(5);
        req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
        req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
        req.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
        auto *reply=network.get(req);

        articleProgress->setText("Downloading article…");
        auto bytes=std::make_shared<QByteArray>();
        auto drain=[reply,bytes] {
            if(reply->property("tooLarge").toBool())return;
            bytes->append(reply->readAll());
            const int limit=darkelf::pdf::signature(*bytes)?darkelf::rss::maxPdfBytes:darkelf::rss::maxArticleBytes;
            if(bytes->size()>limit){
                reply->setProperty("tooLarge",true);
                if(reply->isRunning())reply->abort();
            }
        };
        reply->setReadBufferSize(128*1024);
        QTimer::singleShot(90000,reply,[reply]{if(reply->isRunning())reply->abort();});
        connect(reply,&QNetworkReply::readyRead,this,drain);
        connect(reply,&QNetworkReply::finished,this,[this,reply,bytes,drain,title,feed,dir,url]{

            reply->deleteLater();
            if(reply->error()==QNetworkReply::NoError)drain();
            QString error;
            QByteArray pdf;
            if(reply->property("tooLarge").toBool())error="Article exceeds the download limit.";
            else if(reply->error()!=QNetworkReply::NoError)error=reply->errorString();
            else if(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200 ||
                    !darkelf::rss::secure(reply->url()))error="Invalid article response.";
            else {
#ifdef Q_OS_MACOS
                if(!darkelf::pdf::signature(*bytes))error="Expected a PDF from the publisher.";
                else
#endif
                pdf=darkelf::rss::articlePdf(*bytes,reply->header(QNetworkRequest::ContentTypeHeader).toString(),
                                              title,feed,reply->url(),error);
            }
            finishArticle(dir,title,pdf,error,url);
        });
    }
    void chooseResult(QTableWidget *view=nullptr) {
        if(!view)view=results;
        int i=view->currentRow();if(i<0)return;
        auto *item=view->item(i,0);if(!item)return;
        auto url=item->data(Qt::UserRole).toString();
        const auto kind=item->data(Qt::UserRole+1).toString();
        if(kind=="direct")download(QUrl(url),item->text());
        else if(kind=="rss-link"){QApplication::clipboard()->setText(url);appendLogMessage("RSS article link copied; it is not a torrent file.");}
        else addLink(url);
    }
    void fillProviders() {
        const QSignalBlocker blocker(scope);auto current=scope->currentData().toString();scope->clear();scope->addItem("All torrent providers","external");scope->addItem("Internet Archive (PD / CC0)",QString::number(catalogs.size()-1));scope->addItem("RSS feeds only","rss");
        for(const auto &feed:rssFeeds)scope->addItem(feedLabel(feed),"feed:"+feed);
        providers->setRowCount(0);
        for(int i=0;i<catalogs.size();++i){
            auto &p=catalogs[i];
            int row=providers->rowCount();providers->insertRow(row);put(providers,row,0,p.name);put(providers,row,1,"Native C++");put(providers,row,2,p.endpoint);put(providers,row,3,"Built in");
        }
        for(const auto &p:plugins){
            if(pluginReady(p))scope->addItem(QFileInfo(p).baseName(),"plugin:"+p);
            int row=providers->rowCount();providers->insertRow(row);put(providers,row,0,QFileInfo(p).baseName());put(providers,row,1,"External Python");put(providers,row,2,p);put(providers,row,3,!isManagedPlugin(p)?"Needs local copy":disabledPlugins.contains(p)?"Disabled":cooldown.value(p)>QDateTime::currentSecsSinceEpoch()?providerIssue.value(p,"Cooling down"):"Enabled");
        }
        for(const auto &p:QList<Provider>{{"Gutenberg / Gutendex","https://gutendex.com/books/","Books and Comics"},{"Internet Archive","https://archive.org/advancedsearch.php","Books and Comics"},{"Wikipedia articles","https://en.wikipedia.org/w/api.php","Offline Wikipedia / PDF"},{"Wikimedia Commons","https://commons.wikimedia.org/w/api.php","Books / Video / PDF"},{"arXiv PDF","https://export.arxiv.org/api/query","PDF Documents"},{"Europe PMC PDF","https://www.ebi.ac.uk/europepmc/webservices/rest/search","PDF Documents"},{"YouTube Data API","https://youtube.googleapis.com/youtube/v3/search","Video and YouTube"}}){
            int row=providers->rowCount();providers->insertRow(row);put(providers,row,0,p.name);put(providers,row,1,"Native C++");put(providers,row,2,p.endpoint);put(providers,row,3,p.name=="YouTube Data API"?"API key":"Built in");
        }
        for(const auto &feed:rssFeeds){
            int row=providers->rowCount();providers->insertRow(row);put(providers,row,0,feedLabel(feed));put(providers,row,1,"Native RSS");put(providers,row,2,QUrl(feed).host());put(providers,row,3,"Subscribed");
        }
        int i=scope->findData(current);if(i>=0)scope->setCurrentIndex(i);
    }
    bool registerPlugin(const QString &path) {
        QFileInfo info(path);
        QString name=info.completeBaseName().toLower();
        if(!info.isFile()||!info.isReadable()||info.suffix()!="py"||name.contains("jackett")||
           name.startsWith("_")||name=="helpers"||name=="novaprinter"||name=="nova2"||
           name.startsWith("native_")||name.contains("kiwix")||
           name.startsWith("debian")||name.startsWith("ubuntu"))return false;
        QFile f(info.absoluteFilePath());
        if(f.size()>2*1024*1024||!f.open(QIODevice::ReadOnly))return false;
        const QString code=QString::fromUtf8(f.readAll());
        const QRegularExpression cls("(?m)^class\\s+"+QRegularExpression::escape(info.completeBaseName())+"\\s*[:(]");
        if(!cls.match(code).hasMatch()||!code.contains(QRegularExpression("(?m)^\\s+def\\s+search\\s*\\(")))return false;
        for(const auto &p:plugins)if(QFileInfo(p).completeBaseName().compare(name,Qt::CaseInsensitive)==0)return false;
        const auto local=copyProvider(info.absoluteFilePath());
        if(local.isEmpty())return false;
        plugins.append(local);return true;
    }
    void importPlugins(const QString &custom) {
        QStringList dirs;
        if(!custom.trimmed().isEmpty())dirs.append(custom.trimmed());
        else {
            const auto home=QDir::homePath();
            // Protected folders are only inspected when the user explicitly supplies a path.
            dirs.append(home+"/Library/Application Support/qBittorrent/nova3/engines");
            dirs.append(home+"/Library/Application Support/qBittorrent/data/nova3/engines");
            dirs.append(home+"/.local/share/qBittorrent/nova3/engines");
        }
        int added=0;
        for(const auto &d:dirs) {
            if(QFileInfo(d).isFile()){added+=registerPlugin(d);continue;}
            QDir dir(d);
            for(const auto &p:dir.entryInfoList({"*.py"},QDir::Files|QDir::Readable,QDir::Name))added+=registerPlugin(p.absoluteFilePath());
        }
        settings.setValue("plugins",plugins);settings.sync();fillProviders();
        providerStatus->setText(QString("%1 newly registered · %2 external providers total. Search runs providers; registration does not.").arg(added).arg(plugins.size()));
    }
    struct MediaPanel {
        QLineEdit *query=nullptr,*key=nullptr,*direct=nullptr;
        QComboBox *provider=nullptr;
        QLabel *status=nullptr;
        QPushButton *search=nullptr,*more=nullptr,*action=nullptr;
        QTableWidget *table=nullptr;
        QPointer<QNetworkReply> pending;
        QString mode, term, token;
        bool video=false,pdf=false;
        qint64 lastArxiv=0;
        quint64 revision=0;
        QList<darkelf::media::Result> rows;
    };
    MediaPanel booksPanel, videoPanel, pdfPanel;
    void mediaRows(MediaPanel &p,const darkelf::media::Batch &batch,bool append) {
        if(!append){p.rows.clear();p.table->setRowCount(0);}
        for(const auto &r:batch.rows){
            if(p.rows.size()>=1000)break;
            bool duplicate=false;for(const auto &old:p.rows)if(old.url==r.url){duplicate=true;break;}
            if(duplicate)continue;
            int i=p.table->rowCount();p.table->insertRow(i);p.rows.append(r);
            put(p.table,i,0,r.title);put(p.table,i,1,r.creator);put(p.table,i,2,r.format);
            put(p.table,i,3,r.rights);put(p.table,i,4,r.provider);
        }
        p.token=batch.next;p.more->setEnabled(!p.token.isEmpty());
        p.status->setText(p.rows.isEmpty()?(p.token.isEmpty()?"No eligible results. Try a broader search or a different catalogue.":"No eligible results on this page. Select Next page."):
            QString("%1 results%2").arg(p.rows.size()).arg(p.token.isEmpty()?"":" · More available"));
        if(p.table->rowCount()>0&&p.table->currentRow()<0)p.table->selectRow(0);
    }
    void cancelMedia(MediaPanel &p) {
        ++p.revision;
        if(p.pending){auto *old=p.pending.data();p.pending.clear();old->abort();}
        p.search->setText("Search");
        p.more->setEnabled(!p.token.isEmpty());
    }
    void mediaRequest(MediaPanel &p,const QUrl &url,const QString &mode,int archivePage,bool append,const QString &id={},int attempt=0) {
        using namespace darkelf::media;
        cancelMedia(p);
        if(!https(url)){p.status->setText("Invalid catalogue URL.");return;}
        auto revision=p.revision;
        if(mode=="arxiv")p.lastArxiv=QDateTime::currentMSecsSinceEpoch();
        auto req=request(url);req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
        if(url.host()=="commons.wikimedia.org"){
            req.setHeader(QNetworkRequest::UserAgentHeader,"DarkelfBitTorrent/0.1.9 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent)");
            req.setRawHeader("Api-User-Agent","DarkelfBitTorrent/0.1.9 (https://github.com/Darkelf-Labs/Darkelf-BitTorrent)");
            req.setRawHeader("Accept","application/json");
        }
        req.setMaximumRedirectsAllowed(3);req.setTransferTimeout(attempt?30000:20000);
        if(mode=="youtube")req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        if(mode=="youtube")req.setRawHeader("X-goog-api-key",p.key->text().trimmed().toUtf8());
        auto *reply=network.get(req);p.pending=reply;p.search->setText("Stop");p.more->setEnabled(false);
        p.status->setText(attempt?"Retrying catalogue…":"Searching catalogue…");
        auto bytes=std::make_shared<QByteArray>();
        auto deadline=std::make_shared<bool>(false),oversized=std::make_shared<bool>(false);
        QTimer::singleShot(attempt?38000:28000,reply,[reply,deadline]{if(!reply->isFinished()){*deadline=true;reply->abort();}});
        connect(reply,&QNetworkReply::readyRead,this,[reply,bytes,oversized]{
            *bytes+=reply->readAll();if(bytes->size()>8*1024*1024){*oversized=true;reply->abort();}
        });
        connect(reply,&QNetworkReply::finished,this,[this,&p,reply,bytes,revision,mode,archivePage,append,id,url,attempt,deadline,oversized]{
            const auto done=revision==p.revision;
            if(!done){reply->deleteLater();return;}
            p.pending.clear();p.search->setText("Search");p.more->setEnabled(!p.token.isEmpty());
            *bytes+=reply->readAll();
            int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            *oversized=*oversized||bytes->size()>8*1024*1024;
            if(reply->error()!=QNetworkReply::NoError||status!=200||*oversized){
                if(mode!="arxiv"&&!attempt&&!*oversized&&(*deadline||temporaryNetwork(reply))){
                    reply->deleteLater();
                    mediaRequest(p,url,mode,archivePage,append,id,1);return;
                }
                const auto msg=url.host()+": "+networkIssue(reply,*oversized,*deadline);
                p.status->setText(msg);appendLogMessage(msg);reply->deleteLater();return;
            }
            Batch batch;
            if(mode=="arxiv"){
                QString issue;batch=darkelf::pdf::arxiv(*bytes,archivePage,&issue);
                reply->deleteLater();
                if(!issue.isEmpty()){p.status->setText(issue);return;}
            }else{
                QJsonParseError error;auto doc=QJsonDocument::fromJson(*bytes,&error);
                reply->deleteLater();
                if(error.error!=QJsonParseError::NoError||!doc.isObject()||doc.object().contains("error")){
                    const auto apiError=doc.object().value("error").toObject();
                    const QString detail=apiError.isEmpty()?error.errorString():
                        apiError.value("code").toString()+": "+apiError.value("info").toString();
                    // Retry a smaller Commons batch without the optional extmetadata filter.
                    // Do not retry access or rate-limit errors.
                    const auto code=apiError.value("code").toString();
                    if(mode=="commons"&&!attempt&&!code.contains("ratelimit",Qt::CaseInsensitive)
                        &&!code.contains("permission",Qt::CaseInsensitive)&&!code.contains("blocked",Qt::CaseInsensitive)){
                        QUrl retry=url;QUrlQuery q(retry);
                        q.removeAllQueryItems("iiextmetadatafilter");q.removeAllQueryItems("gsrlimit");q.addQueryItem("gsrlimit","8");
                        retry.setQuery(q);mediaRequest(p,retry,mode,archivePage,append,id,1);return;
                    }
                    const QString message=url.host()+": "+(detail.isEmpty()?QString("Invalid catalogue response."):detail);
                    p.status->setText(message);appendLogMessage(message);return;
                }
                if(mode=="gut")batch=gutenberg(doc.object());
                else if(mode=="archive")batch=archiveItems(doc.object(),archivePage);
                else if(mode=="files")batch=archiveFiles(doc.object(),id);
                else if(mode=="youtube")batch=youtube(doc.object());
                else if(mode=="europe")batch=darkelf::pdf::europe(doc.object(),id);
                else batch=commons(doc.object(),p.video,p.pdf);
            }
            if(p.pdf)darkelf::pdf::onlyPdf(batch);
            mediaRows(p,batch,append);
            if(mode=="files"&&batch.rows.isEmpty())p.status->setText(p.pdf?"No unrestricted PDF files with explicit public-domain or CC0 metadata.":"No unrestricted files with explicit public-domain or CC0 metadata.");
        });
    }
    void mediaSearch(MediaPanel &p,bool next=false) {
        using namespace darkelf::media;
        if(p.pending){cancelMedia(p);p.status->setText("Search stopped.");return;}
        if(!next){
            p.term=p.query->text().trimmed();p.mode=p.provider->currentData().toString();p.token.clear();
            if(p.term.isEmpty()){p.status->setText("Enter a title, author, channel or topic.");return;}
            p.rows.clear();p.table->setRowCount(0);p.more->setEnabled(false);
        }
        if(next&&p.token.isEmpty())return;
        const auto mode=p.mode;QUrl url;int archivePage=1;
        if(mode=="gut"){
            url=next?QUrl(p.token):queryUrl("https://gutendex.com/books/",{{"search",p.term},{"copyright","false"}});
            if(!httpsHost(url,"gutendex.com")||url.path()!="/books/")return;
        }else if(mode=="archive"){
            if(next)archivePage=p.token.toInt();
            // Treat user input as text, not arbitrary search syntax.
            QString words=p.term;words.replace(QRegularExpression("[^\\p{L}\\p{N}\\s]")," ");
            QStringList terms=words.simplified().split(' ',Qt::SkipEmptyParts);
            for(auto &word:terms)word="\""+word+"\"";
            if(terms.isEmpty()){p.status->setText("Enter a title or author.");return;}
            QString q="mediatype:texts AND (licenseurl:http*publicdomain*) AND ("+terms.join(" AND ")+")";
            if(p.pdf)q+=" AND format:PDF";
            if(p.provider->currentText().contains("Comics"))q+=" AND (subject:comics OR subject:\"comic books\" OR collection:comicbooks)";
            url=queryUrl("https://archive.org/advancedsearch.php",{{"q",q},{"fl[]","identifier"},{"fl[]","title"},{"fl[]","creator"},{"fl[]","licenseurl"},{"fl[]","access-restricted-item"},{"rows","40"},{"page",QString::number(archivePage)},{"output","json"}});
        }else if(mode=="arxiv"){
            const auto words=darkelf::pdf::queryTerms(p.term);
            if(words.isEmpty()){p.status->setText("Enter a research title or topic.");return;}
            if(QDateTime::currentMSecsSinceEpoch()-p.lastArxiv<3000){p.status->setText("Please wait three seconds between arXiv searches.");return;}
            archivePage=next?p.token.toInt():0;
            QStringList parts;for(const auto &word:words.split(' ',Qt::SkipEmptyParts))parts.append("all:\""+word+"\"");
            url=queryUrl("https://export.arxiv.org/api/query",{{"search_query",parts.join(" AND ")},{"start",QString::number(archivePage)},{"max_results","25"}});
        }else if(mode=="europe"){
            const auto words=darkelf::pdf::queryTerms(p.term);
            if(words.isEmpty()){p.status->setText("Enter a research title or topic.");return;}
            QStringList parts;for(const auto &word:words.split(' ',Qt::SkipEmptyParts))parts.append("\""+word+"\"");
            const auto cursor=next?p.token:QString("*");
            url=queryUrl("https://www.ebi.ac.uk/europepmc/webservices/rest/search",{{"query",parts.join(" AND ")+" AND OPEN_ACCESS:Y"},{"resultType","core"},{"format","json"},{"pageSize","25"},{"cursorMark",cursor}});
            mediaRequest(p,url,mode,archivePage,next,cursor);return;
        }else if(mode=="youtube"){
            if(p.key->text().trimmed().isEmpty()){p.status->setText("Enter a YouTube Data API key for this session.");return;}
            QList<QPair<QString,QString>> params{{"part","snippet"},{"type","video"},{"maxResults","25"},{"q",p.term},{"safeSearch","moderate"}};
            if(next)params.append({"pageToken",p.token});
            url=queryUrl("https://youtube.googleapis.com/youtube/v3/search",params);
        }else{
            QList<QPair<QString,QString>> params{{"action","query"},{"format","json"},{"formatversion","2"},{"generator","search"},
                {"gsrnamespace","6"},{"gsrlimit","15"},{"gsrsearch",p.term+(p.video?" filetype:video":" filemime:pdf")},
                {"prop","imageinfo"},{"iiprop","url|mime|extmetadata"},{"iiextmetadatafilter","LicenseUrl|LicenseShortName|Copyrighted|Artist"}};
            if(next){auto c=QJsonDocument::fromJson(p.token.toUtf8()).object();params.append({"gsroffset",c.value("gsroffset").toVariant().toString()});params.append({"continue",c.value("continue").toString()});}
            url=queryUrl("https://commons.wikimedia.org/w/api.php",params);
        }
        mediaRequest(p,url,mode,archivePage,next);
    }
    void mediaAction(MediaPanel &p) {
        int index=p.table->currentRow();if(index<0||index>=p.rows.size())return;
        const auto r=p.rows.at(index);
        if(r.action=="view"){p.status->setText("YouTube provides viewing links, not downloadable files. Use Copy source, or choose a downloadable catalogue.");return;}
        if(r.action=="archive"){
            const auto id=r.url.fileName();if(!darkelf::media::safeId(id))return;
            p.token.clear();
            mediaRequest(p,r.url,"files",1,false,id);return;
        }
        if(r.action=="download"){
            if(download(r.url,r.filename,false,true,p.pdf))p.status->setText("Download queued — check Direct downloads for progress.");
            else p.status->setText("Unable to start download. Check the destination and execution log.");
        }
    }
    void mediaPage(QVBoxLayout *v,MediaPanel &p,bool video,bool pdf=false) {
        p.video=video;p.pdf=pdf;
        auto *row=new QHBoxLayout;p.query=new QLineEdit;
        p.query->setPlaceholderText(pdf?"Search PDF titles, documents or topics":video?"Search videos, channels or topics":"Search book titles, authors or comics");
        row->addWidget(p.query,1);p.search=button("Search",row,[this,&p]{mediaSearch(p);},true);v->addLayout(row);
        row=new QHBoxLayout;p.provider=new darkelf::ComboBox;
        if(pdf){
            p.provider->addItem("Wikimedia Commons — documents","commons");
            p.provider->addItem("Internet Archive — public-domain PDFs","archive");
            p.provider->addItem("arXiv — research papers","arxiv");
            p.provider->addItem("Europe PMC — open access research","europe");
            p.provider->addItem("Gutenberg — PDF editions where available","gut");
        }else if(video){p.provider->addItem("Wikimedia Commons videos","commons");p.provider->addItem("YouTube search","youtube");}
        else{p.provider->addItem("Project Gutenberg","gut");p.provider->addItem("Internet Archive books","archive");p.provider->addItem("Internet Archive comics","archive");p.provider->addItem("Wikimedia Commons PDF","commons");}
        row->addWidget(p.provider,1);
        if(!video&&!pdf)button("Torrent book providers",row,[this]{nav->selectPage(1);scope->setCurrentIndex(scope->findData("external"));category->setCurrentIndex(category->findData("books"));});
        p.more=button("Next page",row,[this,&p]{mediaSearch(p,true);});p.more->setEnabled(false);v->addLayout(row);
        if(video){
            p.key=new QLineEdit;p.key->setEchoMode(QLineEdit::Password);p.key->setPlaceholderText("YouTube Data API key — session only");
            p.key->setText(qEnvironmentVariable("DARKELF_YOUTUBE_API_KEY"));p.key->hide();v->addWidget(p.key);
        }
        p.status=new QLabel(pdf?"Search public and openly available PDF documents. Select a source or paste an authorized direct PDF link.":video?"Search downloadable public-domain videos, or search YouTube.":"Search downloadable books and comics from open catalogues.");
        p.status->setTextFormat(Qt::PlainText);p.status->setWordWrap(true);v->addWidget(p.status);
        p.table=table({"Title","Creator / channel","Format","Rights / access","Provider"});
        darkelf::searchui::adjustable(p.table);
        p.table->setColumnWidth(1,pdf?140:170);p.table->setColumnWidth(2,pdf?80:95);p.table->setColumnWidth(3,pdf?135:175);p.table->setColumnWidth(4,pdf?125:145);v->addWidget(p.table,1);
        row=new QHBoxLayout;button("Copy source",row,[&p]{int i=p.table->currentRow();if(i>=0&&i<p.rows.size()){QApplication::clipboard()->setText(p.rows.at(i).source.toString());p.status->setText("Source URL copied.");}});
        button("Download queue",row,[this]{nav->selectPage(4);});row->addStretch();
        p.action=button("Download selected",row,[this,&p]{mediaAction(p);},true);p.action->setEnabled(false);v->addLayout(row);
        auto updateAction=[&p]{
            int i=p.table->currentRow();bool valid=i>=0&&i<p.rows.size();
            auto action=valid?p.rows.at(i).action:QString();
            p.action->setText(action=="archive"?"Show available files":action=="view"?"Viewing only":"Download selected");
            p.action->setEnabled(valid&&action!="view");
        };
        connect(p.table,&QTableWidget::itemSelectionChanged,this,updateAction);
        darkelf::actions::bindRows(p.table,[this,&p](darkelf::actions::Menu &menu,int i){
            if(i>=p.rows.size())return;
            const auto &entry=p.rows.at(i);
            menu.button(p.action);
            menu.copy("Copy source",entry.source.toString());
            if(entry.action=="download"){
                menu.copy("Copy download link",entry.url.toString());
                darkelf::actions::fileActions(menu,p.table,darkelf::actions::files.value(entry.url.toString()));
            }
            menu.add("Download queue",[this]{nav->selectPage(4);});
            darkelf::actions::hideResult(menu,p.table,i);
        });
        connect(p.table,&QTableWidget::cellDoubleClicked,this,[this,&p](int,int){mediaAction(p);});
        connect(p.query,&QLineEdit::returnPressed,this,[this,&p]{mediaSearch(p);});
        connect(p.provider,&QComboBox::currentIndexChanged,this,[this,&p,updateAction](int){
            cancelMedia(p);p.token.clear();p.rows.clear();p.table->setRowCount(0);p.more->setEnabled(false);updateAction();
            bool yt=p.provider->currentData().toString()=="youtube";if(p.key)p.key->setVisible(yt);
            p.status->setText(yt?"YouTube search requires an API key. Results are viewing links only; no stream extraction.":"Search this catalogue by title or topic.");
        });
        row=new QHBoxLayout;p.direct=new QLineEdit;
        p.direct->setPlaceholderText(pdf?"Authorized direct PDF URL (HTTPS)":video?"Authorized direct video file URL (HTTPS)":"Authorized direct PDF, EPUB, CBZ or CBR URL (HTTPS)");
        row->addWidget(p.direct,1);button("Save direct file",row,[this,&p]{if(download(QUrl(p.direct->text().trimmed(),QUrl::StrictMode),{},false,true,p.pdf))p.status->setText("See Direct downloads for file status.");else p.status->setText("Enter a valid HTTPS file URL and check the destination.");});v->addLayout(row);
    }
    void build() {
        auto *central=new QWidget;setCentralWidget(central);
        central->setObjectName("mainSurface");
        auto *shell=new QVBoxLayout(central);shell->setContentsMargins(0,0,0,0);shell->setSpacing(0);
        auto *top=new QWidget;top->setObjectName("topbar");auto *tv=new QHBoxLayout(top);
        tv->setContentsMargins(20,12,20,12);tv->setSpacing(12);
        // Load the embedded artwork directly, independently of the OS window icon.
        QPixmap artwork(QStringLiteral(":/branding/application.png"));
        if(artwork.isNull())artwork.load(QCoreApplication::applicationDirPath()+"/../Resources/darkelf-bittorrent.icns");
        if(!artwork.isNull()){
            QPixmap mark=artwork.scaled(80,80,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            mark.setDevicePixelRatio(2.0);
            auto *headerLogo=new QLabel(top);
            headerLogo->setObjectName("headerLogo");
            headerLogo->setFixedSize(40,40);
            headerLogo->setAlignment(Qt::AlignCenter);
            headerLogo->setStyleSheet("background:transparent;border:none;padding:0;margin:0;");
            headerLogo->setPixmap(mark);
            tv->addWidget(headerLogo,0,Qt::AlignVCenter);
        }else qWarning()<<"Unable to load Darkelf header artwork";
        auto *brand=new QLabel("Darkelf BitTorrent");brand->setObjectName("brand");tv->addWidget(brand);
        tv->addStretch();auto *openFolder=new QPushButton("Open Downloads");
        connect(openFolder,&QPushButton::clicked,this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(folder));});tv->addWidget(openFolder);
        auto *menuButton=new QPushButton("Menu");
        menuButton->setObjectName("darkelfFallbackMenu");
        auto *appMenu=new QMenu(menuButton);
        for(const auto &entry:QList<QPair<QString,int>>{
            {"About Darkelf BitTorrent",1},{"Settings…",2},{"License & Attribution",3},
            {"GitHub Repository",5},{"Quit Darkelf BitTorrent",6}}){
            if(entry.second==3||entry.second==6)appMenu->addSeparator();
            auto *action=appMenu->addAction(entry.first);
            connect(action,&QAction::triggered,this,[this,code=entry.second]{appMenuAction(code);});
        }
        menuButton->setMenu(appMenu);tv->addWidget(menuButton);
        shell->addWidget(top);
        auto *body=new QWidget;auto *outer=new QHBoxLayout(body);outer->setContentsMargins(0,0,0,0);outer->setSpacing(0);shell->addWidget(body,1);
        auto *rail=new QWidget;rail->setObjectName("rail");rail->setFixedWidth(236);auto *rv=new QVBoxLayout(rail);rv->setContentsMargins(12,16,12,12);
        nav=new Sidebar(settings.value("Appearance/Accent","violet").toString());
        rv->addWidget(nav,1);
        outer->addWidget(rail);pages=new QStackedWidget;outer->addWidget(pages,1);
        QVBoxLayout *v=nullptr;
        page("Transfers",&v);
        auto *actions=new QHBoxLayout;v->addLayout(actions);
        button("＋  Add torrent",actions,[this]{addFile();},true);

        button("Resume",actions,[this]{pause(false);});button("Pause",actions,[this]{pause(true);});button("Remove from queue",actions,[this]{remove();})->setToolTip("Downloaded files are kept.");button("Create Torrent",actions,[this]{nav->selectPage(12);});actions->addStretch();
        auto *linkRow=new QHBoxLayout;auto *linkInput=new QLineEdit;linkInput->setPlaceholderText("Magnet or HTTPS torrent metadata URL");linkRow->addWidget(linkInput,1);button("Add link",linkRow,[this,linkInput]{addLink(linkInput->text());},true);v->addLayout(linkRow);
        queue=table({"Name","Status","Progress","Size","Down","Up","Peers","ETA","Location"});v->addWidget(queue,1);
        darkelf::actions::bindRows(queue,[this](darkelf::actions::Menu &menu,int i){
            if(i>=int(transfers.size()))return;
            const auto &x=transfers[size_t(i)];
            menu.add(x.paused?"Resume":"Pause",[this,value=!x.paused]{pause(value);});
            menu.copy("Copy download folder",x.folder);
            menu.add("Remove from queue (keep files)",[this]{remove();});
        });
        searchHeading=page("Torrent Search",&v)->findChild<QLabel*>("heading");
        auto *row=new QHBoxLayout;term=new QLineEdit;term->setPlaceholderText("Search for files or archives");row->addWidget(term,1);searchButton=button("Search",row,[this]{search();},true);v->addLayout(row);
        row=new QHBoxLayout;scope=new darkelf::ComboBox;row->addWidget(scope,1);category=new darkelf::ComboBox;
        for(const QString &c:QStringList{"all","anime","books","games","movies","music","pictures","software","tv"})category->addItem(c=="all"?"All categories":c,c);
        row->addWidget(category);button("Manage providers",row,[this]{nav->selectPage(5);});v->addLayout(row);
        row=new QHBoxLayout;auto *searchFeed=new QLineEdit;searchFeed->setPlaceholderText("HTTPS RSS / Atom feed URL");row->addWidget(searchFeed,1);
        button("Add RSS feed",row,[this,searchFeed]{addFeed(searchFeed);});
        button("Manage RSS",row,[this]{nav->selectPage(8);});v->addLayout(row);
        includeRss=new QCheckBox("Include RSS feeds with general search (title match)");includeRss->setChecked(settings.value("includeRss",true).toBool());
        connect(includeRss,&QCheckBox::toggled,this,[this](bool value){settings.setValue("includeRss",value);});v->addWidget(includeRss);
        searchStatus=new QLabel("Search native providers immediately, or select an optional imported provider.");searchStatus->setWordWrap(true);v->addWidget(searchStatus);
        results=table({"Name","Size","Provider","Transfer type"});v->addWidget(results,1);
        row=new QHBoxLayout;button("Copy selected link",row,[this]{int i=results->currentRow();if(i>=0&&results->item(i,0))QApplication::clipboard()->setText(results->item(i,0)->data(Qt::UserRole).toString());});row->addStretch();
        auto *resultAction=button("Download selected",row,[this]{chooseResult();},true);resultAction->setEnabled(false);v->addLayout(row);
        connect(results,&QTableWidget::itemSelectionChanged,this,[this,resultAction]{
            auto *item=results->item(results->currentRow(),0);resultAction->setEnabled(item!=nullptr);
            resultAction->setText(item&&item->data(Qt::UserRole+1).toString()=="rss-link"?"Copy article link":"Download selected");
        });
        darkelf::actions::bindRows(results,[this](darkelf::actions::Menu &menu,int i){
            const auto *item=results->item(i,0);if(!item)return;
            const auto url=item->data(Qt::UserRole).toString();
            if(item->data(Qt::UserRole+1).toString()=="rss-link")
                menu.add("Download PDF",[this]{downloadArticle(results);});
            else menu.add("Download selected",[this]{chooseResult();});
            menu.copy("Copy link",url);
            darkelf::actions::fileActions(menu,results,darkelf::actions::files.value(QUrl(url).toString()));
            darkelf::actions::hideResult(menu,results,i);
        });
        connect(results,&QTableWidget::cellDoubleClicked,this,[this](int,int){chooseResult();});connect(term,&QLineEdit::returnPressed,this,[this]{search();});
        // These two destinations use the same search engine but select dedicated catalogues.
        connect(scope,&QComboBox::currentIndexChanged,this,[this](int){
            const auto key=scope->currentData().toString();
            searchHeading->setText(key=="0"?"Offline Wikipedia / ZIM":key=="linux"?"Linux Distributions":key=="rss"||key.startsWith("feed:")?"RSS search":"Torrent Search");
            if(active)stopSearch();
            seen.clear();results->setRowCount(0);searchStatus->setText("Enter a search term or * to browse a catalogue.");
        });
        // DARKELF_DEDICATED_SEARCH_V1
        [[maybe_unused]] auto *wikiPage=page("Offline Wikipedia",&v);
        auto *wikiModes=new QHBoxLayout;
        auto *articlesMode=new QPushButton("Wikipedia Articles");
        auto *archivesMode=new QPushButton("ZIM Archives");
        articlesMode->setObjectName("primary");
        wikiModes->addWidget(articlesMode);wikiModes->addWidget(archivesMode);wikiModes->addStretch();v->addLayout(wikiModes);
#ifdef DARKELF_ZIM_READER
        auto *localReader=new QPushButton("Downloaded ZIMs");
        localReader->setToolTip("Read a local ZIM archive and search offline");
        wikiModes->addWidget(localReader);
        connect(localReader,&QPushButton::clicked,this,[this,wikiPage]{
            darkelf::offline::showDownloads(wikiPage,folder);
        });
#endif
        auto *wikiViews=new QStackedWidget;v->addWidget(wikiViews,1);
        wikiViews->addWidget(new darkelf::searchui::WikiArticles([this]{return folder;}));
        QList<darkelf::searchui::Endpoint> zimSources,linuxSources;
        for(const auto &p:catalogs){
            darkelf::searchui::Endpoint endpoint{p.name,p.endpoint,p.kind};
            if(p.kind=="zim")zimSources.append(endpoint);
            else if(p.kind=="torrent")linuxSources.append(endpoint);
        }
        auto *zimView=new QWidget;auto *zimLayout=new QVBoxLayout(zimView);zimLayout->setContentsMargins(0,0,0,0);
        auto catalogueDownload=[this](QUrl url,QString name,QString kind,darkelf::searchui::TransferNotice notice){
            if(kind=="zim")return download(url,name,false,true,false,notice);
            addLink(url.toString(QUrl::FullyEncoded));
            return true;
        };
        auto *zimPanel=new darkelf::searchui::CataloguePanel(zimSources,true,catalogueDownload);
#ifdef DARKELF_ZIM_READER
        zimPanel->setReader([this](QString name){return darkelf::offline::findLocal(folder,name);},
                            [wikiPage](QString path){darkelf::offline::showReader(wikiPage,path);});
#endif
        zimLayout->addWidget(zimPanel,1);
        wikiViews->addWidget(zimView);
        auto wikiMode=[wikiViews,articlesMode,archivesMode](int index){
            wikiViews->setCurrentIndex(index);
            articlesMode->setObjectName(index==0?"primary":"");
            archivesMode->setObjectName(index==1?"primary":"");
            for(auto *b:{articlesMode,archivesMode}){b->style()->unpolish(b);b->style()->polish(b);b->update();}
        };
        connect(articlesMode,&QPushButton::clicked,this,[wikiMode]{wikiMode(0);});
        connect(archivesMode,&QPushButton::clicked,this,[wikiMode]{wikiMode(1);});
        page("Linux Distributions",&v);
        v->addWidget(new darkelf::searchui::CataloguePanel(linuxSources,false,catalogueDownload),1);
        page("Direct Downloads",&v);row=new QHBoxLayout;directUrl=new QLineEdit;directUrl->setPlaceholderText("HTTPS file URL (ZIM, PDF, EPUB, comics, video)");row->addWidget(directUrl,1);button("Save file",row,[this]{download(QUrl(directUrl->text().trimmed(),QUrl::StrictMode));},true);v->addLayout(row);
        directStatus=new QLabel("Downloads save automatically to the destination in Settings.");auto *historyRow=new QHBoxLayout;
        auto *clearFinished=new QPushButton("Clear finished");
        historyRow->addWidget(directStatus,1);historyRow->addWidget(clearFinished);v->addLayout(historyRow);
        jobs=table({"File","Status","Progress","Destination","Speed","ETA"});v->addWidget(jobs,1);
        darkelf::history::attach(jobs,directStatus,clearFinished);
#ifdef DARKELF_ZIM_READER
        connect(jobs,&QTableWidget::cellDoubleClicked,this,[this](int row,int){
            const auto *state=jobs->item(row,1);
            const auto *dest=jobs->item(row,3);
            if(!state || !dest || !darkelf::offline::isZim(dest->text()))return;
            if(state->text()=="Complete")darkelf::offline::showReader(this,dest->text());
            else directStatus->setText("Only completed ZIM downloads can be opened.");
        });
#endif
        page("Search Providers",&v);providers=table({"Provider","Implementation","Source","Status"});v->addWidget(providers,1);
        providerStatus=new QLabel("Native torrent catalogues are ready on first launch. Optional external providers run from local app storage; import only trusted scripts.");providerStatus->setWordWrap(true);v->addWidget(providerStatus);
        auto *pluginPath=new QLineEdit;pluginPath->setPlaceholderText("Optional existing plugin directory or .py file");v->addWidget(pluginPath);
        auto *trust=new QCheckBox("I trust the local Python plugins (they run with my account permissions).");v->addWidget(trust);
        row=new QHBoxLayout;auto *bulk=button("Register all detected",row,[this,pluginPath]{importPlugins(pluginPath->text());},true);bulk->setEnabled(false);
        auto *retry=button("Retry local copies",row,[this]{
            if(active){providerStatus->setText("Stop the current search before relocating providers.");return;}
            const auto failed=migrateProviders();fillProviders();
            providerStatus->setText(QString("%1 providers still need a local copy. Originals are unchanged.").arg(failed));
        });retry->setEnabled(false);
        connect(trust,&QCheckBox::toggled,bulk,&QPushButton::setEnabled);
        connect(trust,&QCheckBox::toggled,retry,&QPushButton::setEnabled);
        button("Enable / disable",row,[this]{
            int i=providers->currentRow()-catalogs.size();if(i>=0&&i<plugins.size()){
                auto p=plugins.at(i);if(disabledPlugins.contains(p))disabledPlugins.removeAll(p);else disabledPlugins.append(p);
                settings.setValue("disabledPlugins",disabledPlugins);fillProviders();
            }
        });
        button("Remove provider",row,[this]{
            int i=providers->currentRow()-catalogs.size();if(i>=0&&i<plugins.size()){
                disabledPlugins.removeAll(plugins.at(i));plugins.removeAt(i);settings.setValue("disabledPlugins",disabledPlugins);settings.setValue("plugins",plugins);fillProviders();
            }
        });button("Clear cooldowns",row,[this]{cooldown.clear();providerIssue.clear();fillProviders();appendLogMessage("Provider cooldowns cleared. Select a provider for a manual retry.");});row->addStretch();v->addLayout(row);fillProviders();
        page("Settings",&v);
        auto *settingsScroll=new QScrollArea;
        appearanceScroll=settingsScroll;
        settingsScroll->setWidgetResizable(true);
        settingsScroll->setFrameShape(QFrame::NoFrame);
        auto *settingsBody=new QWidget;
        auto *settingsOuter=new QHBoxLayout(settingsBody);
        settingsOuter->setContentsMargins(0,0,12,0);
        auto *settingsContent=new QWidget;
        settingsContent->setMaximumWidth(920);
        auto *settingsCards=new QVBoxLayout(settingsContent);
        settingsCards->setContentsMargins(0,0,0,0);settingsCards->setSpacing(12);
        settingsOuter->addWidget(settingsContent,1);settingsOuter->addStretch();
        settingsScroll->setWidget(settingsBody);
        v->addWidget(settingsScroll,1);
        auto *form=darkelf::settingsForm(settingsCards,"Appearance");
        // Same 2x5 palette as Shadow, scaled to 32px for this workspace.
        auto *accentPicker=new QWidget;
        accentPicker->setObjectName("accentPicker");
        accentPicker->setAutoFillBackground(false);
        accentPicker->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Preferred);
        auto *accentLayout=new QVBoxLayout(accentPicker);
        accentLayout->setContentsMargins(0,0,0,0);accentLayout->setSpacing(6);
        auto *colorGrid=new QGridLayout;
        colorGrid->setHorizontalSpacing(8);colorGrid->setVerticalSpacing(8);
        auto *colorGroup=new QButtonGroup(accentPicker);colorGroup->setExclusive(true);
        const auto selectedId=QString::fromLatin1(darkelf::accentPreset(settings.value("Appearance/Accent","violet").toString()).id);
        int colorIndex=0;
        for(const auto &preset:darkelf::accents){
            const QString id=QString::fromLatin1(preset.id);
            auto *swatch=new darkelf::AccentCircle(QColor(darkelf::accentHex(id)),accentPicker);
            swatch->setAccessibleName(QString::fromLatin1(preset.name));
            swatch->setToolTip(QString::fromLatin1(preset.name)+" · "+darkelf::accentHex(id));
            colorGroup->addButton(swatch,colorIndex);
            swatch->setChecked(id==selectedId);
            colorGrid->addWidget(swatch,colorIndex/5,colorIndex%5,Qt::AlignCenter);
            ++colorIndex;
            connect(swatch,&QAbstractButton::clicked,this,[this,id]{
                if(settings.value("Appearance/Accent","violet").toString()==id)return;
                settings.setValue("Appearance/Accent",id);settings.sync();
#ifdef Q_OS_MACOS
                darkelfWindowChrome(this,darkelf::chromeColor(id));
#endif
                darkelf::applyAccent(*qApp,id);
                nav->updateIcons(id);
#ifdef Q_OS_MACOS
                darkelfBtAppMenu_accent(darkelf::accentHex(id).toUtf8().constData());
#endif
            });
        }
        accentLayout->addLayout(colorGrid);
        form->addRow("Accent Color",accentPicker);
        form=darkelf::settingsForm(settingsCards,"Download Location");
        auto *path=new QLineEdit(folder);
        row=new QHBoxLayout;row->addWidget(path,1);button("Apply",row,[this,path]{auto d=path->text().trimmed();if(QDir::isAbsolutePath(d)&&QDir().mkpath(d)&&QFileInfo(d).isWritable()){folder=d;settings.setValue("folder",d);appendLogMessage("Download folder: "+d);}else appendLogMessage("Enter a writable absolute folder path.");});form->addRow("Download folder",row);
        row=new QHBoxLayout;button("Use Downloads",row,[this,path]{
            const auto d=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if(d.isEmpty()||!QDir().mkpath(d)){appendLogMessage("Cannot access the Downloads folder.");return;}
            folder=d;path->setText(d);settings.setValue("folder",d);settings.sync();appendLogMessage("Download folder: "+d);
        });row->addStretch();form->addRow("Automatic destination",row);
        auto *downloadNote=darkelf::panelNote("New downloads use this folder automatically. Existing transfers retain their original location.");downloadNote->setWordWrap(true);form->addRow(downloadNote);
        form=darkelf::settingsForm(settingsCards,"Search Plugins");
        auto *py=new QLineEdit(python);form->addRow("Python plugin runner",py);connect(py,&QLineEdit::editingFinished,this,[this,py]{python=py->text().trimmed();settings.setValue("python",python);});
        form=darkelf::settingsForm(settingsCards,"Bandwidth");
        auto *down=new QSpinBox;down->setRange(0,100000);down->setSuffix(" KiB/s");down->setSpecialValueText("Unlimited");down->setValue(settings.value("down",0).toInt());
        auto *up=new QSpinBox;up->setRange(0,100000);up->setSuffix(" KiB/s");up->setSpecialValueText("Unlimited");up->setValue(settings.value("up",0).toInt());
        down->setMaximumWidth(250);up->setMaximumWidth(250);
        form->addRow("Download limit",down);form->addRow("Upload limit",up);
        auto limits=[this,up,down]{lt::settings_pack p;p.set_int(lt::settings_pack::download_rate_limit,down->value()*1024);p.set_int(lt::settings_pack::upload_rate_limit,up->value()*1024);engine.apply_settings(p);settings.setValue("up",up->value());settings.setValue("down",down->value());};
        connect(up,&QSpinBox::valueChanged,this,[limits](int){limits();});connect(down,&QSpinBox::valueChanged,this,[limits](int){limits();});limits();
        form=darkelf::settingsForm(settingsCards,"Network & Privacy");
        auto *encryption=new darkelf::ComboBox;
        encryption->addItem("Compatible — prefer encrypted peers",false);
        encryption->addItem("Strict — require peer encryption",true);
        encryption->setCurrentIndex(settings.value("strictPeerEncryption",false).toBool()?1:0);
        encryption->setMaximumWidth(470);
        form->addRow("Peer protocol",encryption);
        auto *encNote=darkelf::panelNote("Legacy BitTorrent protocol encryption, not anonymity or file encryption. Strict mode can reduce peer availability; restart to apply.");
        encNote->setWordWrap(true);form->addRow(encNote);
        connect(encryption,&QComboBox::currentIndexChanged,this,[this,encryption](int){
            settings.setValue("strictPeerEncryption",encryption->currentData().toBool());
            statusBar()->showMessage("Peer encryption policy saved. Restart to apply.",8000);
        });
        auto *localDiscovery=new QCheckBox("Enable local peer discovery (LAN)");
        localDiscovery->setChecked(settings.value("localPeerDiscovery",false).toBool());
        form->addRow("Local network",localDiscovery);
        auto *localNote=darkelf::panelNote("Off by default. Enable only to discover peers on a trusted local network. Restart to apply. Internet peer discovery remains available.");
        localNote->setWordWrap(true);form->addRow(localNote);
        connect(localDiscovery,&QCheckBox::toggled,this,[this](bool enabled){
            settings.setValue("localPeerDiscovery",enabled);settings.sync();
            statusBar()->showMessage("Local peer discovery policy saved. Restart to apply.",8000);
        });
        auto *logging=new QCheckBox("Keep execution log during this session");
        logging->setChecked(settings.value("sessionLogging",true).toBool());form->addRow("Session privacy",logging);
        connect(logging,&QCheckBox::toggled,this,[this](bool enabled){
            settings.setValue("sessionLogging",enabled);
            if(!enabled&&logView){logView->clear();statusBar()->clearMessage();}
        });
        auto *privacyNote=darkelf::panelNote("Execution logs are memory-only and cleared on exit. Transfer queue and preferences remain saved.");
        privacyNote->setWordWrap(true);form->addRow(privacyNote);
        settingsCards->addStretch();
        v->addStretch();page("Execution Log",&v);
        row=new QHBoxLayout;auto *sessionNotice=new QLabel("Session only · automatically cleared on exit");row->addWidget(sessionNotice,1);
        button("Clear log",row,[this]{logView->clear();statusBar()->clearMessage();});v->addLayout(row);
        logView=new QTextEdit;logView->setReadOnly(true);logView->document()->setMaximumBlockCount(1000);v->addWidget(logView,1);
        page("RSS Feeds",&v);
        rssTabs=new QTabWidget;v->addWidget(rssTabs,1);
        auto *discover=new QWidget;auto *dv=new QVBoxLayout(discover);dv->setContentsMargins(12,12,12,12);dv->setSpacing(10);
        rssTabs->addTab(discover,"Discover feeds");
        row=new QHBoxLayout;rssFilter=new QLineEdit;rssFilter->setPlaceholderText("Find publishers, topics or feed links");rssFilter->setClearButtonEnabled(true);row->addWidget(rssFilter,1);
        rssCategory=new darkelf::ComboBox;rssCategory->addItem("All categories",QString());
        QStringList cats;for(const auto &entry:darkelf::rss::directory){const auto c=directoryText(entry.category);if(!cats.contains(c))cats.append(c);}cats.sort();
        for(const auto &c:cats)rssCategory->addItem(c,c);
        row->addWidget(rssCategory);
        dv->addLayout(row);
        rssDirectory=table({"Feed","Category","Subscription"});rssDirectory->setColumnWidth(1,165);rssDirectory->setColumnWidth(2,120);dv->addWidget(rssDirectory,1);
        rssDirectoryStatus=new QLabel;dv->addWidget(rssDirectoryStatus);
        row=new QHBoxLayout;
        auto *sub=button("Subscribe",row,[this]{subscribe(selectedFeed(rssDirectory));},true);
        auto *preview=button("Preview feed",row,[this]{auto url=selectedFeed(rssDirectory);if(!url.isEmpty())openFeeds(url);});
        auto *copyFeed=button("Copy feed URL",row,[this]{auto url=selectedFeed(rssDirectory);if(!url.isEmpty())QApplication::clipboard()->setText(url);});
        row->addStretch();button("Add starter feeds",row,[this]{addStarterFeeds();});dv->addLayout(row);
        auto selection=[this,sub,preview,copyFeed]{auto url=selectedFeed(rssDirectory);sub->setEnabled(!url.isEmpty()&&!rssFeeds.contains(url));preview->setEnabled(!url.isEmpty());copyFeed->setEnabled(!url.isEmpty());};
        connect(rssDirectory,&QTableWidget::itemSelectionChanged,this,selection);
        connect(rssFilter,&QLineEdit::textChanged,this,[this,selection]{refreshDirectory();selection();});
        connect(rssCategory,&QComboBox::currentIndexChanged,this,[this,selection]{refreshDirectory();selection();});
        darkelf::actions::bindRows(rssDirectory,[=](darkelf::actions::Menu &m,int){m.button(preview);m.button(sub);m.button(copyFeed);});
        connect(rssDirectory,&QTableWidget::cellDoubleClicked,this,[this](int,int){auto url=selectedFeed(rssDirectory);if(!url.isEmpty())openFeeds(url);});
        auto *saved=new QWidget;auto *sv=new QVBoxLayout(saved);sv->setContentsMargins(12,12,12,12);sv->setSpacing(10);rssTabs->addTab(saved,"My subscriptions");
        auto *rssUrl=new QLineEdit;rssUrl->setPlaceholderText("Add another HTTPS RSS / Atom feed URL");
        row=new QHBoxLayout;row->addWidget(rssUrl,1);button("Add subscription",row,[this,rssUrl]{addFeed(rssUrl);},true);sv->addLayout(row);
        connect(rssUrl,&QLineEdit::returnPressed,this,[this,rssUrl]{addFeed(rssUrl);});
        rssList=table({"Saved feed","Publisher domain"});rssList->setColumnWidth(1,220);sv->addWidget(rssList,1);
        rssSavedStatus=new QLabel;rssSavedStatus->setWordWrap(true);sv->addWidget(rssSavedStatus);
        row=new QHBoxLayout;
        auto *readSelected=button("Read selected",row,[this]{auto url=selectedFeed(rssList);if(!url.isEmpty())openFeeds(url);},true);
        button("Read all saved feeds",row,[this]{openFeeds({});});
        auto *removeFeed=button("Unsubscribe",row,[this]{auto url=selectedFeed(rssList);if(url.isEmpty())return;if(active)stopSearch();rssFeeds.removeAll(url);if(previewFeed==url)previewFeed.clear();settings.setValue("rssFeeds",rssFeeds);settings.sync();refreshFeedList();fillProviders();});
        sv->addLayout(row);
        auto savedSelection=[this,readSelected,removeFeed]{bool has=!selectedFeed(rssList).isEmpty();readSelected->setEnabled(has);removeFeed->setEnabled(has);};
        connect(rssList,&QTableWidget::itemSelectionChanged,this,savedSelection);
        darkelf::actions::bindRows(rssList,[this,readSelected,removeFeed](darkelf::actions::Menu &m,int){
            m.button(readSelected);m.copy("Copy feed URL",selectedFeed(rssList));m.button(removeFeed);
        });
        connect(rssList,&QTableWidget::cellDoubleClicked,this,[this](int,int){auto url=selectedFeed(rssList);if(!url.isEmpty())openFeeds(url);});
        auto *articles=new QWidget;auto *av=new QVBoxLayout(articles);av->setContentsMargins(12,12,12,12);av->setSpacing(10);rssTabs->addTab(articles,"Articles");
        row=new QHBoxLayout;rssScope=new darkelf::ComboBox;rssScope->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);rssScope->setMinimumContentsLength(16);row->addWidget(rssScope,1);
        rssQuery=new QLineEdit;rssQuery->setPlaceholderText("Search titles and summaries (blank = latest)");row->addWidget(rssQuery,2);
        rssReadButton=button("Search / refresh",row,[this]{readFeeds();},true);av->addLayout(row);
        connect(rssQuery,&QLineEdit::returnPressed,this,[this]{readFeeds();});
        rssStatus=new QLabel("Choose a feed and refresh to read its latest articles.");rssStatus->setWordWrap(true);av->addWidget(rssStatus);
        rssArticles=table({"Title","Date / size","Feed","Type"});rssArticles->setColumnWidth(1,120);rssArticles->setColumnWidth(2,180);rssArticles->setColumnWidth(3,88);av->addWidget(rssArticles,1);
        rssArticlePreview=new QTextEdit;rssArticlePreview->setReadOnly(true);rssArticlePreview->setPlaceholderText("Select an article to read its feed summary here.");rssArticlePreview->setMaximumHeight(120);av->addWidget(rssArticlePreview);
        row=new QHBoxLayout;
        auto *copyArticle=button("Copy link",row,[this]{auto *item=rssArticles->item(rssArticles->currentRow(),0);if(item)QApplication::clipboard()->setText(item->data(Qt::UserRole).toString());});
        auto *articleAction=button("Download PDF",row,[this]{downloadArticle();},true);
        articleProgress=new QLabel;
        row->addWidget(articleProgress);
        darkelf::actions::bindRows(rssArticles,[this,articleAction,copyArticle](darkelf::actions::Menu &m,int articleRow){
            m.button(articleAction);m.button(copyArticle);
            const auto key=QUrl(rssArticles->item(articleRow,0)->data(Qt::UserRole).toString()).toString();
            darkelf::actions::fileActions(m,rssArticles,darkelf::actions::files.value(key));
            darkelf::actions::hideResult(m,rssArticles,articleRow);
        });
        connect(rssArticles,&QTableWidget::cellDoubleClicked,this,[articleAction](int,int){articleAction->click();});
        row->addStretch();
        auto *savePreview=rssSavePreview=button("Subscribe to feed",row,[this]{subscribe(rssScope->currentData().toString());});
        av->addLayout(row);
        auto articleSelection=[this,copyArticle,articleAction]{auto *item=rssArticles->item(rssArticles->currentRow(),0);copyArticle->setEnabled(item);articleAction->setEnabled(item);rssArticlePreview->setPlainText(item?item->text()+"\n\n"+item->data(Qt::UserRole+2).toString():QString());articleAction->setText(item&&item->data(Qt::UserRole+1).toString()=="torrent"?"Download torrent":"Download PDF");};
        connect(rssArticles,&QTableWidget::itemSelectionChanged,this,articleSelection);
        connect(rssScope,&QComboBox::currentIndexChanged,this,[this,savePreview](int){if(active&&rssMode)stopSearch();rssArticles->setRowCount(0);rssStatus->setText("Search or refresh this feed to load articles.");auto url=rssScope->currentData().toString();savePreview->setEnabled(!url.isEmpty()&&!rssFeeds.contains(url));});
        connect(rssTabs,&QTabWidget::currentChanged,this,[this,savePreview](int){auto url=rssScope->currentData().toString();savePreview->setEnabled(!url.isEmpty()&&!rssFeeds.contains(url));});
        refreshFeedList();selection();savedSelection();articleSelection();savePreview->setEnabled(false);
        page("Books and Comics",&v);mediaPage(v,booksPanel,false);
        page("PDF Documents",&v);mediaPage(v,pdfPanel,false,true);
        page("Video and YouTube",&v);mediaPage(v,videoPanel,true);
        page("Create Torrent",&v);auto *creationForm=new QFormLayout;v->addLayout(creationForm);
        auto *source=new QLineEdit;source->setPlaceholderText("Absolute path to a file or folder you want to share");
        auto *tracker=new QLineEdit;tracker->setPlaceholderText("Optional HTTPS, HTTP or UDP tracker");
        auto *dest=new QLineEdit;dest->setPlaceholderText("Optional absolute .torrent path; defaults to Downloads");
        creationForm->addRow("Source",source);creationForm->addRow("Tracker",tracker);creationForm->addRow("Output",dest);
        row=new QHBoxLayout;button("Create Torrent",row,[this,source,tracker,dest]{createTorrent(source->text(),tracker->text(),dest->text());},true);row->addStretch();v->addLayout(row);v->addStretch();
        page("OSINT Research",&v);v->addWidget(new darkelf::OsintPanel,1);
        page("About",&v);
        auto *aboutScroll=new QScrollArea;
        aboutScroll->setWidgetResizable(true);aboutScroll->setFrameShape(QFrame::NoFrame);
        auto *aboutBody=new QWidget;
        auto *aboutOuter=new QHBoxLayout(aboutBody);
        aboutOuter->setContentsMargins(0,0,12,0);
        auto *aboutContent=new QWidget;aboutContent->setMaximumWidth(920);
        auto *aboutCards=new QVBoxLayout(aboutContent);
        aboutCards->setContentsMargins(0,0,0,0);aboutCards->setSpacing(12);
        aboutOuter->addWidget(aboutContent,1);aboutOuter->addStretch();
        aboutScroll->setWidget(aboutBody);v->addWidget(aboutScroll,1);

        auto *hero=darkelf::panelCard(aboutCards,QString(),true);
        auto *heroRow=new QHBoxLayout;heroRow->setSpacing(18);
        QIcon brandIcon=QApplication::windowIcon();
        if(brandIcon.isNull())brandIcon=QIcon(":/branding/application.png");
        if(!brandIcon.isNull()){
            auto *logo=new QLabel;
            logo->setFixedSize(84,84);logo->setAlignment(Qt::AlignCenter);
            logo->setPixmap(brandIcon.pixmap(QSize(80,80),devicePixelRatioF()));
            heroRow->addWidget(logo,0,Qt::AlignVCenter);
        }
        auto *brandText=new QVBoxLayout;brandText->setSpacing(5);
        auto *product=new QLabel("Darkelf BitTorrent");product->setObjectName("aboutProduct");
        brandText->addWidget(product);
        auto *version=new QLabel("Version "+QCoreApplication::applicationVersion());
        version->setObjectName("aboutVersion");brandText->addWidget(version,0,Qt::AlignLeft);
        brandText->addWidget(darkelf::panelNote("Independent native BitTorrent and download client."));
        brandText->addWidget(darkelf::panelNote("Darkelf Labs · Dr. Kevin Moore"));
        heroRow->addLayout(brandText,1);hero->addLayout(heroRow);

        auto *runtime=darkelf::settingsForm(aboutCards,"Runtime",true);
        runtime->addRow("Application",darkelf::runtimeValue(QCoreApplication::applicationVersion()));
        runtime->addRow("Qt",darkelf::runtimeValue(QString::fromLatin1(qVersion())));
        runtime->addRow("libtorrent",darkelf::runtimeValue(QString::fromLatin1(lt::version())));
        runtime->addRow("Architecture",darkelf::runtimeValue(QSysInfo::currentCpuArchitecture()));
        runtime->addRow("Platform",darkelf::runtimeValue(QSysInfo::prettyProductName()));
        auto *license=darkelf::panelCard(aboutCards,"License & Attribution",true);
        license->addWidget(darkelf::panelNote("Application source: LGPL-3.0-only. Third-party dependencies retain their respective licenses."));
        auto *aboutLinks=new QHBoxLayout;
        button("License",aboutLinks,[]{QDesktopServices::openUrl(QUrl("https://github.com/Darkelf-Labs/Darkelf-BitTorrent/blob/main/LICENSE"));});
        button("Third-party Notices",aboutLinks,[]{QDesktopServices::openUrl(QUrl("https://github.com/Darkelf-Labs/Darkelf-BitTorrent/blob/main/THIRD_PARTY_NOTICES.md"));});
        button("GitHub Repository",aboutLinks,[]{QDesktopServices::openUrl(QUrl("https://github.com/Darkelf-Labs/Darkelf-BitTorrent"));});
        aboutLinks->addStretch();license->addLayout(aboutLinks);
        aboutCards->addStretch();

        darkelf::searchui::adjustable(results);
        connect(nav,&QListWidget::currentRowChanged,this,[this](int navigationRow){
            const int index=nav->pageAt(navigationRow);
            if(index<0)return;
            pages->setCurrentIndex(index);
            if(index==1){if(active)stopSearch();rssMode=false;scope->setCurrentIndex(scope->findData("external"));category->setCurrentIndex(0);searchHeading->setText("Torrent Search");}
        });nav->selectPage(0);
    }
public:
    void appMenuAction(int action) {
        if(action==6){close();return;}
        if(action==5){QDesktopServices::openUrl(QUrl("https://github.com/Darkelf-Labs/Darkelf-BitTorrent"));return;}
        if(action==1||action==2||action==3){
            if(isMinimized())showNormal();
            else if(!isVisible())show();
            raise();activateWindow();
            nav->selectPage(action==2?6:14);
            if(action==2)QTimer::singleShot(0,this,[this]{
                if(appearanceScroll)appearanceScroll->verticalScrollBar()->setValue(0);
            });
        }
    }
    Window()
        : storage(QStandardPaths::writableLocation(
              QStandardPaths::AppDataLocation)) {
        QDir().mkpath(storage+"/metadata");
        folder=settings.value("folder",QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
        python=settings.value("python",QStandardPaths::findExecutable("python3")).toString();if(python.isEmpty())python="python3";
        plugins=settings.value("plugins").toStringList();plugins.removeIf([](const QString &p){return QFileInfo(p).baseName().contains("jackett",Qt::CaseInsensitive);});
        disabledPlugins=settings.value("disabledPlugins").toStringList();
        // One migration attempt for previously trusted registrations. Failures stay listed
        // but are not executed from their protected source location.
        if(!settings.value("managedProviderMigrationV1",false).toBool())migrateProviders();
        rssFeeds=settings.value("rssFeeds").toStringList();rssFeeds.removeIf([](const QString &f){return !https(QUrl(f,QUrl::StrictMode));});rssFeeds.removeDuplicates();
        resize(1280,800);setMinimumSize(960,570);setWindowTitle("Darkelf BitTorrent");
        build();loading=true;
        const auto entries=QJsonDocument::fromJson(settings.value("transfers").toByteArray()).array();
        for(auto entry:entries){auto o=entry.toObject();addSource(o.value("source").toString(),o.value("folder").toString(folder),o.value("paused").toBool());}
        loading=false;
        auto *timer=new QTimer(this);connect(timer,&QTimer::timeout,this,[this]{refresh();});timer->start(1000);
        appendLogMessage("Native libtorrent session ready. Download folder: "+folder);
        int missingCopies=0;for(const auto &p:plugins)if(!isManagedPlugin(p))++missingCopies;
        if(missingCopies)appendLogMessage(QString("%1 providers need a local copy. Use Search providers to retry.").arg(missingCopies));
    }
    ~Window() override {
        ++generation;
        for(auto *t:creators){disconnect(t,nullptr,this,nullptr);t->wait();}
        const auto running=processes;
        for(auto *p:running){disconnect(p,nullptr,this,nullptr);p->kill();p->waitForFinished(1500);}
        for(auto *r:network.findChildren<QNetworkReply*>()){disconnect(r,nullptr,this,nullptr);r->abort();}
        saveQueue();
        if(logView)logView->clear();
        statusBar()->clearMessage();
    }
};
#ifdef Q_OS_MACOS
static QPointer<Window> darkelfMenuWindow;
static void darkelfMenuDispatch(int action) {
    if(darkelfMenuWindow)
        QTimer::singleShot(0,darkelfMenuWindow.data(),[action]{
            if(darkelfMenuWindow)darkelfMenuWindow->appMenuAction(action);
        });
}
#endif
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/branding/application.png")));
    app.setApplicationName("Darkelf BitTorrent");app.setOrganizationName("Darkelf Labs");
    app.setOrganizationDomain("darkelflabs.org");app.setApplicationVersion("0.1.9");
    QApplication::setStyle("Fusion");
    const auto storage=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);QDir().mkpath(storage);
    QLockFile lock(storage+"/instance.lock");if(!lock.tryLock(100)){QMessageBox::information(nullptr,"Darkelf BitTorrent","Another Darkelf instance is running.");return 1;}
    darkelf::accentBaseStyle()=QString::fromUtf8(R"(
        QWidget { background:#09090c;color:#eeeaf3;font-size:14px; }
        QWidget#mainSurface,QWidget#workspace { background:#09090c; }
        QWidget#topbar { background:#000000;border-bottom:1px solid #33243f; }
        QWidget#rail { background:#100d15;border-right:1px solid #33243f; }
        QLabel,QCheckBox { background:transparent; }
        QLabel#brand { font-size:19px;font-weight:700;color:#f7f0ff; }
        QLabel#heading { font-size:27px;font-weight:700;color:#f7f0ff; }
        QListWidget#navigation { background:transparent;border:0;outline:none; }
        QListWidget#navigation::item { padding:8px 10px;margin:1px 0;border-radius:6px; }
        QListWidget#navigation::item:selected { background:#382447;color:#e6c5ff; }
        QListWidget#navigation::item:hover { background:#24192e; }
        QPushButton,QComboBox,QLineEdit,QSpinBox { background:#19141f;border:1px solid #493657;border-radius:7px;padding:8px 12px;min-height:20px; }
        QPushButton:hover { background:#33223f;border-color:#9e63cc; }
        QPushButton#primary { background:#8550b4;color:white;font-weight:600;border-color:#b37be3; }
        QPushButton#primary:hover { background:#9e64ca; }
        QPushButton:disabled { color:#82748c;background:#18131d;border-color:#292330; }
        QCheckBox::indicator { width:16px;height:16px;border:1px solid #80629a;border-radius:3px;background:#17111e; }
        QCheckBox::indicator:checked { background:#9258c7;border:2px solid #d8b6fa; }
        QLineEdit:focus,QComboBox:focus,QSpinBox:focus { border:1px solid #b27cde; }
        QComboBox QAbstractItemView,QMenu { background:#1a1520;color:#eeeaf3;selection-background-color:#503168;selection-color:white; }
        QTabWidget::pane { border:1px solid #33283e;border-radius:7px;top:-1px; }
        QTabBar::tab { background:#17121d;color:#cdb9df;border:1px solid #33283e;padding:9px 16px;margin-right:4px;border-top-left-radius:7px;border-top-right-radius:7px; }
        QTabBar::tab:selected { background:#382447;color:#f4e5ff;border-color:#9d67c2; }
        QTabBar::tab:hover { background:#2b1d37; }
        QTableWidget { background:#111015;alternate-background-color:#16131b;border:1px solid #33283e;border-radius:8px;gridline-color:#42354e;selection-background-color:#4b2f61;selection-color:#fff; }
        QHeaderView::section { background:#21182b;color:#d6b9f2;padding:9px;border:0;border-bottom:1px solid #493357; }
        QHeaderView::section:horizontal { border-right:1px solid #42354e; }
        QHeaderView::section:horizontal:last,QHeaderView::section:horizontal:only-one { border-right:0; }
        QTextEdit { background:#111015;border:1px solid #3a2c45;border-radius:7px;padding:8px; }
        QScrollBar:vertical { background:#151119;width:12px; }
        QScrollBar::handle:vertical { background:#74508e;border-radius:5px;min-height:28px; }
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical { height:0px; }
        QStatusBar { background:#110d16;color:#cfb2e4;border-top:1px solid #33243f; }
        QScrollBar:horizontal { background:#151119;height:10px; }
        QScrollBar::handle:horizontal { background:#74508e;border-radius:5px;min-width:28px; }
        QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal { width:0px; }
    )");
    {
        QSettings preferences;
        if(!preferences.value("Appearance/VioletDefaultV1",false).toBool()){
            const auto prior=preferences.value("Appearance/Accent").toString();
            if(prior.isEmpty() || prior==QStringLiteral("purple"))
                preferences.setValue("Appearance/Accent",QStringLiteral("violet"));
            preferences.setValue("Appearance/VioletDefaultV1",true);
            preferences.sync();
        }
    }
    darkelf::applyAccent(app,QSettings().value("Appearance/Accent","violet").toString());
    Window w;w.show();
#ifdef Q_OS_MACOS
    darkelfWindowChrome(&w,darkelf::chromeColor(QSettings().value("Appearance/Accent","violet").toString()));
    darkelfMenuWindow=&w;
    const auto installMenu=[&w]{
        if(!darkelfMenuWindow)return;
        const auto id=QSettings().value("Appearance/Accent","violet").toString();
        darkelfWindowChrome(&w,darkelf::chromeColor(id));
        darkelfBtAppMenu_accent(darkelf::accentHex(id).toUtf8().constData());
        const bool nativeReady=darkelfBtAppMenu_install(darkelfMenuDispatch)!=0;
        if(auto *fallback=w.findChild<QPushButton*>("darkelfFallbackMenu"))fallback->setVisible(!nativeReady);
    };
    QTimer::singleShot(0,&w,installMenu);
    QObject::connect(&app,&QGuiApplication::focusWindowChanged,&w,[&w,installMenu](QWindow*){
        QTimer::singleShot(0,&w,installMenu);
    });
    QObject::connect(&app,&QCoreApplication::aboutToQuit,&w,[]{
        darkelfMenuWindow.clear();darkelfBtAppMenu_uninstall();
    });
#endif
    if(app.arguments().contains("--smoke"))QTimer::singleShot(1500,&app,&QCoreApplication::quit);
    return app.exec();
}
