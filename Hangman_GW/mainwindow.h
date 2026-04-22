#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkInterface>
#include <QTimer>
#include <QSet>
#include <QMap>
#include <QFile>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QPushButton>

#include "databasemanager.h"
#include "chatmanager.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class GameManager;

/*
 * 어플리케이션의 메인 윈도우 및 전체 시스템 제어를 담당하는 클래스
 * 로그인, 회원가입, 로비 화면, 게임 화면의 전환과 TCP 통신 서버/클라이언트 관리,
 * UI 업데이트 등을 총괄합니다.
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

    //게임 클래스에서 private UI 멤버에 접근할 수 있도록 설정
    friend class GameManager;

public:
    explicit MainWindow(QWidget *parent = nullptr);

    ~MainWindow() override;

    //소켓을 통해 문자열 메시지 전송
    void sendMessage(const QString &msg);

    //현재 게임 방에서 나가고 로비로 퇴장
    void exitRoom(); 

    //현재 로그인한 사용자 정보 반환
    UserInfo& getCurrentUser() { return currentUser; }

    //게임 화면 내의 플레이어 정보 라벨 업데이트
    void updatePlayerLabels();

    //로비 화면의 내 전적 및 닉네임 라벨 업데이트
    void updateLobbyLabels();

    //특정 회원 정보를 패킷화하여 상대방에게 전송
    void sendMemberRecord(const MemberRecord &member);

private slots:
    // --- 화면 전환 관련 슬롯 ---
    void on_toRegisterButton_clicked();
    void on_cancelButton_clicked();
    void showSearchScreen();
    void on_toLoginButton_clicked();

    // --- DB 연동 관련 슬롯 ---
    void on_loginButton_clicked();
    void on_registerButton_clicked();
    void on_rankButton_clicked();
    void on_searchButton_clicked();

    // --- 멀티플레이 통신 관련 슬롯 ---
    void on_createRoomButton_clicked();
    void on_enterRoomButton_clicked();
    void on_connectButton_clicked();
    void on_backFromHostButton_clicked();
    void on_backFromJoinButton_clicked();
    void on_logoutButton_clicked();
    void on_lobbySearchButton_clicked();
    void on_changeNickButton_clicked();
    void on_memberLogoutButton_clicked();
    void on_deleteAccountButton_clicked();
    void on_memberBackButton_clicked();

    void on_newClientConnection();
    void on_connectedToServer();
    void on_socketError(QAbstractSocket::SocketError socketError);

    //IP 입력 시 자동 포커스 이동
    void moveToNextIpField(const QString &text);

    //소켓 데이터 수신 시 호출되는 슬롯
    void onReadyRead();

    //채팅 메시지 전송 버튼 클릭 슬롯
    void on_chatButton_clicked();

private:
    Ui::MainWindow *ui;
    UserInfo currentUser;

    QTcpServer *tcpServer;
    QTcpSocket *tcpSocket;
    ChatManager *chatMgr = nullptr;
    GameManager *game;

    //로컬 IP 주소 추출
    QString getLocalIpAddress();

    bool amIHost;
    bool expectedDisconnect;
    QString enemyNickName;
    double enemyWinRate;

    void sendLocalUserInfo();
    void sendDatabaseSnapshot();
    void sendDeleteMember(const QString &id);
    
    void handleInfoReceived(const QString &payload);
    void handleMemberReceived(const QString &payload);
    void handleDeleteMemberReceived(const QString &payload);
    
    //랭킹 테이블 채우기
    void fillRankingTable(const QVector<UserInfo> &ranks, bool preserveRanks = false);

    // --- 게임 UI 업데이트 메서드 ---
    void initGameUI();
    void updateHangmanDraw(int wrongCount);
    void updateTopicLabel(const QString &topic);
    void updateWordLabel(const QString &displayWord);
    void setHangmanStatusText(const QString &text);
    void markLetterButton(const QChar &letter, bool correct);
    void resetLetterButtonStyles();
    void appendGuessLog(const QChar &letter, bool correct, bool isMine);
    void updateTurnIndicators(bool isMyTurn);
    void applyGamePanelStyles();
    void disableAllLetterButtons();
    void enableAllLetterButtons(const QSet<QChar> &guessedLetters);
    void disableLetterButton(const QChar &letter);
    void setGameProgress(int myValue, int enemyValue);
};
#endif // MAINWINDOW_H
