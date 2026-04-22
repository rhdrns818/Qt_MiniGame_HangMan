#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "gamemanager.h"
#include <QMessageBox>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QAbstractSocket>
#include <QPainter>
#include <QPixmap>
#include <QFontMetrics>
#include <QListWidgetItem>
#include <QRegularExpressionValidator>

/*
 * MainWindow 생성자
 * UI 초기화, 게임 매니저 생성, 입력 검증기 설정 및 DB 초기화를 수행합니다.
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , tcpServer(nullptr)
    , tcpSocket(nullptr)
    , chatMgr(nullptr)
    , expectedDisconnect(false)
    , enemyWinRate(0.0)
{
    ui->setupUi(this);

    game = new GameManager(this);
    game->loadWordFile("words.txt");

    // IP 입력칸을 위한 숫자 3자리 검증기
    QRegularExpression re("[0-9]{3}");
    QRegularExpressionValidator *validator = new QRegularExpressionValidator(re, this);

    QLineEdit* ipEdits[] = { ui->lineEdit, ui->lineEdit_2, ui->lineEdit_3, ui->lineEdit_4 };
    for(auto edit : ipEdits) {
        edit->setValidator(validator);
        edit->setMaxLength(3);
    }
    
    // 엔터 키 이벤트 연결
    connect(ui->chatInput, &QLineEdit::returnPressed, ui->chatButton, &QPushButton::click);
    connect(ui->idLineEdit, &QLineEdit::returnPressed, ui->loginButton, &QPushButton::click);
    connect(ui->pwLineEdit, &QLineEdit::returnPressed, ui->loginButton, &QPushButton::click);

    ui->stackedWidget->setCurrentIndex(0);
    this->setWindowTitle("Hangman");
    this->layout()->setSizeConstraint(QLayout::SetFixedSize);

    if (!DatabaseManager::instance().initDatabase()) {
        QMessageBox::critical(this, "오류", "데이터베이스 초기화 실패");
    }
}

/*
 * MainWindow 소멸자
 */
MainWindow::~MainWindow()
{
    if(chatMgr) delete chatMgr;
    delete ui;
}

/*
 * 소켓으로부터 데이터를 읽어 처리하는 슬롯
 * 수신된 데이터의 접두어(CHAT:, INFO:, WORD: 등)에 따라 적절한 핸들러를 호출합니다.
 */
void MainWindow::onReadyRead()
{
    if (!tcpSocket) return;

    while (tcpSocket->canReadLine()) {
        QString data = QString::fromUtf8(tcpSocket->readLine()).trimmed();

        if (data.startsWith("CHAT:")) {
            if(chatMgr) chatMgr->processReceivedMessage(data);
        }
        else if (data.startsWith("INFO:")) {
            handleInfoReceived(data.mid(5));
        } else if (data.startsWith("MEMBER:")) {
            handleMemberReceived(data.mid(7));
        } else if (data.startsWith("DELETE_MEMBER:")) {
            handleDeleteMemberReceived(data.mid(14));
        } else if (data.startsWith("WORD:")) {
            game->handleWordReceived(data.mid(5));
        } else if (data.startsWith("GUESS:")) {
            game->processGuess(data.mid(6).at(0), false);
        } else if (data.startsWith("PASS")) {
            game->startTurn();
        } else if (data.startsWith("WIN:")) {
            const QStringList parts = data.mid(4).split(':');
            const QString winner = parts.value(0);
            const QString answer = parts.value(1);
            game->endGame(winner, answer);
        } else if (data.startsWith("LOSE")) {
            game->endGame("ALL_LOSE");
        }
    }
}

/*
 * 새로운 클라이언트 접속 시 호출되는 슬롯 (방장용)
 */
void MainWindow::on_newClientConnection()
{
    tcpSocket = tcpServer->nextPendingConnection();
    expectedDisconnect = false;
    // 한 명만 받으므로 서버 리스닝 종료
    tcpServer->close();

    connect(tcpSocket, &QTcpSocket::readyRead, this, &MainWindow::onReadyRead, Qt::UniqueConnection);
    connect(tcpSocket, &QTcpSocket::errorOccurred, this, &MainWindow::on_socketError, Qt::UniqueConnection);

    if(chatMgr) delete chatMgr;
    chatMgr = new ChatManager(tcpSocket, ui->chat, this);

    // 게임 화면으로 전환 및 사이즈 조정
    this->layout()->setSizeConstraint(QLayout::SetNoConstraint);
    this->setMinimumSize(0, 0);
    this->setMaximumSize(16777215, 16777215);
    ui->stackedWidget->setCurrentIndex(6);
    this->resize(962, 569);
    this->updateGeometry();

    // 초기 정보 동기화
    sendLocalUserInfo();
    sendDatabaseSnapshot();

    // 방장은 단어를 먼저 보냄
    game->startAsSetter();
    ui->statusbar->showMessage("상대방이 접속했습니다. 게임을 시작합니다.", 3000);
}

