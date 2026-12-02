#include <QtTest>
#include "mainwindow.h"
#include "uavsimulator.h"
class GuiTests:public QObject {
    Q_OBJECT
    static QPushButton *button(QWidget &w,const QString &text){for(auto b:w.findChildren<QPushButton*>())if(b->text()==text)return b;return nullptr;}
    static bool labelContains(QWidget &w,const QString &text){for(auto l:w.findChildren<QLabel*>())if(l->text().contains(text))return true;return false;}
    static bool logContains(QWidget &w,const QString &text){auto log=w.findChild<QListWidget*>();for(int i=0;i<log->count();++i)if(log->item(i)->text().contains(text))return true;return false;}
private slots:
    void registrationRequired() {
        UavSimulator sim;QUdpSocket ground;QVERIFY(ground.bind(QHostAddress::LocalHost,14650));
        QTest::qWait(250);QVERIFY(!ground.hasPendingDatagrams());
        ground.writeDatagram(MyProtocolParser::encode(1,255,MyProtocolParser::Registration,{}),QHostAddress::LocalHost,14651);
        QTest::qWait(200);QVERIFY(!ground.hasPendingDatagrams());
        auto registration=encodeRegistration(QHostAddress(QHostAddress::LocalHost).toIPv4Address(),ground.localPort());
        ground.writeDatagram(MyProtocolParser::encode(2,255,MyProtocolParser::Registration,registration),QHostAddress::LocalHost,14651);
        QTRY_VERIFY(ground.hasPendingDatagrams());Frame f;QString reason;
        QVERIFY(MyProtocolParser::decode(ground.receiveDatagram().data(),f,reason));QCOMPARE(f.header.msgid,quint8(MyProtocolParser::TelemetryMessage));
    }
    void simpleDemoWindow() {
        MainWindow window(true);window.show();auto sim=window.findChild<UavSimulator*>();QVERIFY(sim);
        QVERIFY(sim->findChildren<QSpinBox*>().isEmpty());QCOMPARE(sim->findChildren<QPushButton*>().size(),1);
        QVERIFY(!button(window,"Крейсерский"));QVERIFY(!button(window,"Возврат"));
        auto takeoff=button(window,"Взлёт"),arm=button(window,"Подготовить"),land=button(window,"Посадка");
        auto mode=window.findChild<QLabel*>("modeIndicator"),link=window.findChild<QLabel*>("linkIndicator");
        QVERIFY(takeoff&&arm&&land&&button(window,"Стоп"));QVERIFY(!takeoff->isEnabled());QVERIFY(mode->styleSheet().contains("#d0d0d0"));
        QTRY_VERIFY_WITH_TIMEOUT(arm->isEnabled(),4000);QVERIFY(window.grab().save("safe-demo-screenshot.png"));
        QTest::mouseClick(arm,Qt::LeftButton);QTRY_VERIFY(takeoff->isEnabled());QVERIFY(mode->styleSheet().contains("#ffe28a"));
        window.findChild<QDoubleSpinBox*>()->setValue(1);QTest::mouseClick(takeoff,Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(land->isEnabled(),4000);QVERIFY(mode->styleSheet().contains("#a7e4ba"));
        sim->findChild<QCheckBox*>("telemetryEnabled")->setChecked(false);
        QTRY_COMPARE_WITH_TIMEOUT(link->property("state").toInt(),int(LinkState::Degraded),2500);
        QTRY_VERIFY(window.findChild<QLabel*>("autonomousIndicator")->isVisible());QTRY_COMPARE(mode->property("mode").toInt(),int(FlightMode::Return));
        QTRY_COMPARE_WITH_TIMEOUT(link->property("state").toInt(),int(LinkState::Lost),3500);QVERIFY(!land->isEnabled());
        QTRY_VERIFY_WITH_TIMEOUT(logContains(window,"попытка восстановления канала"),3000);
        QCOMPARE(link->property("state").toInt(),int(LinkState::Lost));QVERIFY(window.grab().save("safe-lost-screenshot.png"));
        sim->findChild<QCheckBox*>("telemetryEnabled")->setChecked(true);
        QTRY_COMPARE_WITH_TIMEOUT(link->property("state").toInt(),int(LinkState::Normal),3000);QTRY_VERIFY(land->isEnabled());
        QVERIFY(window.grab().save("safe-restored-screenshot.png"));QTest::mouseClick(land,Qt::LeftButton);QTRY_VERIFY(arm->isEnabled());
        sim->findChild<QCheckBox*>("sensorFault")->setChecked(true);
        QTRY_COMPARE(mode->property("mode").toInt(),int(FlightMode::Fault));QVERIFY(mode->styleSheet().contains("#f8b5b5"));QTRY_VERIFY(land->isEnabled());QVERIFY(!takeoff->isEnabled());
        QVERIFY(window.grab().save("safe-fault-screenshot.png"));QTest::mouseClick(land,Qt::LeftButton);QTRY_VERIFY(arm->isEnabled());
        sim->findChild<QCheckBox*>("sensorFault")->setChecked(false);
        QTest::mouseClick(arm,Qt::LeftButton);QTRY_VERIFY(takeoff->isEnabled());sim->setAckProbability(0);
        QTest::mouseClick(takeoff,Qt::LeftButton);QTRY_VERIFY_WITH_TIMEOUT(labelContains(window,"Подтверждение не получено"),4500);QTRY_VERIFY(takeoff->isEnabled());
    }
    void quarantineSource() {
        MainWindow window(true);window.show();auto sim=window.findChild<UavSimulator*>();auto link=window.findChild<QLabel*>("linkIndicator");
        QTRY_COMPARE_WITH_TIMEOUT(link->property("state").toInt(),int(LinkState::Normal),4000);
        QTest::mouseClick(sim->findChild<QPushButton*>("injectBadTelemetry"),Qt::LeftButton);
        QTRY_VERIFY(logContains(window,"источник в карантине на 10 с"));
        QTRY_COMPARE_WITH_TIMEOUT(link->property("state").toInt(),int(LinkState::Lost),4500);
        QVERIFY(!window.findChild<QLabel*>("autonomousIndicator")->isVisible()); // No RTL on the ground.
        QVERIFY(window.grab().save("safe-quarantine-screenshot.png"));
        QTRY_COMPARE_WITH_TIMEOUT(link->property("state").toInt(),int(LinkState::Normal),11000);
        QVERIFY(!labelContains(window,"Данные недоверенные"));
    }
};
QTEST_MAIN(GuiTests)
#include "test_gui.moc"
