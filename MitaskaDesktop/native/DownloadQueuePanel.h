#pragma once
#include "../modules/DownloadManager.h"
#include <QtWidgets>

namespace MitaskaDesktop {
using namespace Mitaska;
inline QString downloadStatusLabel(const DownloadItem &item) {
    switch(item.status) {
    case DownloadStatus::Pending:return QStringLiteral("В очереди");
    case DownloadStatus::Active:return QStringLiteral("Загружается");
    case DownloadStatus::Paused:return item.nativeId.isEmpty()?QStringLiteral("Ожидание приостановлено"):QStringLiteral("Пауза");
    case DownloadStatus::Completed:return QStringLiteral("Готово");
    case DownloadStatus::Failed:return QStringLiteral("Ошибка");
    case DownloadStatus::Cancelled:return QStringLiteral("Отменено");
    }
    return {};
}
inline void attachDownloadQueue(QTabWidget *tabs,DownloadManagerService *queue,IDownloadHost *host) {
    if(!queue || !host)return;
    auto page=new QWidget;
    tabs->addTab(page,"Очередь загрузок");
    auto column=new QVBoxLayout(page);
    auto description=new QLabel("Файлы добавляются через меню сообщения → Загрузить через Mitaska. Лимит относится к очереди Mitaska; активные загрузки Telegram также учитываются. Пауза уже начатого файла и ограничение скорости недоступны в штатном движке.");
    description->setWordWrap(true);column->addWidget(description);
    auto parallelRow=new QHBoxLayout;
    parallelRow->addWidget(new QLabel("Одновременно"));
    auto parallel=new QSpinBox;parallel->setRange(1,8);parallel->setValue(queue->parallel());parallel->setObjectName("download-parallel");
    parallelRow->addWidget(parallel);parallelRow->addStretch();column->addLayout(parallelRow);
    auto list=new QListWidget;list->setObjectName("download-queue");column->addWidget(list,1);
    auto controls=new QHBoxLayout;
    auto pause=new QPushButton("Пауза ожидания");auto resume=new QPushButton("Продолжить");
    auto cancel=new QPushButton("Отменить");auto retry=new QPushButton("Повторить");
    for(auto button:{pause,resume,cancel,retry})controls->addWidget(button);
    column->addLayout(controls);
    auto priorityRow=new QHBoxLayout;
    priorityRow->addWidget(new QLabel("Приоритет ожидания"));
    auto priority=new QSpinBox;priority->setRange(-100,100);priorityRow->addWidget(priority);
    auto prioritize=new QPushButton("Применить");priorityRow->addWidget(prioritize);column->addLayout(priorityRow);
    auto history=new QListWidget;history->setObjectName("download-history");
    auto historyLabel=new QLabel("История завершённых загрузок");column->addWidget(historyLabel);column->addWidget(history,1);
    auto status=new QLabel;status->setWordWrap(true);column->addWidget(status);
    auto selected=[=]()->std::optional<DownloadItem>{
        const auto row=list->currentItem();if(!row)return std::nullopt;
        const auto id=row->data(Qt::UserRole).toString();
        for(const auto &item:queue->items())if(item.id==id)return item;
        return std::nullopt;
    };
    auto controlsState=[=]{
        const auto item=selected();
        const auto localPaused=item && item->status==DownloadStatus::Paused && item->nativeId.isEmpty();
        pause->setEnabled(item && (item->status==DownloadStatus::Pending || (item->status==DownloadStatus::Active && host->capabilities().pause)));
        resume->setEnabled(localPaused || (item && item->status==DownloadStatus::Paused && host->capabilities().resume));
        cancel->setEnabled(item && (item->status==DownloadStatus::Pending || localPaused || ((item->status==DownloadStatus::Active || item->status==DownloadStatus::Paused) && host->capabilities().cancel)));
        retry->setEnabled(item && !item->request.destinationPath.isEmpty() && (item->status==DownloadStatus::Failed || item->status==DownloadStatus::Cancelled));
        prioritize->setEnabled(item && (item->status==DownloadStatus::Pending || localPaused));
        if(item && priority->property("download-item").toString()!=item->id){
            const QSignalBlocker b(priority);priority->setProperty("download-item",item->id);priority->setValue(item->request.priority);
        } else if(!item)priority->setProperty("download-item",QString());
    };
    auto refresh=[=]{
        const auto previous=selected();
        const auto oldId=previous?previous->id:QString();
        const QSignalBlocker b(list);
        list->clear();
        for(const auto &item:queue->items()) {
            auto text=item.request.displayName+QStringLiteral(" · ")+downloadStatusLabel(item);
            if(item.total>0)text+=QStringLiteral(" · %1%").arg(qBound(qint64(0),qint64(double(item.ready)*100./double(item.total)),qint64(100)));
            if(!item.error.isEmpty())text+=QStringLiteral(" · ")+item.error;
            auto row=new QListWidgetItem(text,list);row->setData(Qt::UserRole,item.id);
            if(item.id==oldId)list->setCurrentItem(row);
        }
        history->clear();
        for(const auto &item:queue->history())history->addItem(item.request.displayName+QStringLiteral(" · ")+downloadStatusLabel(item));
        controlsState();
    };
    auto report=[=](Result<void> result){status->setText(result.ok()?"Готово":result.error().message);refresh();};
    QObject::connect(list,&QListWidget::currentItemChanged,page,[=]{controlsState();});
    QObject::connect(parallel,&QSpinBox::valueChanged,page,[=](int value){auto result=queue->setParallel(value,host);if(!result.ok()){const QSignalBlocker b(parallel);parallel->setValue(queue->parallel());}report(result);});
    QObject::connect(pause,&QPushButton::clicked,page,[=]{if(const auto item=selected())report(queue->pause(item->id,host));});
    QObject::connect(resume,&QPushButton::clicked,page,[=]{if(const auto item=selected())report(queue->resume(item->id,host));});
    QObject::connect(cancel,&QPushButton::clicked,page,[=]{if(const auto item=selected())report(queue->cancel(item->id,host));});
    QObject::connect(retry,&QPushButton::clicked,page,[=]{if(const auto item=selected())report(queue->retry(item->id,host));});
    QObject::connect(prioritize,&QPushButton::clicked,page,[=]{if(const auto item=selected())report(queue->setPriority(item->id,priority->value(),host));});
    auto timer=new QTimer(page);QObject::connect(timer,&QTimer::timeout,page,refresh);timer->start(1000);refresh();
}
}