/*
 * 서버 접속 성공 시 호출되는 슬롯 (게스트용)
 */
void MainWindow::on_connectedToServer()
{
    expectedDisconnect = false;
    connect(tcpSocket, &QTcpSocket::readyRead, this, &MainWindow::onReadyRead, Qt::UniqueConnection);
    connect(tcpSocket, &QTcpSocket::errorOccurred, this, &MainWindow::on_socketError, Qt::UniqueConnection);

    if(chatMgr) delete chatMgr;
    chatMgr = new ChatManager(tcpSocket, ui->chat, this);

    // 게임 화면으로 전환
    this->layout()->setSizeConstraint(QLayout::SetNoConstraint);
    this->setMinimumSize(0, 0);
    this->setMaximumSize(16777215, 16777215);
    ui->stackedWidget->setCurrentIndex(6);
    this->resize(962, 569);
    this->updateGeometry();

    // 초기 정보 동기화
    sendLocalUserInfo();
    sendDatabaseSnapshot();

    // 게스트는 단어를 기다림
    game->startAsGuesser();
    ui->statusbar->showMessage("서버에 연결되었습니다. 게임을 시작합니다.", 3000);
}

/*
 * 채팅 버튼 클릭 시 호출되는 슬롯
 */
void MainWindow::on_chatButton_clicked() {
    if(chatMgr && !ui->chatInput->text().isEmpty()){
        chatMgr->sendMessage(currentUser.nickName, ui->chatInput->text());
        ui->chatInput->clear();
    }
}

/*
 * 회원가입 화면으로 전환하는 슬롯
 */
void MainWindow::on_toRegisterButton_clicked() {
    ui->regIdLineEdit->clear(); ui->regPwdLineEdit->clear(); ui->regNickLineEdit->clear();
    ui->stackedWidget->setCurrentIndex(1);
    this->adjustSize();
}

/*
 * 검색 화면(랭킹/조회)을 보여주는 함수
 */
void MainWindow::showSearchScreen() {
    ui->stackedWidget->setCurrentIndex(2);
    this->adjustSize();
}

/*
 * 이전 화면으로 돌아가는 취소 버튼 슬롯
 */
void MainWindow::on_cancelButton_clicked() {
    ui->stackedWidget->setCurrentIndex(0);
    this->adjustSize();
}

/*
 * 로그인 화면으로 전환하는 슬롯
 */
void MainWindow::on_toLoginButton_clicked() {
    if (currentUser.id.isEmpty()) ui->stackedWidget->setCurrentIndex(0);
    else ui->stackedWidget->setCurrentIndex(3);
    this->adjustSize();
}

/*
 * 로그인 버튼 클릭 시 호출되는 슬롯
 */
void MainWindow::on_loginButton_clicked() {
    QString id = ui->idLineEdit->text();
    QString pwd = ui->pwLineEdit->text();
    if (DatabaseManager::instance().loginUser(id, pwd, currentUser)) {
        updateLobbyLabels();
        QMessageBox::information(this, "로그인 성공", currentUser.nickName + "님, 행맨 경기장에 오신 걸 환영합니다!");
        ui->stackedWidget->setCurrentIndex(3);
        this->adjustSize();
    } else {
        QMessageBox::warning(this, "로그인 실패", "앗, 아이디나 비밀번호가 맞지 않아요. 다시 한 번 도전해 주세요!");
    }
}

/*
 * 회원가입 버튼 클릭 시 호출되는 슬롯
 */
void MainWindow::on_registerButton_clicked() {
    QString id = ui->regIdLineEdit->text();
    QString pwd = ui->regPwdLineEdit->text();
    QString nickName = ui->regNickLineEdit->text();
    if (id.isEmpty() || pwd.isEmpty() || nickName.isEmpty()) {
        QMessageBox::warning(this, "회원가입 실패", "아이디, 비밀번호, 닉네임을 모두 채워 주세요!");
        return;
    }
    if (DatabaseManager::instance().registerUser(id, pwd, nickName)) {
        MemberRecord member{id, pwd, nickName, 0, 0};
        sendMemberRecord(member); // 다른 클라이언트에 전파 (필요시)
        QMessageBox::information(this, "회원가입 성공", nickName + "님 등록 완료! 이제 바로 행맨에 뛰어들 수 있어요!");
        ui->stackedWidget->setCurrentIndex(0);
        this->adjustSize();
    } else {
        QMessageBox::warning(this, "회원가입 실패", "이미 사용 중인 아이디나 닉네임이에요. 다른 이름으로 다시 가볼까요?");
    }
}

/*
 * 전체 랭킹 조회 버튼 클릭 슬롯
 */
