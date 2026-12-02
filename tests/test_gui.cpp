#include <QtTest>
#include "mainwindow.h"
#include "uavsimulator.h"
class GuiTests:public QObject {
    Q_OBJECT
    static QPushButton *button(QWidget &w,const QString &text) {for(auto b:w.findChildren<QPushButton*>())if(b->text()==text)return b;return nullptr;}
    static bool labelContains(QWidget &w,const QString &text) {for(auto l:w.findChildren<QLabel*>())if(l->text().contains(text))return true;return false;}
private slots:
    void endToEnd() {
        UavSimulator simulator;simulator.show();simulator.findChild<QSpinBox*>()->setValue(100);
        MainWindow window;window.show();auto takeoff=button(window,"Взлёт"),arm=button(window,"Подготовить"),land=button(window,"Посадка");
        QVERIFY(takeoff&&arm&&land);QVERIFY(!takeoff->isEnabled());QVERIFY(!arm->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(arm->isEnabled(),4000);
        QTest::mouseClick(arm,Qt::LeftButton);QTRY_VERIFY(takeoff->isEnabled());
        window.findChild<QDoubleSpinBox*>()->setValue(1);
        QTest::mouseClick(takeoff,Qt::LeftButton);QTRY_VERIFY_WITH_TIMEOUT(land->isEnabled(),4000);
        QTest::mouseClick(button(simulator,"Испортить координаты (999°)"),Qt::LeftButton);
        QTRY_VERIFY(labelContains(window,"отклонено: 1"));
        QTest::mouseClick(button(simulator,"Повредить пакет (CRC)"),Qt::LeftButton);
        QTRY_VERIFY(labelContains(window,"повреждено: 1"));
        auto checks=simulator.findChildren<QCheckBox*>();checks[1]->setChecked(true);
        QTRY_VERIFY(labelContains(window,"Fault"));QTRY_VERIFY(land->isEnabled());QVERIFY(!takeoff->isEnabled());
        QVERIFY(window.grab().save("safe-fault-screenshot.png"));
        QTest::mouseClick(land,Qt::LeftButton);QTRY_VERIFY_WITH_TIMEOUT(arm->isEnabled(),4000);checks[1]->setChecked(false);
        checks[0]->setChecked(false);QTRY_VERIFY_WITH_TIMEOUT(labelContains(window,"Degraded"),2500);
        QTRY_VERIFY_WITH_TIMEOUT(labelContains(window,"Lost"),3500);QVERIFY(!arm->isEnabled());
        // Close only the one-time warning; the station remains alive.
        for(auto box:window.findChildren<QMessageBox*>())box->accept();
        QVERIFY(window.grab().save("safe-lost-screenshot.png"));
        checks[0]->setChecked(true);QTRY_VERIFY_WITH_TIMEOUT(arm->isEnabled(),3000);
        QVERIFY(window.grab().save("safe-restored-screenshot.png"));
        // Deterministic no-ACK scenario using the real UDP command path.
        QTest::mouseClick(arm,Qt::LeftButton);QTRY_VERIFY(takeoff->isEnabled());
        simulator.findChild<QSpinBox*>()->setValue(0);QTest::mouseClick(takeoff,Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(labelContains(window,"Подтверждение не получено"),4500);
        QTRY_VERIFY(takeoff->isEnabled());
    }
};
QTEST_MAIN(GuiTests)
#include "test_gui.moc"
