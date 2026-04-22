#include "chatmanager.h"
#include <QDateTime>
#include <QListWidgetItem>

/*
 *  socket 통신에 사용할 TCP 소켓
 */
ChatManager::ChatManager(QTcpSocket *socket, QListWidget *chatList, QObject *parent)
    : QObject(parent), m_socket(socket), m_chatList(chatList)
{
    // 채팅 리스트의 레이아웃 방향을 왼쪽에서 오른쪽으로 설정
    m_chatList->setLayoutDirection(Qt::LeftToRight);
}

/*
 * 사용자 메시지 전송 함수
 * 입력받은 닉네임과 텍스트를 "CHAT:닉네임:내용" 형식으로 패킷화하여 전송하고,
 * 자신의 채팅창에 보낸 메시지를 표시합니다.
 */
void ChatManager::sendMessage(const QString &nickname, const QString &text)
{
    // 입력창이 비어있거나 소켓이 연결되지 않았으면 전송하지 않음
    if (text.isEmpty() || !m_socket || !m_socket->isOpen()) return;

    QString message = QString("CHAT:%1:%2").arg(nickname).arg(text);

    // TCP 소켓으로 전송
    m_socket->write((message + "\n").toUtf8());
    m_socket->flush();

    // 내 화면(ListWidget)에도 메시지 표시
    QString timeStr = QDateTime::currentDateTime().toString("hh:mm");
    QString displayMsg = QString("[%1] 나: %2").arg(timeStr).arg(text);

    // 메시지 아이템 생성 및 오른쪽 정렬
    QListWidgetItem *item = new QListWidgetItem(displayMsg);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_chatList->addItem(item);
    // 최신 메시지 위치로 자동 스크롤
    m_chatList->scrollToBottom();
}

/*
 * 수신된 채팅 메시지 처리 함수
 * "CHAT:닉네임:내용" 형식의 패킷을 파싱하여 보낸 사람과 내용을 분리하고
 * 채팅 리스트 위젯에 표시합니다.
 */
void ChatManager::processReceivedMessage(const QString &message)
{
    // ":"를 기준으로 문자열 분리
    QStringList parts = message.split(":");

    // 규격 확인 (최소 3개의 파트: CHAT, 닉네임, 내용)
    if (parts.size() < 3) return;

    QString senderNick = parts[1];
    // 만약 메시지 내용 안에 ":"가 들어있을 경우를 대비해 나머지를 합쳐줍니다.
    QString content = parts.mid(2).join(":");

    QString timeStr = QDateTime::currentDateTime().toString("hh:mm");
    QString displayMsg = QString("[%1] %2: %3").arg(timeStr).arg(senderNick).arg(content);

    // 메시지 아이템 생성 및 오른쪽 정렬 표시
    QListWidgetItem *item = new QListWidgetItem(displayMsg);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_chatList->addItem(item);
    m_chatList->scrollToBottom();
}