void MainWindow::on_rankButton_clicked() {
    QVector<UserInfo> ranks = DatabaseManager::instance().getRanking();
    fillRankingTable(ranks);
}

/*
 * 닉네임 검색 버튼 클릭 슬롯
 */
void MainWindow::on_searchButton_clicked() {
    QString searchNick = ui->searchLineEdit->text();
    QVector<UserInfo> ranks = DatabaseManager::instance().getRanking();
    for (int i = 0; i < ranks.size(); ++i) {
        if (ranks[i].nickName == searchNick) {
            fillRankingTable(QVector<UserInfo>{ranks[i]}, true);
            ui->rankTableWidget->setItem(0, 0, new QTableWidgetItem(QString::number(i + 1)));
            return;
        }
    }
    ui->rankTableWidget->setRowCount(0);
    QMessageBox::information(this, "검색 결과", "해당 닉네임을 찾지 못했어요.");
}

/*
 * 방 만들기 버튼 클릭 슬롯 (서버 리스닝 시작)
 */
void MainWindow::on_createRoomButton_clicked() {
    amIHost = true;
    if (tcpSocket && tcpSocket->state() != QAbstractSocket::UnconnectedState) {
        expectedDisconnect = true;
        tcpSocket->abort();
    }
    if (!tcpServer) {
        tcpServer = new QTcpServer(this);
        connect(tcpServer, &QTcpServer::newConnection, this, &MainWindow::on_newClientConnection);
    }
    if (tcpServer->isListening()) tcpServer->close();
    if (tcpServer->listen(QHostAddress::Any, 7777)) {
        ui->hostIpLabel->setText(QString("내 IP: %1").arg(getLocalIpAddress()));
        ui->stackedWidget->setCurrentIndex(4);
        this->adjustSize();
    } else {
        QMessageBox::critical(this, "방 만들기 실패", "포트 7777을 열 수 없어요. 기존 방을 닫고 다시 시도해 주세요!");
    }
}

/*
 * 입장하기 버튼 클릭 슬롯 (IP 입력 화면으로 전환)
 */
void MainWindow::on_enterRoomButton_clicked() {
    amIHost = false;
    ui->lineEdit->clear(); ui->lineEdit_2->clear(); ui->lineEdit_3->clear(); ui->lineEdit_4->clear();
    ui->stackedWidget->setCurrentIndex(5);
    this->adjustSize();
    ui->lineEdit->setFocus();
}

/*
 * 특정 IP로 접속을 시도하는 버튼 슬롯
 */
void MainWindow::on_connectButton_clicked() {
    QString targetIp = QString("%1.%2.%3.%4").arg(ui->lineEdit->text()).arg(ui->lineEdit_2->text()).arg(ui->lineEdit_3->text()).arg(ui->lineEdit_4->text());
    if (ui->lineEdit->text().isEmpty() || ui->lineEdit_2->text().isEmpty() ||
        ui->lineEdit_3->text().isEmpty() || ui->lineEdit_4->text().isEmpty()) {
        QMessageBox::warning(this, "접속 실패", "상대방 IP 네 칸을 모두 입력해 주세요!");
        return;
    }
    if (!tcpSocket) {
        tcpSocket = new QTcpSocket(this);
        connect(tcpSocket, &QTcpSocket::connected, this, &MainWindow::on_connectedToServer, Qt::UniqueConnection);
        connect(tcpSocket, &QTcpSocket::errorOccurred, this, &MainWindow::on_socketError, Qt::UniqueConnection);
    }
    if (tcpSocket->state() != QAbstractSocket::UnconnectedState) {
        tcpSocket->abort();
    }
    expectedDisconnect = false;
    tcpSocket->connectToHost(targetIp, 7777);
}

/*
 * 소켓 에러 발생 시 처리 슬롯
 */
void MainWindow::on_socketError(QAbstractSocket::SocketError socketError) {
    if (!tcpSocket) return;

    if (socketError == QAbstractSocket::RemoteHostClosedError) {
        if (expectedDisconnect) {
            return;
        }

        disableAllLetterButtons();
        QMessageBox::warning(this, "연결 종료", "상대방과의 연결이 종료되었습니다.");
        exitRoom();
        return;
    }

    QMessageBox::critical(this, "통신 오류", tcpSocket->errorString());
}

/*
 * 방장 대기 화면에서 로비로 돌아가는 버튼 슬롯
 */
void MainWindow::on_backFromHostButton_clicked() {
    if (tcpServer) tcpServer->close();
    ui->stackedWidget->setCurrentIndex(3);
}

/*
 * 접속 화면에서 로비로 돌아가는 버튼 슬롯
 */
void MainWindow::on_backFromJoinButton_clicked() {
    if (tcpSocket) {
        expectedDisconnect = true;
        tcpSocket->abort();
    }
    ui->stackedWidget->setCurrentIndex(3);
}

/*
 * 회원정보 관리 화면으로 전환하는 슬롯
 */
