#include "databasemanager.h"

/*
 * 데이터베이스 초기화 함수
 * SQLite 데이터베이스를 열고 필요한 테이블을 생성합니다.
 */
bool DatabaseManager::initDatabase() {
    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName("hangman.db");

    if (!db.open()) {
        qDebug() << "DB 연결 실패:" << db.lastError().text();
        return false;
    }

    QSqlQuery query;
    QString createQuery =
        "CREATE TABLE IF NOT EXISTS Members ("
        "id TEXT PRIMARY KEY, "
        "pwd TEXT NOT NULL, "
        "nickName TEXT NOT NULL UNIQUE, "
        "win INTEGER DEFAULT 0, "
        "lose INTEGER DEFAULT 0, "
        "updatedAt INTEGER DEFAULT 0)";

    if (!query.exec(createQuery)) {
        qDebug() << "테이블 생성 실패:" << query.lastError().text();
        return false;
    }
    if (!query.exec("CREATE TABLE IF NOT EXISTS DeletedMembers (id TEXT PRIMARY KEY)")) {
        qDebug() << "삭제 기록 테이블 생성 실패:" << query.lastError().text();
        return false;
    }
    return true;
}

/*
 * 사용자 회원가입 함수
 */
bool DatabaseManager::registerUser(const QString& id, const QString& pwd, const QString& nickName) {
    QSqlQuery query;

    // id나 nickName이 중복되면 INSERT 실패
    query.prepare("INSERT INTO Members (id, pwd, nickName, win, lose) VALUES (:id, :pwd, :nickName, 0, 0)");
    query.bindValue(":id", id);
    query.bindValue(":pwd", pwd);
    query.bindValue(":nickName", nickName);

    if (!query.exec()) return false;
    
    // 만약 삭제된 멤버 목록에 있었던 아이디라면 삭제 목록에서 제거
    QSqlQuery cleanup;
    cleanup.prepare("DELETE FROM DeletedMembers WHERE id = :id");
    cleanup.bindValue(":id", id);
    cleanup.exec();
    return true;
}

/*
 * 사용자 로그인 함수
 */
bool DatabaseManager::loginUser(const QString& id, const QString& pwd, UserInfo& outUserInfo) {
    QSqlQuery query;
    query.prepare("SELECT nickName, win, lose FROM Members WHERE id = :id AND pwd = :pwd");
    query.bindValue(":id", id);
    query.bindValue(":pwd", pwd);

    if (query.exec() && query.next()) {
        outUserInfo.id = id;
        outUserInfo.nickName = query.value("nickName").toString();
        outUserInfo.win = query.value("win").toInt();
        outUserInfo.lose = query.value("lose").toInt();

        int total = outUserInfo.win + outUserInfo.lose;
        outUserInfo.winRate = (total > 0) ? ((double)outUserInfo.win / total) * 100.0 : 0.0;
        return true;
    }
    return false;
}

/*
 * 게임 결과 업데이트 함수
 */
bool DatabaseManager::updateGameRecord(const QString& id, bool won) {
    if (id.isEmpty()) return false;

    QSqlQuery query;
    query.prepare(won
                      ? "UPDATE Members SET win = win + 1, updatedAt = :updatedAt WHERE id = :id"
                      : "UPDATE Members SET lose = lose + 1, updatedAt = :updatedAt WHERE id = :id");

    query.bindValue(":updatedAt", QDateTime::currentSecsSinceEpoch());
    query.bindValue(":id", id);

    return query.exec() && query.numRowsAffected() > 0;
}

/*
 * 닉네임 변경 함수
 */
bool DatabaseManager::changeNickName(const QString& id, const QString& newNickName, UserInfo& outUserInfo) {
    if (id.isEmpty() || newNickName.isEmpty()) return false;

    QSqlQuery query;
    query.prepare("UPDATE Members SET nickName = :nickName, updatedAt = :updatedAt WHERE id = :id");
    query.bindValue(":nickName", newNickName);
    query.bindValue(":updatedAt", QDateTime::currentSecsSinceEpoch());
    query.bindValue(":id", id);
    if (!query.exec() || query.numRowsAffected() <= 0) return false;

    // 변경된 정보를 다시 조회하여 반환
    QSqlQuery select;
    select.prepare("SELECT nickName, win, lose FROM Members WHERE id = :id");
    select.bindValue(":id", id);
    if (select.exec() && select.next()) {
        outUserInfo.id = id;
        outUserInfo.nickName = select.value("nickName").toString();
        outUserInfo.win = select.value("win").toInt();
        outUserInfo.lose = select.value("lose").toInt();
        const int total = outUserInfo.win + outUserInfo.lose;
        outUserInfo.winRate = (total > 0) ? (static_cast<double>(outUserInfo.win) / total) * 100.0 : 0.0;
        return true;
    }
    return false;
}

/*
 * 삭제된 멤버로 기록하는 함수
 */
bool DatabaseManager::markDeletedMember(const QString& id) {
    if (id.isEmpty()) return false;

    QSqlQuery query;
    query.prepare("INSERT OR IGNORE INTO DeletedMembers (id) VALUES (:id)");
    query.bindValue(":id", id);
    return query.exec();
}

/*
 * 사용자 삭제(회원탈퇴) 함수
 */
