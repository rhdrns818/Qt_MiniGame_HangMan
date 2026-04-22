#ifndef CHATMANAGER_H
#define CHATMANAGER_H

#include <QObject>
#include <QTcpSocket>
#include <QListWidget>
#include <QString>

/*
 * 채팅 메시지 전송 및 수신 관리를 담당하는 클래스
 * TCP 소켓을 통해 메시지를 패킷화하여 보내고, 수신된 메시지를 파싱하여
 * 리스트 위젯에 표시하는 기능을 제공합니다.
 */
class ChatManager : public QObject {
    Q_OBJECT
public:
    explicit ChatManager(QTcpSocket *socket, QListWidget *chatList, QObject *parent = nullptr);

    //메시지 전송 함수
    void sendMessage(const QString &nickname, const QString &text);

    //수신된 메시지 처리 함수
    void processReceivedMessage(const QString &message);

private:
    //네트워크 통신용 소켓
    QTcpSocket *m_socket;

    //채팅 메시지를 표시할 UI 위젯
    QListWidget *m_chatList;
};

#endif // CHATMANAGER_H