void MainWindow::on_logoutButton_clicked() {
    ui->memberNickLineEdit->setText(currentUser.nickName);
    ui->stackedWidget->setCurrentIndex(7);
    this->adjustSize();
}

/*
 * 로그아웃을 수행하고 로그인 화면으로 돌아가는 슬롯
 */
void MainWindow::on_memberLogoutButton_clicked() {
    currentUser = UserInfo();
    enemyNickName.clear();
    enemyWinRate = 0.0;
    ui->stackedWidget->setCurrentIndex(0);
}

/*
 * 닉네임 변경 버튼 클릭 슬롯
 */
void MainWindow::on_changeNickButton_clicked() {
    const QString newNickName = ui->memberNickLineEdit->text().trimmed();
    if (newNickName.isEmpty()) {
        QMessageBox::warning(this, "닉네임 변경 실패", "새 닉네임을 입력해 주세요.");
        return;
    }

    if (DatabaseManager::instance().changeNickName(currentUser.id, newNickName, currentUser)) {
        updateLobbyLabels();
        updatePlayerLabels();
        MemberRecord member;
        if (DatabaseManager::instance().getMemberRecord(currentUser.id, member)) {
            sendMemberRecord(member);
        }
        QMessageBox::information(this, "닉네임 변경 완료", "좋아요! 새 닉네임으로 바뀌었습니다.");
    } else {
        QMessageBox::warning(this, "닉네임 변경 실패", "이미 사용 중인 닉네임이거나 변경할 수 없는 닉네임이에요.");
    }
}

/*
 * 회원 탈퇴 버튼 클릭 슬롯
 */
void MainWindow::on_deleteAccountButton_clicked() {
    const int result = QMessageBox::question(
        this,
        "회원탈퇴 확인",
        "정말 탈퇴할까요?\n탈퇴하면 현재 계정 정보와 전적이 삭제됩니다.",
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (result != QMessageBox::Yes) return;

    const QString deletedId = currentUser.id;
    if (DatabaseManager::instance().deleteUser(deletedId)) {
        sendDeleteMember(deletedId);
        currentUser = UserInfo();
        enemyNickName.clear();
        enemyWinRate = 0.0;
        QMessageBox::information(this, "회원탈퇴 완료", "회원탈퇴가 완료되었습니다.");
        ui->stackedWidget->setCurrentIndex(0);
        this->adjustSize();
    } else {
        QMessageBox::warning(this, "회원탈퇴 실패", "탈퇴 처리 중 문제가 발생했습니다. 다시 시도해 주세요.");
    }
}

/*
 * 회원 정보 화면에서 로비로 돌아가는 버튼 슬롯
 */
void MainWindow::on_memberBackButton_clicked() {
    ui->stackedWidget->setCurrentIndex(3);
    this->adjustSize();
}

/*
 * 로비에서 랭킹 화면으로 전환하는 슬롯
 */
void MainWindow::on_lobbySearchButton_clicked() {
    on_rankButton_clicked();
    ui->stackedWidget->setCurrentIndex(2);
}

/*
 * IP 입력 시 3자리가 채워지면 다음 입력 칸으로 포커스를 이동시키는 슬롯
 */
void MainWindow::moveToNextIpField(const QString &text) {
    QLineEdit *currentEdit = qobject_cast<QLineEdit*>(sender());
    if (!currentEdit || text.length() < 3) return;
    if (currentEdit == ui->lineEdit) ui->lineEdit_2->setFocus();
    else if (currentEdit == ui->lineEdit_2) ui->lineEdit_3->setFocus();
    else if (currentEdit == ui->lineEdit_3) ui->lineEdit_4->setFocus();
}

/*
 * 현재 기기의 로컬 IP 주소를 추출하는 함수
 */
QString MainWindow::getLocalIpAddress() {
    QList<QHostAddress> list = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : list) {
        if (address != QHostAddress::LocalHost && address.toIPv4Address()) {
            QString ip = address.toString();
            if (ip.startsWith("172.29")) continue; // WSL 가상 IP 제외
            return ip;
        }
    }
    return QHostAddress(QHostAddress::LocalHost).toString();
}

/*
 * 로비 UI의 사용자 정보 라벨들을 업데이트하는 함수
 */
void MainWindow::updateLobbyLabels() {
    ui->lobbyNickLabel->setText(currentUser.nickName);
    int total = currentUser.win + currentUser.lose;
    ui->lobbyTotalLabel->setText(QString("%1전").arg(total));
    ui->lobbyWinLabel->setText(QString("%1승").arg(currentUser.win));
    ui->lobbyLoseLabel->setText(QString("%1패").arg(currentUser.lose));
    ui->lobbyRateLabel->setText(QString("승률 : %1%").arg(currentUser.winRate, 0, 'f', 1));
}