bool DatabaseManager::deleteUser(const QString& id) {
    if (id.isEmpty()) return false;
    if (!markDeletedMember(id)) return false;

    QSqlQuery query;
    query.prepare("DELETE FROM Members WHERE id = :id");
    query.bindValue(":id", id);
    return query.exec();
}

/*
 * 멤버 레코드 동기화를 위한 Upsert 함수
 * 데이터를 삽입하되 이미 존재하는 경우 업데이트 시각(updatedAt)을 비교하여 최신 정보로 갱신합니다.
 */
bool DatabaseManager::upsertMemberRecord(const MemberRecord& member) {
    if (member.id.isEmpty() || member.pwd.isEmpty() || member.nickName.isEmpty()) return false;

    // 이미 삭제된 회원이라면 동기화하지 않음
    QSqlQuery deletedCheck;
    deletedCheck.prepare("SELECT id FROM DeletedMembers WHERE id = :id");
    deletedCheck.bindValue(":id", member.id);
    if (deletedCheck.exec() && deletedCheck.next()) return false;

    QSqlQuery query;
    query.prepare(
        "INSERT INTO Members (id, pwd, nickName, win, lose, updatedAt) "
        "VALUES (:id, :pwd, :nickName, :win, :lose, :updatedAt) "
        "ON CONFLICT(id) DO UPDATE SET "
        "pwd = CASE WHEN excluded.updatedAt > Members.updatedAt THEN excluded.pwd ELSE Members.pwd END, "
        "nickName = CASE WHEN excluded.updatedAt > Members.updatedAt THEN excluded.nickName ELSE Members.nickName END, "
        "updatedAt = MAX(Members.updatedAt, excluded.updatedAt), "
        "win = MAX(Members.win, excluded.win), "
        "lose = MAX(Members.lose, excluded.lose)");
    query.bindValue(":id", member.id);
    query.bindValue(":pwd", member.pwd);
    query.bindValue(":nickName", member.nickName);
    query.bindValue(":win", member.win);
    query.bindValue(":lose", member.lose);
    query.bindValue(":updatedAt", member.updatedAt);
    return query.exec();
}

/*
 * @brief 단일 멤버 레코드 조회 함수
 */
bool DatabaseManager::getMemberRecord(const QString& id, MemberRecord& outMember) {
    QSqlQuery query;
    query.prepare("SELECT id, pwd, nickName, win, lose FROM Members WHERE id = :id");
    query.bindValue(":id", id);

    if (query.exec() && query.next()) {
        outMember.id = query.value("id").toString();
        outMember.pwd = query.value("pwd").toString();
        outMember.nickName = query.value("nickName").toString();
        outMember.win = query.value("win").toInt();
        outMember.lose = query.value("lose").toInt();
        return true;
    }
    return false;
}

/*
 * 전체 멤버 레코드 목록 조회 함수
 */
QVector<MemberRecord> DatabaseManager::getAllMemberRecords() {
    QVector<MemberRecord> records;
    QSqlQuery query("SELECT id, pwd, nickName, win, lose FROM Members");

    while (query.next()) {
        MemberRecord member;
        member.id = query.value("id").toString();
        member.pwd = query.value("pwd").toString();
        member.nickName = query.value("nickName").toString();
        member.win = query.value("win").toInt();
        member.lose = query.value("lose").toInt();
        records.append(member);
    }

    return records;
}

/*
 * 삭제된 멤버 아이디 목록 조회 함수
 */
QStringList DatabaseManager::getDeletedMemberIds() {
    QStringList ids;
    QSqlQuery query("SELECT id FROM DeletedMembers");
    while (query.next()) ids << query.value("id").toString();
    return ids;
}

/*
 * 랭킹 목록 조회 함수
 */
QVector<UserInfo> DatabaseManager::getRanking() {
    QVector<UserInfo> rankList;
    QSqlQuery query("SELECT id, nickName, win, lose FROM Members");

    while (query.next()) {
        UserInfo user;
        user.id = query.value("id").toString();
        user.nickName = query.value("nickName").toString();
        user.win = query.value("win").toInt();
        user.lose = query.value("lose").toInt();

        int total = user.win + user.lose;
        user.winRate = (total > 0) ? ((double)user.win / total) * 100.0 : 0.0;
        rankList.append(user);
    }

    // C++에서 승률 기준으로 내림차순 정렬, 승률이 같으면 승수가 높은 순
    std::sort(rankList.begin(), rankList.end(), [](const UserInfo& a, const UserInfo& b) {
        if (a.winRate == b.winRate) return a.win > b.win;
        return a.winRate > b.winRate;
    });

    return rankList;
}

/*
 * 닉네임으로 사용자 검색 함수
 */
UserInfo DatabaseManager::searchUser(const QString& nickName) {
    UserInfo user;

    // 검색 실패 시 빈 ID 반환
    user.id = "";

    QSqlQuery query;
    query.prepare("SELECT win, lose FROM Members WHERE nickName = :nickName");
    query.bindValue(":nickName", nickName);

    if (query.exec() && query.next()) {
        user.nickName = nickName;
        user.win = query.value("win").toInt();
        user.lose = query.value("lose").toInt();

        int total = user.win + user.lose;
        user.winRate = (total > 0) ? ((double)user.win / total) * 100.0 : 0.0;
    }
    return user;
}
