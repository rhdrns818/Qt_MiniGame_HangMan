#ifndef GAMEMANAGER_H
#define GAMEMANAGER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QSet>
#include <QMap>
#include <QTimer>

class MainWindow;

/*
 * 행맨 게임의 로직과 진행 상태를 관리하는 클래스
 * 단어 관리, 턴 제어, 정답 체크, 타이머 운영 및 게임 종료 처리를 담당합니다.
 */
class GameManager : public QObject
{
    Q_OBJECT
public:
    explicit GameManager(MainWindow *parent);

    //단어 데이터 파일 로드
    void loadWordFile(const QString &path);

    //맵에서 랜덤한 주제와 단어를 선택
    QString pickRandomWord();

    //게임 시작 전 화면 및 변수 초기화
    void initGameScreen();

    //방장으로서 게임 시작 (단어 출제)
    void startAsSetter();

    //게스트로서 게임 시작 (정답 추측 대기)
    void startAsGuesser();

    //상대방으로부터 단어 패킷을 받았을 때 처리
    void handleWordReceived(const QString &wordData);

    //알파벳 추측 시도 처리
    void processGuess(const QChar &letter, bool isMine);

    //현재 사용자의 턴 시작
    void startTurn();

    //현재 사용자의 턴 종료 및 상대방 턴으로 전환
    void endTurn();

    //게임 승리/패배 확정 및 결과 알림
    void endGame(const QString &winnerNick, const QString &answer = QString());

    //현재 내 턴인지 확인
    bool getIsMyTurn() const { return isMyTurn; }

private slots:

    //턴 타이머 틱 처리
    void onTimerTick();

private:
    MainWindow *mainWin;
    bool isMyTurn;
    QString secretWord;
    QString displayWord;
    QSet<QChar> guessedLetters;
    int wrongCount;
    static const int MAX_WRONG = 6;

    QTimer *gameTimer;
    int timeLeft;
    static const int TURN_SECONDS = 30;
    bool gameFinished;
    bool gameResultSaved;

    QMap<QString, QStringList> wordMap;
    QString currentTopic;

    //게임 결과를 데이터베이스에 저장
    void saveGameResult(const QString &winnerNick);
};

#endif // GAMEMANAGER_H
