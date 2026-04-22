#include "gamemanager.h"
#include "mainwindow.h"
#include <QMessageBox>
#include <QTimer>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QRegularExpression>

/*
 * GameManager 생성자
 */
GameManager::GameManager(MainWindow *parent)
    : QObject(parent), mainWin(parent), isMyTurn(false),
      wrongCount(0), gameTimer(nullptr), timeLeft(TURN_SECONDS),
      gameFinished(false), gameResultSaved(false)
{
}

/*
 * 단어 파일 로드 함수
 * "{주제: 단어1, 단어2, ...}" 형식의 텍스트 파일을 읽어 주제별 단어 맵을 구축합니다.
 */
void GameManager::loadWordFile(const QString &path) {
    wordMap.clear();

    QStringList candidates;
    candidates << path
               << QCoreApplication::applicationDirPath() + "/" + path
               << QDir::currentPath() + "/" + path
               << QCoreApplication::applicationDirPath() + "/../../" + path
               << QCoreApplication::applicationDirPath() + "/../../../" + path;

    QString resolvedPath;
    for (const QString &candidate : candidates) {
        QFileInfo info(candidate);
        if (info.exists() && info.isFile()) {
            resolvedPath = info.absoluteFilePath();
            break;
        }
    }

    QFile file(resolvedPath);
    if (resolvedPath.isEmpty() || !file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QString content = file.readAll();
    QRegularExpression re(R"(\{([^:}]+):\s*([^}]+)\})");
    QRegularExpressionMatchIterator it = re.globalMatch(content);

    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        QString topic = match.captured(1).trimmed();
        QStringList words;
        for (const QString &w : match.captured(2).split(',')) {
            const QString trimmedWord = w.trimmed();
            if (!trimmedWord.isEmpty()) words << trimmedWord;
        }
        if (!topic.isEmpty() && !words.isEmpty()) wordMap[topic] = words;
    }
}

/*
 * 랜덤 단어 선택 함수
 */
QString GameManager::pickRandomWord() {
    if (wordMap.isEmpty()) {
        currentTopic = "Error";
        return "DEFAULT";
    }
    QList<QString> topics = wordMap.keys();
    int randomTopicIndex = QRandomGenerator::global()->bounded(topics.size());
    currentTopic = topics.at(randomTopicIndex);
    QStringList words = wordMap[currentTopic];
    int randomWordIndex = QRandomGenerator::global()->bounded(words.size());
    return words.at(randomWordIndex).toUpper();
}

/*
 * 게임 화면 초기화 함수
 * 변수들을 리셋하고 UI를 초기 상태로 설정합니다. 타이머 생성 및 연결합니다.
 */
void GameManager::initGameScreen() {
    wrongCount = 0;
    guessedLetters.clear();
    isMyTurn = false;
    timeLeft = TURN_SECONDS;
    gameFinished = false;
    gameResultSaved = false;

    if (!gameTimer) {
        gameTimer = new QTimer(this);
        connect(gameTimer, &QTimer::timeout, this, &GameManager::onTimerTick);
    }

    mainWin->initGameUI();
}

/*
 * 방장(출제자)으로서 게임 시작
 */
void GameManager::startAsSetter() {
    initGameScreen();
    secretWord = pickRandomWord();
    displayWord.fill('_', secretWord.length());

    mainWin->updateWordLabel(displayWord);
    mainWin->updateTopicLabel(currentTopic);

    // 상대방에게 선택된 단어와 주제 전송
    mainWin->sendMessage("WORD:" + secretWord + ":" + currentTopic);
    startTurn();
}

/*
 * 게스트(정답자)로서 게임 시작 대기
 */
void GameManager::startAsGuesser() {
    initGameScreen();
    mainWin->setHangmanStatusText("방장이 단어를 고르는 중...");
    mainWin->disableAllLetterButtons();
}

/*
 * 수신된 단어 데이터 처리
 */
void GameManager::handleWordReceived(const QString &wordData) {
    QStringList parts = wordData.split(':');
    if (parts.size() == 2) {
        secretWord = parts[0];
        currentTopic = parts[1];
        displayWord.fill('_', secretWord.length());

        mainWin->updateWordLabel(displayWord);
        mainWin->updateTopicLabel(currentTopic);

        // 단어를 받았으므로 상대방 턴부터 시작하기 위해 endTurn 호출
        endTurn();
    }
}

/*
 * 사용자가 선택한 알파벳 처리 함수
 */
