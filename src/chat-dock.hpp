#pragma once
#include <QWidget>
#include <QPointer>
#include "chat-aggregator.hpp"
#include "websocket-server.hpp"
class QListWidget;
class QLabel;
class QComboBox;
class QLineEdit;
class QCheckBox;
class ChatDock : public QWidget {
    Q_OBJECT
public:
    explicit ChatDock(QWidget *parent=nullptr);
    void setChatAggregator(ChatAggregator *aggregator);
    void setLocalBridge(WebSocketServer *server);
private:
    void addNative();
    void removeNative();
    void refresh();
    void appendMessage(const ChatMessage &message);
    void redraw();
    void copyToken();
    void report(const QString &message);
    QPointer<ChatAggregator> m_aggregator;
    QPointer<WebSocketServer> m_server;
    QListWidget *m_chat;
    QComboBox *m_platform;
    QLineEdit *m_search;
    QCheckBox *m_autoscroll;
    QCheckBox *m_timestamps;
    QLabel *m_status;
    QLabel *m_info;
};