/*
 * 게임 화면 내 플레이어 이름 및 승률 라벨을 업데이트하는 함수
 */
void MainWindow::updatePlayerLabels() {
    const QString myRate = QString::number(currentUser.winRate, 'f', 1) + "%";
    const QString enemyNameText = enemyNickName.isEmpty() ? "상대 닉네임" : enemyNickName;
    const QString enemyRateText = QString::number(enemyWinRate, 'f', 1) + "%";

    ui->myName->setText(currentUser.nickName);
    ui->bigMyName->setText(currentUser.nickName);
    ui->myWinRate->setText(myRate);

    ui->enemyName->setText(enemyNameText);
    ui->bigEnemyName->setText(enemyNameText);
    ui->enemyWinRate->setText(enemyNickName.isEmpty() ? "-" : enemyRateText);
}

/*
 * 랭킹 테이블 위젯을 채우는 함수
 */
void MainWindow::fillRankingTable(const QVector<UserInfo> &ranks, bool) {
    ui->rankTableWidget->setLayoutDirection(Qt::LeftToRight);
    ui->rankTableWidget->setColumnCount(4);
    ui->rankTableWidget->setRowCount(ranks.size());
    ui->rankTableWidget->verticalHeader()->setVisible(false);
    ui->rankTableWidget->horizontalHeader()->setVisible(true);
    ui->rankTableWidget->horizontalHeader()->setLayoutDirection(Qt::LeftToRight);
    ui->rankTableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->rankTableWidget->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->rankTableWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->rankTableWidget->setHorizontalHeaderLabels(QStringList() << "순위" << "닉네임" << "승률" << "전적");

    for (int i = 0; i < ranks.size(); ++i) {
        ui->rankTableWidget->setItem(i, 0, new QTableWidgetItem(QString::number(i + 1)));
        ui->rankTableWidget->setItem(i, 1, new QTableWidgetItem(ranks[i].nickName));
        ui->rankTableWidget->setItem(i, 2, new QTableWidgetItem(QString::number(ranks[i].winRate, 'f', 1) + "%"));
        ui->rankTableWidget->setItem(i, 3, new QTableWidgetItem(QString("%1승 %2패").arg(ranks[i].win).arg(ranks[i].lose)));
    }
}

/*
 * 필드 인코딩 함수
 */
