// SPDX-License-Identifier: LGPL-3.0-only
#pragma once
#include "download_menu.hpp"
#include <QNetworkReply>

namespace darkelf::history {
inline bool finished(const QPersistentModelIndex &state){
    return state.isValid() && (state.data()=="Complete" || state.data()=="Failed" || state.data()=="Cancelled");
}
inline int clearFinished(QTableWidget *jobs){
    int count=0;
    for(int row=jobs->rowCount()-1;row>=0;--row){
        if(finished(jobs->model()->index(row,1))){
            jobs->removeRow(row);
            ++count;
        }
    }
    return count;
}
using darkelf::actions::snapshot;
inline QHash<QString,QPointer<QNetworkReply>> activeReplies;
inline constexpr int SavedFileRole=Qt::UserRole+421;
inline void attach(QTableWidget *jobs,QLabel *status,QPushButton *clear){
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    clear->setToolTip("Clear completed and failed entries. Keep files and active downloads.");
    QObject::connect(clear,&QPushButton::clicked,jobs,[jobs,status]{
        const auto count=clearFinished(jobs);
        status->setText(count?QString("Cleared %1 finished download(s). Files kept.").arg(count)
                             :QString("No finished downloads to clear."));
    });
    actions::bindRows(jobs,[jobs,status](actions::Menu &menu,int row){
        const QPersistentModelIndex state(jobs->model()->index(row,1));
        const auto path=jobs->model()->index(row,3).data().toString();
        if(!finished(state)){
            auto reply=activeReplies.value(path);
            if(reply)menu.add("Cancel download",[reply]{
                if(reply && reply->isRunning()){
                    reply->setProperty("userCancelled",true);
                    reply->abort();
                }
            });
            menu.copy("Copy destination",path);
            return;
        }
        menu.add("Remove from list",[jobs,status,state]{
            if(!finished(state))return;
            jobs->removeRow(state.row());
            status->setText("Removed from list. Files kept.");
        });
        actions::fileActions(menu,jobs,{path,state.data(SavedFileRole).toList()},[=]{
            if(state.isValid())jobs->removeRow(state.row());
            status->setText("Moved to Trash: "+QFileInfo(path).fileName());
        });
    });
}
}
