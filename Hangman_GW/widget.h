#ifndef WIDGET_H
#define WIDGET_H

#include <QWidget>
#include "databasemanager.h" // 데이터베이스 매니저와 UserInfo 구조체 사용을 위해 필수

QT_BEGIN_NAMESPACE
namespace Ui { class Widget; }
QT_END_NAMESPACE

/**
 * @class Widget
 * @brief 사용자 로그인 및 회원 관리를 담당하는 기본 위젯 클래스
 */
class Widget : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief 생성자
     */
    Widget(QWidget *parent = nullptr);
    
    /**
     * @brief 소멸자
     */
    ~Widget();

private slots:
    /**
     * @brief 로그인 버튼 클릭 이벤트 슬롯
     */
    void on_loginButton_clicked();

    /**
     * @brief 회원가입 화면 전환 버튼 클릭 이벤트 슬롯
     */
    void on_toRegisterButton_clicked();

    /**
     * @brief 이전 화면으로 돌아가는 취소 버튼 클릭 이벤트 슬롯
     */
    void on_cancelButton_clicked();

    /**
     * @brief 실제 회원 등록을 수행하는 버튼 클릭 이벤트 슬롯
     */
    void on_registerButton_clicked();

    /**
     * @brief 전체 랭킹 조회 버튼 클릭 이벤트 슬롯
     */
    void on_rankButton_clicked();

    /**
     * @brief 사용자 검색 버튼 클릭 이벤트 슬롯
     */
    void on_searchButton_clicked();

    /**
     * @brief 다시 로그인 화면으로 돌아가는 버튼 클릭 이벤트 슬롯
     */
    void on_toLoginButton_clicked();

private:
    Ui::Widget *ui;          ///< 디자이너 UI 객체
    UserInfo currentUser;    ///< 현재 로그인한 사용자의 정보를 저장하는 변수
};
#endif // WIDGET_H