static QString encodeField(const QString &value) {
    return QString::fromLatin1(value.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

/*
 * 필드 디코딩 함수
 */
static QString decodeField(const QString &value) {
    return QString::fromUtf8(QByteArray::fromBase64(value.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

/*
 * 소켓을 통해 메시지를 전송하는 함수
 */
void MainWindow::sendMessage(const QString &msg) {
    if (tcpSocket && tcpSocket->state() == QAbstractSocket::ConnectedState) {
        QByteArray block = msg.toUtf8() + '\n';
        tcpSocket->write(block);
        tcpSocket->flush();
    }
}

/*
 * 자신의 유저 정보(닉네임, 승률)를 상대방에게 전송하는 함수
 */
void MainWindow::sendLocalUserInfo() {
    if (currentUser.id.isEmpty()) return;
    sendMessage(QString("INFO:%1:%2")
                    .arg(encodeField(currentUser.nickName))
                    .arg(QString::number(currentUser.winRate, 'f', 1)));
}

/*
 * 회원 레코드 정보를 전송하는 함수 (동기화용)
 */
void MainWindow::sendMemberRecord(const MemberRecord &member) {
    sendMessage(QString("MEMBER:%1:%2:%3:%4:%5:%6")
                    .arg(encodeField(member.id))
                    .arg(encodeField(member.pwd))
                    .arg(encodeField(member.nickName))
                    .arg(member.win)
                    .arg(member.lose)
                    .arg(member.updatedAt));
}

/*
 * 회원 삭제 정보를 전송하는 함수 (동기화용)
 */
void MainWindow::sendDeleteMember(const QString &id) {
    sendMessage("DELETE_MEMBER:" + encodeField(id));
}

/*
 * 전체 데이터베이스 스냅샷을 상대방에게 전송하여 동기화하는 함수
 */
void MainWindow::sendDatabaseSnapshot() {
    const QVector<MemberRecord> records = DatabaseManager::instance().getAllMemberRecords();
    for (const MemberRecord &member : records) {
        sendMemberRecord(member);
    }
    const QStringList deletedIds = DatabaseManager::instance().getDeletedMemberIds();
    for (const QString &id : deletedIds) {
        sendDeleteMember(id);
    }
}

/*
 * 수신된 상대방 유저 정보를 처리하는 함수
 */
void MainWindow::handleInfoReceived(const QString &payload) {
    const QStringList parts = payload.split(':');
    if (parts.size() < 2) return;

    enemyNickName = decodeField(parts[0]);
    enemyWinRate = parts[1].toDouble();
    updatePlayerLabels();
}

/*
 * 수신된 회원 레코드를 처리하여 로컬 DB에 저장하는 함수
 */
void MainWindow::handleMemberReceived(const QString &payload) {
    const QStringList parts = payload.split(':');
    if (parts.size() < 6) return;

    MemberRecord member;
    member.id = decodeField(parts[0]);
    member.pwd = decodeField(parts[1]);
    member.nickName = decodeField(parts[2]);
    member.win = parts[3].toInt();
    member.lose = parts[4].toInt();
    member.updatedAt = parts[5].toLongLong();
    DatabaseManager::instance().upsertMemberRecord(member);
}

/*
 * 수신된 회원 삭제 정보를 처리하는 함수
 */
void MainWindow::handleDeleteMemberReceived(const QString &payload) {
    const QString id = decodeField(payload);
    DatabaseManager::instance().deleteUser(id);
}

/*
 * 방에서 나가고 로비로 돌아가는 함수
 */
void MainWindow::exitRoom() {
    expectedDisconnect = true;
    if (tcpSocket) {
        tcpSocket->disconnectFromHost();
    }
    if (tcpServer && tcpServer->isListening()) tcpServer->close();

    ui->stackedWidget->setCurrentIndex(3);
    adjustSize();
}

/*
 * 행맨 단계 이미지를 렌더링하는 함수
 */
static QPixmap renderHangmanStage(int wrongCount, const QSize &targetSize) {
    const int width = qMax(360, targetSize.width());
    const int height = qMax(260, targetSize.height());
    QPixmap pixmap(width, height);
    pixmap.fill(QColor("#f8fafc"));

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    // 행맨 구조물 그리기
    const int baseY = height - 28;
    const int poleX = width / 3;
    const int topY = 30;
    const int beamEndX = width * 2 / 3;
    const int ropeX = beamEndX;
    const int ropeBottomY = topY + 25;

    QPen woodPen(QColor("#5b4636"), 12, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(woodPen);
    painter.drawLine(poleX - 90, baseY, poleX + 125, baseY);
    painter.drawLine(poleX, baseY, poleX, topY);
    painter.drawLine(poleX, topY, beamEndX, topY);
    painter.drawLine(ropeX, topY, ropeX, ropeBottomY);

    QPen bracePen(QColor("#7c5f46"), 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(bracePen);
    painter.drawLine(poleX, topY + 42, poleX + 55, topY);

    // 사람 그리기
    QPen bodyPen(QColor("#111827"), 9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QBrush skinBrush(QColor("#ffe0b2"));

    const int headRadius = 25;
    const QPoint headCenter(ropeX, ropeBottomY + headRadius);
    const QPoint neck(ropeX, headCenter.y() + headRadius + 1);
    const QPoint waist(ropeX, neck.y() + 68);

    if (wrongCount >= 1) {
        painter.setPen(QPen(QColor("#111827"), 7));
        painter.setBrush(skinBrush);
        painter.drawEllipse(headCenter, headRadius, headRadius);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor("#111827"), 3));

        painter.drawEllipse(headCenter.x() - 10, headCenter.y() - 5, 4, 4);
        painter.drawEllipse(headCenter.x() + 6, headCenter.y() - 5, 4, 4);
        painter.drawArc(headCenter.x() - 10, headCenter.y() + 4, 20, 12, 0, -180 * 16);
    }

    painter.setPen(bodyPen);
    if (wrongCount >= 2) painter.drawLine(neck, waist);
    if (wrongCount >= 3) painter.drawLine(neck.x(), neck.y() + 18, neck.x() - 38, neck.y() + 60);
    if (wrongCount >= 4) painter.drawLine(neck.x(), neck.y() + 18, neck.x() + 38, neck.y() + 60);
    if (wrongCount >= 5) painter.drawLine(waist, waist + QPoint(-28, 47));
    if (wrongCount >= 6) painter.drawLine(waist, waist + QPoint(28, 47));

    painter.setPen(QPen(QColor("#94a3b8"), 2));
    painter.drawRoundedRect(QRect(8, 8, width - 16, height - 16), 14, 14);
    return pixmap;
}

/*
 * 게임 UI 요소들을 초기화하는 함수
 */
void MainWindow::initGameUI() {
    QList<QPushButton*> buttons = ui->page_7->findChildren<QPushButton*>();
    for (QPushButton* btn : buttons) {
        if (btn->objectName().endsWith("Button") && btn->objectName().length() == 7) {
            btn->disconnect();
            connect(btn, &QPushButton::clicked, this, [this, btn]() {
                QChar clickedLetter = btn->text().at(0);
                sendMessage("GUESS:" + QString(clickedLetter));
                game->processGuess(clickedLetter, true);
            });
        }
    }

    // 폰트 및 라벨 설정
    QFont hangmanFont("Consolas");
    hangmanFont.setStyleHint(QFont::Monospace);
    ui->hangmanField->setFont(hangmanFont);
    ui->hangmanField->setText(QString());
    ui->hangmanField->setMinimumSize(360, 238);
    ui->hangmanField->setMaximumHeight(286);
    ui->hangmanField->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    ui->hangmanField->setScaledContents(false);

    QFont wordFont("Arial");
    wordFont.setBold(true);
    wordFont.setPointSize(20);
    ui->hangmanWord->setFont(wordFont);
    ui->hangmanWord->setMinimumHeight(60);
    ui->hangmanWord->setMaximumHeight(60);
    ui->hangmanWord->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    ui->hangmanWord->setAlignment(Qt::AlignCenter);
    ui->hangmanWord->setWordWrap(false);
    ui->hangmanWord->setText("대 기 중 . . .");
    ui->topicTextLabel->setText("주제: 대기중");
    
    updatePlayerLabels();
    applyGamePanelStyles();
    updateTurnIndicators(false);
    updateHangmanDraw(0);
    resetLetterButtonStyles();
    ui->chat->clear();

    ui->myProgressBar->setMaximum(30);
    ui->enemyProgressBar->setMaximum(30);
    ui->myProgressBar->setValue(0);
    ui->enemyProgressBar->setValue(0);
}

/*
 * 행맨 그림 영역을 업데이트하는 함수
 */
void MainWindow::updateHangmanDraw(int wrongCount) {
    ui->hangmanField->setPixmap(renderHangmanStage(wrongCount, ui->hangmanField->size()));
}

/*
 * 주제 라벨 텍스트를 업데이트하는 함수
 */
void MainWindow::updateTopicLabel(const QString &topic) {
    ui->topicTextLabel->setText("주제: " + topic);
}

/*
 * 정답 단어 라벨(언더바 포함)을 업데이트하는 함수
 */
void MainWindow::updateWordLabel(const QString &displayWord) {
    QString spacedWord;
    for (int i = 0; i < displayWord.length(); ++i) {
        spacedWord.append(displayWord.at(i));
        if (i < displayWord.length() - 1) spacedWord.append("   ");
    }

    QFont font = ui->hangmanWord->font();
    font.setPointSize(28);
    font.setLetterSpacing(QFont::PercentageSpacing, 104);
    const int availableWidth = qMax(220, ui->hangmanWord->width() - 48);
    while (font.pointSize() > 20 && QFontMetrics(font).horizontalAdvance(spacedWord) > availableWidth) {
        font.setPointSize(font.pointSize() - 1);
    }
    ui->hangmanWord->setFont(font);
    ui->hangmanWord->setText(spacedWord);
}

/*
 * 행맨 상태 텍스트를 설정하는 함수
 */
void MainWindow::setHangmanStatusText(const QString &text) {
    ui->hangmanWord->setText(text);
}

/*
 * 선택된 알파벳 버튼의 스타일을 정답/오답에 따라 변경하는 함수
 */
void MainWindow::markLetterButton(const QChar &letter, bool correct) {
    QString btnName = QString(letter).toLower() + "Button";
    QPushButton *btn = ui->page_7->findChild<QPushButton*>(btnName);
    if (!btn) return;

    const QString bgColor = correct ? "#dbeafe" : "#fee2e2";
    const QString borderColor = correct ? "#2563eb" : "#dc2626";
    const QString textColor = correct ? "#1d4ed8" : "#b91c1c";

    btn->setText(QString(letter).toUpper());
    btn->setStyleSheet(QString(
        "QPushButton { background:%1; color:%3; border:2px solid %2; border-radius:6px; font-weight:700; }"
        "QPushButton:disabled { background:%1; color:%3; border:2px solid %2; }")
                           .arg(bgColor, borderColor, textColor));
    btn->setEnabled(false);
}

/*
 * 모든 알파벳 버튼의 스타일을 기본 상태로 초기화하는 함수
 */
void MainWindow::resetLetterButtonStyles() {
    QList<QPushButton*> buttons = ui->page_7->findChildren<QPushButton*>();
    for (QPushButton* btn : buttons) {
        if (btn->objectName().endsWith("Button") && btn->objectName().length() == 7) {
            btn->setText(btn->objectName().left(1).toUpper());
            btn->setStyleSheet(
                "QPushButton { background:#ffffff; color:#111827; border:1px solid #cbd5e1; border-radius:6px; font-weight:700; }"
                "QPushButton:hover { background:#f1f5f9; border-color:#64748b; }"
                "QPushButton:disabled { background:#e5e7eb; color:#94a3b8; border:1px solid #cbd5e1; }");
        }
    }
}

/*
 * 게임 추측 로그를 채팅창에 추가하는 함수
 */
void MainWindow::appendGuessLog(const QChar &letter, bool correct, bool isMine) {
    const QString who = isMine ? "나" : "상대";
    const QString result = correct ? "정답" : "오답";
    QListWidgetItem *item = new QListWidgetItem(QString("%1: %2 선택 - %3").arg(who, QString(letter), result));
    item->setForeground(QColor("#7c3aed"));
    item->setTextAlignment(Qt::AlignCenter);
    ui->chat->addItem(item);
    ui->chat->scrollToBottom();
}

/*
 * 현재 턴 주인에 따라 UI 강조 표시를 업데이트하는 함수
 */
void MainWindow::updateTurnIndicators(bool isMyTurn) {
    const QString activeStyle = "QLabel { background:#fef3c7; color:#92400e; border:2px solid #f59e0b; border-radius:8px; padding:8px; font-weight:700; }";
    const QString idleStyle = "QLabel { background:#f8fafc; color:#334155; border:1px solid #cbd5e1; border-radius:8px; padding:8px; font-weight:700; }";
    ui->bigMyName->setStyleSheet(isMyTurn ? activeStyle : idleStyle);
    ui->bigEnemyName->setStyleSheet(isMyTurn ? idleStyle : activeStyle);
}

/*
 * 게임 패널 및 각종 위젯의 테마 스타일을 적용하는 함수
 */
void MainWindow::applyGamePanelStyles() {
    ui->page_7->setStyleSheet("QWidget#page_7 { background:#0f172a; }");
    ui->verticalLayoutWidget->setStyleSheet("QWidget#verticalLayoutWidget { background:#111827; border:1px solid #334155; border-radius:12px; }");
    ui->chat->setStyleSheet("QListWidget { background:#f8fafc; color:#111827; border:2px solid #334155; border-radius:10px; padding:8px; }");
    const QString infoStyle = "QLabel { background:#172033; color:#e5e7eb; border:1px solid #334155; border-radius:8px; padding:7px; font-weight:700; }";
    ui->myName->setStyleSheet(infoStyle);
    ui->enemyName->setStyleSheet(infoStyle);
    ui->myWinRate->setStyleSheet(infoStyle);
    ui->enemyWinRate->setStyleSheet(infoStyle);
    ui->label_17->setStyleSheet("QLabel { color:#93c5fd; font-weight:700; }");
    ui->label_19->setStyleSheet("QLabel { color:#93c5fd; font-weight:700; }");
    ui->topicTextLabel->setStyleSheet("QLabel { background:#172033; border:1px solid #38bdf8; border-radius:9px; padding:8px; font-weight:800; color:#e0f2fe; }");
    ui->hangmanField->setStyleSheet("QLabel { background:#f8fafc; border:2px solid #38bdf8; border-radius:12px; padding:6px; }");
    ui->hangmanWord->setStyleSheet("QLabel { background:#020617; border:2px solid #a78bfa; border-radius:12px; padding:8px; color:#f8fafc; font-weight:900; }");
    ui->myProgressBar->setStyleSheet("QProgressBar { border:1px solid #334155; border-radius:6px; background:#1e293b; } QProgressBar::chunk { background:#22c55e; border-radius:6px; }");
    ui->enemyProgressBar->setStyleSheet("QProgressBar { border:1px solid #334155; border-radius:6px; background:#1e293b; } QProgressBar::chunk { background:#f97316; border-radius:6px; }");
}

/*
 * 모든 알파벳 버튼을 비활성화하는 함수
 */
void MainWindow::disableAllLetterButtons() {
    QList<QPushButton*> buttons = ui->page_7->findChildren<QPushButton*>();
    for (QPushButton* btn : buttons) {
        if (btn->objectName().endsWith("Button") && btn->objectName().length() == 7) {
            btn->setEnabled(false);
        }
    }
}

/*
 * 이미 추측된 글자를 제외하고 모든 알파벳 버튼을 활성화하는 함수
 */
void MainWindow::enableAllLetterButtons(const QSet<QChar> &guessedLetters) {
    QList<QPushButton*> buttons = ui->page_7->findChildren<QPushButton*>();
    for (QPushButton* btn : buttons) {
        if (btn->objectName().endsWith("Button") && btn->objectName().length() == 7) {
            if (!guessedLetters.contains(btn->text().at(0))) {
                btn->setEnabled(true);
            }
        }
    }
}

/*
 * 특정 알파벳 버튼을 비활성화하는 함수
 */
void MainWindow::disableLetterButton(const QChar &letter) {
    QString btnName = QString(letter).toLower() + "Button";
    QPushButton *btn = ui->page_7->findChild<QPushButton*>(btnName);
    if (btn) btn->setEnabled(false);
}

/*
 * 게임 진행 프로그레스 바(타이머 바) 값을 설정하는 함수
 */
void MainWindow::setGameProgress(int myValue, int enemyValue) {
    ui->myProgressBar->setValue(myValue);
    ui->enemyProgressBar->setValue(enemyValue);
}
