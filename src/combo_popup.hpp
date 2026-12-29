// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QtWidgets>
#include <QPainterPath>
#include <QScreen>
#include <QPointer>
#include <QMouseEvent>
#include <QKeyEvent>
#include <functional>
#include "accent_theme.hpp"

namespace darkelf {

inline QColor comboShade(const char *hex) {
    return accentTint(QColor(QString::fromLatin1(hex)),
                      qApp->property("darkelfAccentId").toString());
}

// All pixels, including the arrow, are drawn together. No native subcontrol
// can cover the right-hand rounded corners.
class ComboRow final : public QStyledItemDelegate {
public:
    explicit ComboRow(QObject *parent) : QStyledItemDelegate(parent) {}
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        auto size=QStyledItemDelegate::sizeHint(option,index);
        size.setHeight(qMax(30,size.height()+10));
        size.rwidth()+=22;
        return size;
    }
    void paint(QPainter *painter,const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        QStyleOptionViewItem item(option);
        initStyleOption(&item,index);
        const bool enabled=item.state.testFlag(QStyle::State_Enabled);
        const bool hover=enabled && item.state.testFlag(QStyle::State_MouseOver);
        const bool selected=enabled && item.state.testFlag(QStyle::State_Selected);
        painter->save();
        if(hover || selected) {
            painter->setRenderHint(QPainter::Antialiasing);
            const auto rect=QRectF(item.rect).adjusted(2,2,-2,-2);
            painter->setBrush(comboShade(hover ? "#603e7a" : "#4b2f61"));
            painter->setPen(hover ? QPen(comboShade("#b27cde"),1) : QPen(Qt::NoPen));
            painter->drawRoundedRect(rect,6,6);
            item.palette.setColor(QPalette::Text,Qt::white);
        }
        item.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
        item.backgroundBrush=QBrush(Qt::NoBrush);
        item.rect.adjust(10,0,-10,0);
        const auto *style=item.widget ? item.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem,&item,painter,item.widget);
        painter->restore();
    }
};

class ComboPopup final : public QWidget {
public:
    QListView *list;
    std::function<void()> dismissed;
    static constexpr int inset=8;
    explicit ComboPopup(QWidget *owner)
        : QWidget(owner,Qt::Popup | Qt::FramelessWindowHint),list(new QListView(this)) {
        setObjectName(QStringLiteral("darkelfRoundedPopup"));
        // Only this independent popup has an alpha surface. The entire
        // rounded interior is painted opaque below; only the corners clear.
        setAttribute(Qt::WA_TranslucentBackground);
        setAutoFillBackground(false);
        auto *layout=new QVBoxLayout(this);
        layout->setContentsMargins(inset,inset,inset,inset);
        layout->setSpacing(0);
        list->setObjectName(QStringLiteral("darkelfComboList"));
        list->viewport()->setObjectName(QStringLiteral("darkelfComboViewport"));
        list->setFrameShape(QFrame::NoFrame);
        list->setMouseTracking(true);
        list->viewport()->setMouseTracking(true);
        list->setUniformItemSizes(true);
        list->setSelectionMode(QAbstractItemView::SingleSelection);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list->setItemDelegate(new ComboRow(list));
        layout->addWidget(list);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(),Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(comboShade("#1a1520"));
        painter.setPen(QPen(comboShade("#80629a"),1));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5),11,11);
    }
    void hideEvent(QHideEvent *event) override {
        QWidget::hideEvent(event);
        if(dismissed)dismissed();
    }
};

