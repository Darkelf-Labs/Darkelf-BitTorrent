// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include <QtWidgets>
#include <QPainter>
#include <QEnterEvent>
#include <QEvent>
#include <QFocusEvent>
#include <QSysInfo>

namespace darkelf {
// Paint the actual circle instead of relying on Qt/macOS stylesheet subcontrols.
class AccentCircle final : public QAbstractButton {
    QColor color;
public:
    explicit AccentCircle(const QColor &value,QWidget *parent=nullptr)
        : QAbstractButton(parent),color(value) {
        setObjectName("DarkelfAccentCircle");
        setFixedSize(34,34);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover,true);
        connect(this,&QAbstractButton::toggled,this,[this]{update();});
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing,true);
        const QRectF r=QRectF(rect()).adjusted(3,3,-3,-3);
        p.setPen(Qt::NoPen);
        p.setBrush(isDown()?color.darker(120):color);
        p.drawEllipse(r);
        if(isChecked() || underMouse() || hasFocus()){
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(isChecked()?"#ffffff":"#d1d5db"),2.0));
            p.drawEllipse(QRectF(rect()).adjusted(1.5,1.5,-1.5,-1.5));
        }
    }
    void enterEvent(QEnterEvent *e) override {QAbstractButton::enterEvent(e);update();}
    void leaveEvent(QEvent *e) override {QAbstractButton::leaveEvent(e);update();}
    void focusInEvent(QFocusEvent *e) override {QAbstractButton::focusInEvent(e);update();}
    void focusOutEvent(QFocusEvent *e) override {QAbstractButton::focusOutEvent(e);update();}
};
inline QVBoxLayout *panelCard(QVBoxLayout *parent,const QString &title=QString(),
                             bool about=false){
    auto *card=new QFrame;
    card->setObjectName(about?"aboutCard":"settingsCard");
    card->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    auto *layout=new QVBoxLayout(card);
    layout->setContentsMargins(16,14,16,14);layout->setSpacing(10);
    if(!title.isEmpty()){
        auto *label=new QLabel(title);label->setObjectName("panelSectionTitle");
        layout->addWidget(label);
    }
    parent->addWidget(card);
    return layout;
}
inline QFormLayout *settingsForm(QVBoxLayout *parent,const QString &title,bool about=false){
    auto *layout=panelCard(parent,title,about);
    auto *form=new QFormLayout;
    form->setContentsMargins(0,0,0,0);
    form->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignTop);
    form->setHorizontalSpacing(18);form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    layout->addLayout(form);
    return form;
}
inline QLabel *panelNote(const QString &text){
    auto *label=new QLabel(text);
    label->setObjectName("panelNote");
    label->setWordWrap(true);
    return label;
}
inline QLabel *runtimeValue(const QString &text){
    auto *label=new QLabel(text);
    label->setObjectName("runtimeValue");
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setWordWrap(true);
    return label;
}
}