void GameManager::processGuess(const QChar &letter, bool isMine) {
    if (guessedLetters.contains(letter)) return;
    guessedLetters.insert(letter);

    const bool correct = secretWord.contains(letter);
    mainWin->markLetterButton(letter, correct);
    mainWin->appendGuessLog(letter, correct, isMine);

    if (correct) {
        // 맞춘 경우 단어 표시 업데이트
        for (int i = 0; i < secretWord.length(); ++i) {
            if (secretWord.at(i) == letter) displayWord[i] = letter;
        }
        mainWin->updateWordLabel(displayWord);

        // 모든 글자를 맞췄는지 확인
        if (!displayWord.contains('_')) {
            gameTimer->stop();
            if (isMine) {
                mainWin->sendMessage("WIN:" + mainWin->currentUser.nickName + ":" + secretWord);
                endGame(mainWin->currentUser.nickName, secretWord);
            }
        } else {
            // 맞췄으므로 턴 유지
            if (isMine) {
                QMessageBox::information(mainWin, "정답!", "정답! 한번 더!");
            }
            timeLeft = TURN_SECONDS;
        }
    } else {
        // 틀린 경우 행맨 그리기 업데이트
        wrongCount++;
        mainWin->updateHangmanDraw(wrongCount);
        
        // 기회 소진 확인
        if (wrongCount >= MAX_WRONG) {
            gameTimer->stop();
            if (isMine) {
                mainWin->sendMessage("LOSE");
                endGame("ALL_LOSE");
            }
        } else {
            // 틀렸으므로 턴 교체
            if (isMine) endTurn();
            else startTurn();
        }
    }
}

/*
 * 내 턴 시작 처리
 */
void GameManager::startTurn() {
    isMyTurn = true;
    timeLeft = TURN_SECONDS;
    mainWin->setGameProgress(timeLeft, 0);
    mainWin->enableAllLetterButtons(guessedLetters);
    mainWin->updateTurnIndicators(true);
    gameTimer->start(1000);
}

/*
 * 상대방 턴 시작 처리 (내 턴 종료)
 */
void GameManager::endTurn() {
    isMyTurn = false;
    timeLeft = TURN_SECONDS;
    mainWin->setGameProgress(0, timeLeft);
    mainWin->disableAllLetterButtons();
    mainWin->updateTurnIndicators(false);
    gameTimer->start(1000);
}

/*
 * 타이머 틱 처리 함수 (1초마다 호출)
 */
void GameManager::onTimerTick() {
    timeLeft--;
    if (isMyTurn) {
        mainWin->setGameProgress(timeLeft, 0);
        if (timeLeft <= 0) {
            gameTimer->stop();
            // 시간 초과 시 턴 패스
            mainWin->sendMessage("PASS");
            endTurn();
        }
    } else {
        mainWin->setGameProgress(0, timeLeft);
    }
}

/*
 * 게임 종료 처리 함수
 */
void GameManager::endGame(const QString &winnerNick, const QString &answer) {
    if (gameFinished) return;
    gameFinished = true;
    mainWin->expectedDisconnect = true;

    gameTimer->stop();
    mainWin->disableAllLetterButtons();
    saveGameResult(winnerNick);

    const QString answerText = answer.isEmpty() ? secretWord : answer;
    if (winnerNick == mainWin->currentUser.nickName) {
        QMessageBox::information(mainWin, "게임 종료", "마지막 단어를 맞춰 승리했습니다!");
    } else if (winnerNick == "ALL_LOSE") {
        QMessageBox::information(mainWin, "게임 종료", "행맨이 완성되어 모두 패배했습니다.\n정답: " + answerText);
    } else {
        QMessageBox::information(mainWin, "게임 종료", winnerNick + "님이 단어를 완성했습니다. 패배!\n정답: " + answerText);
    }
    mainWin->exitRoom();
}

/*
 * 게임 결과 DB 저장 및 로컬 유저 정보 업데이트
 */
void GameManager::saveGameResult(const QString &winnerNick) {
    if (gameResultSaved) return;
    gameResultSaved = true;

    const bool won = (winnerNick == mainWin->currentUser.nickName);
    if (!DatabaseManager::instance().updateGameRecord(mainWin->currentUser.id, won)) return;

    // 로컬 전적 업데이트
    if (won) {
        mainWin->currentUser.win++;
    } else {
        mainWin->currentUser.lose++;
    }

    const int total = mainWin->currentUser.win + mainWin->currentUser.lose;
    mainWin->currentUser.winRate = (total > 0) ? (static_cast<double>(mainWin->currentUser.win) / total) * 100.0 : 0.0;

    // 업데이트된 전적을 상대방에게도 알림 (동기화)
    MemberRecord myUpdatedRecord;
    if (DatabaseManager::instance().getMemberRecord(mainWin->currentUser.id, myUpdatedRecord)) {
        mainWin->sendMemberRecord(myUpdatedRecord);
    }

    mainWin->updateLobbyLabels();
    mainWin->updatePlayerLabels();
}