class ComboBox final : public QComboBox {
    ComboPopup *popup_=nullptr;
    bool closing_=false;
    void closePopup() {
        if(closing_)return;
        closing_=true;
        if(popup_ && popup_->isVisible())popup_->hide();
        QComboBox::hidePopup();
        closing_=false;
        update();
    }
    void activateIndex(const QModelIndex &index) {
        if(!index.isValid() || !(index.flags() & Qt::ItemIsEnabled) ||
           !(index.flags() & Qt::ItemIsSelectable))return;
        const int chosen=index.row();
        closePopup();
        QPointer<ComboBox> guard(this);
        setFocus(Qt::PopupFocusReason);
        setCurrentIndex(chosen);
        if(!guard)return;
        const QString label=itemText(chosen);
        Q_EMIT activated(chosen);
        if(guard)Q_EMIT textActivated(label);
    }
    void createPopup() {
        if(popup_)return;
        popup_=new ComboPopup(this);
        popup_->dismissed=[this]{closePopup();};
        popup_->list->installEventFilter(this);
        connect(popup_->list,&QListView::clicked,this,[this](const QModelIndex &index){
            activateIndex(index);
        });
        connect(popup_->list,&QListView::entered,this,[this](const QModelIndex &index){
            if(index.isValid() && index.flags().testFlag(Qt::ItemIsEnabled))
                popup_->list->setCurrentIndex(index);
        });
    }
protected:
    void paintEvent(QPaintEvent *event) override {
        if(isEditable()){QComboBox::paintEvent(event);return;}
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool active=isEnabled();
        const bool expanded=popup_ && popup_->isVisible();
        const bool highlighted=active && (underMouse() || hasFocus() || expanded);
        painter.setBrush(comboShade("#19141f"));
        painter.setPen(QPen(comboShade(highlighted ? "#b27cde" : "#493657"),1));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5),8,8);

        QRect textRect=rect().adjusted(12,0,-32,0);
        const QIcon icon=currentIndex()>=0 ? itemIcon(currentIndex()) : QIcon();
        if(!icon.isNull()) {
            const auto size=iconSize().boundedTo(QSize(20,20));
            const QRect iconRect(textRect.x(),(height()-size.height())/2,size.width(),size.height());
            icon.paint(&painter,iconRect,Qt::AlignCenter,active ? QIcon::Normal : QIcon::Disabled);
            textRect.setLeft(iconRect.right()+8);
        }
        const QString label=currentIndex()<0 ? placeholderText() : currentText();
        painter.setFont(font());
        painter.setPen(active ? palette().color(QPalette::Text)
                              : palette().color(QPalette::Disabled,QPalette::Text));
        painter.drawText(textRect,Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                         fontMetrics().elidedText(label,Qt::ElideRight,qMax(0,textRect.width())));
        const qreal x=width()-16.0,y=height()/2.0;
        QPainterPath arrow;
        arrow.moveTo(x-4,y+(expanded?2:-2));
        arrow.lineTo(x,y+(expanded?-2:2));
        arrow.lineTo(x+4,y+(expanded?2:-2));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(comboShade(highlighted ? "#e6c5ff" : "#a997bb"),
                            1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        painter.drawPath(arrow);
    }
    bool event(QEvent *event) override {
        const bool handled=QComboBox::event(event);
        if(event->type()==QEvent::Enter || event->type()==QEvent::Leave ||
           event->type()==QEvent::FocusIn || event->type()==QEvent::FocusOut)
            update();
        return handled;
    }
    bool eventFilter(QObject *watched,QEvent *event) override {
        if(popup_ && watched==popup_->list && event->type()==QEvent::KeyPress) {
            auto *key=static_cast<QKeyEvent *>(event);
            switch(key->key()) {
            case Qt::Key_Escape: closePopup();setFocus(Qt::OtherFocusReason);return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Space: activateIndex(popup_->list->currentIndex());return true;
            case Qt::Key_Tab: closePopup();focusNextPrevChild(true);return true;
            case Qt::Key_Backtab: closePopup();focusNextPrevChild(false);return true;
            default: break;
            }
        }
        return QComboBox::eventFilter(watched,event);
    }
public:
    explicit ComboBox(QWidget *parent=nullptr) : QComboBox(parent) {
        setObjectName(QStringLiteral("darkelfRoundedCombo"));
        setAttribute(Qt::WA_Hover,true);
        setMouseTracking(true);
        setMaxVisibleItems(12);
    }
    ~ComboBox() override {
        if(popup_){
            popup_->dismissed={};
            popup_->list->removeEventFilter(this);
            delete popup_;
            popup_=nullptr;
        }
    }
    void showPopup() override {
        if(isEditable()){QComboBox::showPopup();return;}
        if(!isEnabled() || !isVisible() || count()==0)return;
        createPopup();
        auto *list=popup_->list;
        list->setModel(model());
        list->setRootIndex(rootModelIndex());
        list->setModelColumn(modelColumn());
        list->setFont(font());
        list->setCurrentIndex(model()->index(currentIndex(),modelColumn(),rootModelIndex()));
        list->ensurePolished();
        auto *display=screen();
        if(!display)display=QGuiApplication::primaryScreen();
        if(!display)return;
        const QRect bounds=display->availableGeometry();
        const QPoint below=mapToGlobal(QPoint(0,height()+5));
        const QPoint above=mapToGlobal(QPoint(0,-5));
        const int inset=ComboPopup::inset;
        const int rowH=qMax(30,list->sizeHintForRow(0));
        const int desiredRows=qMin(count(),maxVisibleItems());
        const int desiredHeight=desiredRows*rowH+2*inset;
        const int belowSpace=bounds.bottom()+1-below.y();
        const int aboveSpace=above.y()-bounds.top();
        const bool openBelow=belowSpace>=desiredHeight || belowSpace>=aboveSpace;
        const int space=qMax(0,openBelow ? belowSpace : aboveSpace);
        const int fitRows=qMax(1,qMin(desiredRows,(space-2*inset)/rowH));
        const int popupH=qMin(bounds.height(),fitRows*rowH+2*inset);
        const int desiredW=qMax(width(),list->sizeHintForColumn(0)+2*inset+18);
        const int popupW=qMin(bounds.width(),desiredW);
        const int x=qBound(bounds.left(),below.x(),bounds.right()+1-popupW);
        const int y=qBound(bounds.top(),openBelow?below.y():above.y()-popupH,
                           bounds.bottom()+1-popupH);
        popup_->setGeometry(x,y,popupW,popupH);
        popup_->show();
        list->setFocus(Qt::PopupFocusReason);
        if(list->currentIndex().isValid())list->scrollTo(list->currentIndex());
        update();
    }
    void hidePopup() override { closePopup(); }
};
}
