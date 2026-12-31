// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "combo_popup.hpp"

namespace darkelf::actions {
using Task=std::function<void()>;
struct Menu {
    QStringList labels;
    QList<Task> tasks;
    void add(QString name,Task task){
        labels.append(name);tasks.append(std::move(task));
    }
    void button(QPushButton *b){
        if(b && b->isEnabled())add(b->text(),[b]{if(b->isEnabled())b->click();});
    }
    void copy(QString name,QString value){
        if(!value.isEmpty())add(name,[value]{QApplication::clipboard()->setText(value);});
    }
    void show(QAbstractItemView *owner,QPoint pt,QPersistentModelIndex target){
        if(labels.isEmpty())return;
        auto *popup=new ComboPopup(owner);
        auto *list=popup->list;
        auto *model=new QStringListModel(labels,list);
        list->setModel(model);
        list->setAccessibleName("File actions");
        popup->dismissed=[popup]{popup->deleteLater();};
        auto trigger=[popup,owner,target,commands=tasks](const QModelIndex &choice){
            if(!popup->isVisible() || !choice.isValid())return;
            const auto action=commands.value(choice.row());
            popup->hide();
            if(target.isValid() && owner->currentIndex().row()==target.row() && action)action();
        };
        QObject::connect(list,&QListView::clicked,popup,trigger);
        QObject::connect(list,&QListView::activated,popup,trigger);
        auto *esc=new QShortcut(QKeySequence(Qt::Key_Escape),popup);
        QObject::connect(esc,&QShortcut::activated,popup,&QWidget::hide);
        const QRect screen=owner->screen()->availableGeometry();
        const int w=qMin(screen.width(),qMax(196,list->sizeHintForColumn(0)+2*ComboPopup::inset+20));
        const int h=qMin(screen.height(),model->rowCount()*qMax(30,list->sizeHintForRow(0))+2*ComboPopup::inset);
        pt=owner->viewport()->mapToGlobal(pt);
        if(pt.y()+h>screen.bottom())pt.ry()-=h;
        popup->setGeometry(qBound(screen.left(),pt.x(),screen.right()+1-w),
                           qBound(screen.top(),pt.y(),screen.bottom()+1-h),w,h);
        popup->show();list->setFocus(Qt::PopupFocusReason);
    }
};
template<class Fill> void bindRows(QAbstractItemView *view,Fill fill){
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(view,&QWidget::customContextMenuRequested,view,[view,fill](QPoint pos){
        const auto index=view->indexAt(pos);
        if(!index.isValid())return;
        const QPersistentModelIndex target=index.siblingAtColumn(0);
        view->setCurrentIndex(target);
        if(!target.isValid())return;
        Menu menu;fill(menu,target.row());menu.show(view,pos,target);
    });
}
inline void hideResult(Menu &menu,QTableWidget *table,int row){
    menu.add("Hide result",[table,row]{table->setRowHidden(row,true);table->setCurrentCell(-1,-1);});
}
inline QVariantList snapshot(const QString &path){
    const QFileInfo file(path);
    if(!file.isAbsolute() || !file.isFile() || file.isSymLink())return {};
    return {file.canonicalFilePath(),file.size(),file.lastModified(),file.birthTime()};
}
struct Saved {QString path;QVariantList stamp;};
inline QHash<QString,Saved> files;
inline void remember(const QString &key,const QString &path){
    if(!key.isEmpty() && !path.isEmpty())files.insert(key,{path,snapshot(path)});
}
inline void fileActions(Menu &menu,QWidget *owner,Saved file,Task removed={}){
    if(file.path.isEmpty())return;
    menu.copy("Copy destination",file.path);
    if(file.stamp.isEmpty() || file.stamp!=snapshot(file.path))return;
    menu.add("Show in folder",[file]{QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file.path).absolutePath()));});
    menu.add("Move to Trash…",[owner,file,removed]{
        QMessageBox box(QMessageBox::Warning,"Move download to Trash?",
            "Move this file to Trash?",QMessageBox::Cancel,owner);
        box.setTextFormat(Qt::PlainText);
        box.setInformativeText(QDir::toNativeSeparators(file.path));
        auto *confirm=box.addButton("Move to Trash",QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if(box.clickedButton()!=confirm)return;
        if(snapshot(file.path)!=file.stamp){
            QMessageBox::warning(owner,"File changed","The file changed or is missing. Nothing moved.");return;
        }
        QFile disk(file.path);
        if(!disk.moveToTrash()){
            QMessageBox::warning(owner,"Could not move to Trash",disk.errorString());return;
        }
        if(removed)removed();
    });
}
}
