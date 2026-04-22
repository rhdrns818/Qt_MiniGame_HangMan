#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QString>
#include <QStringList>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVariant>
#include <QVector>
#include <QDebug>
#include <QDateTime>

/*
 * 사용자 전적 및 기본 정보를 담는 구조체 (UI 표시용)
 */
struct UserInfo {
    QString id;
    QString nickName;
    int win = 0;
    int lose = 0;
    double winRate = 0.0;
};

/*
 * 사용자 계정 및 동기화용 상세 정보를 담는 구조체
 */
struct MemberRecord {
    QString id;
    QString pwd;
    QString nickName;
    int win = 0;
    int lose = 0;
    qint64 updatedAt = 0;
};

/*
 * SQLite 데이터베이스를 사용하여 사용자 정보를 관리하는 싱글톤 클래스
 * 회원 가입, 로그인, 정보 수정, 랭킹 시스템 및 멀티플레이어 간 데이터 동기화 기능을 관리합니다.
 */
class DatabaseManager {
public:

    //싱글톤 인스턴스 반환 함수
    static DatabaseManager& instance() {
        static DatabaseManager instance;
        return instance;
    }

    //데이터베이스 연결 및 필요한 테이블 생성
    bool initDatabase();

    //새로운 사용자 계정 등록
    bool registerUser(const QString& id, const QString& pwd, const QString& nickName);

    //아이디와 비밀번호를 통한 사용자 인증 및 정보 조회
    bool loginUser(const QString& id, const QString& pwd, UserInfo& outUserInfo);

    //게임 승무패 결과에 따른 전적 업데이트
    bool updateGameRecord(const QString& id, bool won);

    //사용자의 닉네임 변경 및 정보 갱신
    bool changeNickName(const QString& id, const QString& newNickName, UserInfo& outUserInfo);

    //사용자 계정 삭제 (회원 탈퇴)
    bool deleteUser(const QString& id);

    //삭제된 멤버로 기록 (아이디 기반 동기화용)
    bool markDeletedMember(const QString& id);

    //멤버 레코드를 삽입하거나 이미 존재하는 경우 업데이트 (충돌 시 시각 비교)
    bool upsertMemberRecord(const MemberRecord& member);

    //특정 아이디의 회원 레코드 조회
    bool getMemberRecord(const QString& id, MemberRecord& outMember);

    //데이터베이스 내의 모든 회원 레코드 목록 반환
    QVector<MemberRecord> getAllMemberRecords();

    //삭제 처리된 모든 회원 아이디 목록 반환
    QStringList getDeletedMemberIds();

    //승률 및 승수 기준 정렬된 랭킹 리스트 반환
    QVector<UserInfo> getRanking();

    //닉네임을 통한 특정 사용자 전적 검색
    UserInfo searchUser(const QString& nickName);

private:
    DatabaseManager() {}
    ~DatabaseManager() {
        if (db.isOpen()) db.close();
    }
    QSqlDatabase db;
};

#endif // DATABASEMANAGER_H
