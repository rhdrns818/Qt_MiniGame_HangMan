#include "mainwindow.h"

#include <QApplication>

/*
 * QApplication을 생성하고 메인 윈도우를 표시한 뒤 이벤트 루프를 실행합니다.
 */
int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    MainWindow w;
    w.show();
    return QCoreApplication::exec();
}
