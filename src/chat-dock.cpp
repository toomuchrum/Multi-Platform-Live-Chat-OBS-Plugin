#include "chat-dock.hpp"
#include "platform-catalog.hpp"
#include <QListWidget>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QTimer>
#include <QSettings>
#include <QColor>

ChatDock::ChatDock(QWidget *parent):QWidget(parent){
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(6,6,6,6);
    auto *title=new QLabel("Multi-Platform Chat");
    title->setStyleSheet("font-weight: bold;");
    layout->addWidget(title);
    m_status=new QLabel("Ready");m_status->setTextFormat(Qt::PlainText);m_status->setWordWrap(true);layout->addWidget(m_status);
    m_info=new QLabel("Connect a native source or pair the local browser collector. A recent message is not proof every source is live.");
    m_info->setTextFormat(Qt::PlainText);m_info->setWordWrap(true);layout->addWidget(m_info);
    auto *filters=new QHBoxLayout();
    m_platform=new QComboBox();m_platform->addItem("All platforms","");
    for(const auto &p:supportedPlatforms())m_platform->addItem(p.toUpper(),p);
    m_search=new QLineEdit();m_search->setPlaceholderText("Search chat");
    filters->addWidget(m_platform);filters->addWidget(m_search);layout->addLayout(filters);
    m_chat=new QListWidget();m_chat->setWordWrap(true);m_chat->setAlternatingRowColors(true);
    m_chat->setSelectionMode(QAbstractItemView::SingleSelection);layout->addWidget(m_chat,1);
    auto *opts=new QHBoxLayout();
    m_autoscroll=new QCheckBox("Auto-scroll");m_timestamps=new QCheckBox("Timestamps");
    QSettings settings("MultiPlatformChat","OBSPlugin");
    m_autoscroll->setChecked(settings.value("autoScroll",true).toBool());
    m_timestamps->setChecked(settings.value("showTimestamps",true).toBool());
    opts->addWidget(m_autoscroll);opts->addWidget(m_timestamps);opts->addStretch();layout->addLayout(opts);
    auto *row=new QHBoxLayout();
    auto *add=new QPushButton("Connect API");auto *remove=new QPushButton("Disconnect API");
    auto *clear=new QPushButton("Clear chat");row->addWidget(add);row->addWidget(remove);row->addWidget(clear);layout->addLayout(row);
    auto *pair=new QPushButton("Copy local collector / overlay token");layout->addWidget(pair);
    connect(add,&QPushButton::clicked,this,&ChatDock::addNative);
    connect(remove,&QPushButton::clicked,this,&ChatDock::removeNative);
    connect(clear,&QPushButton::clicked,this,[this]{if(m_aggregator)m_aggregator->clearHistory();});
    connect(pair,&QPushButton::clicked,this,&ChatDock::copyToken);
    connect(m_search,&QLineEdit::textChanged,this,[this]{redraw();});
    connect(m_platform,&QComboBox::currentIndexChanged,this,[this]{redraw();});
    connect(m_timestamps,&QCheckBox::toggled,this,[this](bool checked){
        QSettings("MultiPlatformChat","OBSPlugin").setValue("showTimestamps",checked);redraw();
    });
    connect(m_autoscroll,&QCheckBox::toggled,this,[](bool checked){
        QSettings("MultiPlatformChat","OBSPlugin").setValue("autoScroll",checked);
    });
    auto *timer=new QTimer(this);connect(timer,&QTimer::timeout,this,&ChatDock::refresh);timer->start(2500);
}
void ChatDock::setChatAggregator(ChatAggregator *a){
    if(m_aggregator)QObject::disconnect(m_aggregator,nullptr,this,nullptr);
    m_aggregator=a;
    if(a){
        connect(a,&ChatAggregator::newMessage,this,[this](const ChatMessage &m){appendMessage(m);refresh();});
        connect(a,&ChatAggregator::historyCleared,this,[this]{redraw();});
        connect(a,&ChatAggregator::platformConnected,this,[this](const QString &p){report("Native API active: "+p);refresh();});
        connect(a,&ChatAggregator::platformDisconnected,this,[this](const QString &p){report("Native API disconnected: "+p);refresh();});
        connect(a,&ChatAggregator::platformError,this,[this](const QString &p,const QString &err){report(p+": "+err.left(400));refresh();});
    }
    redraw();refresh();
}
void ChatDock::setLocalBridge(WebSocketServer *s){m_server=s;refresh();}
void ChatDock::report(const QString &s){m_info->setText(s);}
void ChatDock::refresh(){
    if(!m_aggregator)return;
    auto api=m_aggregator->getConnectedPlatforms();auto recent=m_aggregator->getRecentCollectorPlatforms();
    auto configured=m_aggregator->getConfiguredPlatforms();
    QString status=QString("Native active: %1 (%2) | Configured: %3\nRecent collector traffic: %4 (%5)\nLocal clients: %6 | Messages: %7")
         .arg(api.size()).arg(api.join(", ")).arg(configured.size()).arg(recent.size()).arg(recent.join(", "))
         .arg(m_server&&m_server->isRunning()?QString::number(m_server->clientCount()):QString("unavailable")).arg(m_aggregator->getTotalMessageCount());
    m_status->setText(status);
}
void ChatDock::appendMessage(const ChatMessage &m){
    const auto p=m_platform->currentData().toString();if(!p.isEmpty()&&p!=m.platform)return;
    const auto s=m_search->text();
    if(!s.isEmpty()&&!m.message.contains(s,Qt::CaseInsensitive)&&!m.username.contains(s,Qt::CaseInsensitive))return;
    QString prefix=m_timestamps->isChecked()?QDateTime::fromMSecsSinceEpoch(m.timestamp).toString("[hh:mm:ss] "):QString();
    auto *item=new QListWidgetItem(prefix+"["+m.platform.toUpper()+"] "+m.username+": "+m.message);
    if(m.isOwner)item->setForeground(QColor("#ffbe72"));else if(m.isModerator)item->setForeground(QColor("#71d7a6"));
    m_chat->addItem(item);
    while(m_chat->count()>500)delete m_chat->takeItem(0);
    if(m_autoscroll->isChecked())m_chat->scrollToBottom();
}
void ChatDock::redraw(){
    m_chat->clear();
    if(m_aggregator)for(const auto &m:m_aggregator->getRecentMessages(500))appendMessage(m);
}
void ChatDock::addNative(){
    if(!m_aggregator)return;
    QDialog d(this);d.setWindowTitle("Connect read-only chat API");
    auto *layout=new QVBoxLayout(&d);auto *form=new QFormLayout;
    auto *platform=new QComboBox;platform->addItems({"YouTube","Twitch","Rumble"});
    auto *channel=new QLineEdit;auto *auth=new QLineEdit;auth->setEchoMode(QLineEdit::Password);
    auto *hint=new QLabel;hint->setWordWrap(true);hint->setTextFormat(Qt::PlainText);
    auto hints=[&]{switch(platform->currentIndex()){
      case 0:hint->setText("YouTube: live video ID, watch URL or chat:LIVE_CHAT_ID; provide API key or Bearer OAuth token.");break;
      case 1:hint->setText("Twitch: channel login; credential format bot_login:oauth:TOKEN. Read chat permission needed.");break;
      default:hint->setText("Rumble: video ID or auto; private creator Live Stream API URL in credential field (NOT stream key).");break;
    }};
    connect(platform,&QComboBox::currentIndexChanged,&d,[&]{hints();});hints();
    form->addRow("Platform",platform);form->addRow("Channel / video",channel);form->addRow("Credential",auth);
    layout->addLayout(form);layout->addWidget(hint);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);layout->addWidget(buttons);
    if(d.exec()==QDialog::Accepted){
        const QString selected=platform->currentText().toLower();
        report("Connecting "+selected+" (not yet verified)");m_aggregator->addPlatform(selected,channel->text().trimmed(),auth->text().trimmed());refresh();
    }
}
void ChatDock::removeNative(){
    if(!m_aggregator)return;
    auto list=m_aggregator->getConfiguredPlatforms();if(list.isEmpty()){report("No native API source configured.");return;}
    bool ok=false;auto source=QInputDialog::getItem(this,"Disconnect native API","Source",list,0,false,&ok);
    if(ok){m_aggregator->removePlatform(source);refresh();}
}
void ChatDock::copyToken(){
    if(!m_server||!m_server->isRunning()){report("Local listener unavailable; check port 8765.");return;}
    QApplication::clipboard()->setText(m_server->sessionToken());
    report("Local session token copied. Paste only into your own collector or overlay. It changes on OBS restart.");
}
