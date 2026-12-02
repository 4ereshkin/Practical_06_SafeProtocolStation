#include <QtTest>
#include <limits>
#include "core.h"
class Tests:public QObject {
    Q_OBJECT
private slots:
    void stateMachine() {
        FlightStateMachine f;QSignalSpy rejected(&f,&FlightStateMachine::transitionRejected);
        QCOMPARE(f.mode(),FlightMode::Idle);QVERIFY(!f.requestTransition(FlightMode::Takeoff));QCOMPARE(rejected.count(),1);
        QVERIFY(f.requestTransition(FlightMode::Armed));QVERIFY(f.requestTransition(FlightMode::Takeoff));
        f.rollback(FlightMode::Armed);QCOMPARE(f.mode(),FlightMode::Armed);
        f.sensorFault();QCOMPARE(f.mode(),FlightMode::Fault);QVERIFY(!f.requestTransition(FlightMode::Takeoff));
        QVERIFY(f.requestTransition(FlightMode::Land));QVERIFY(f.requestTransition(FlightMode::Idle));
    }
    void registrationPayload() {
        const auto address=QHostAddress(QHostAddress::LocalHost).toIPv4Address();quint32 decoded;quint16 port;
        auto bytes=encodeRegistration(address,14650);QCOMPARE(bytes.size(),6);
        QVERIFY(decodeRegistration(bytes,decoded,port));QCOMPARE(decoded,address);QCOMPARE(port,quint16(14650));
        QVERIFY(!decodeRegistration({},decoded,port));QVERIFY(!decodeRegistration(encodeRegistration(address,0),decoded,port));
    }
    void validation() {
        TelemetryValidator v;Telemetry t;t.timestamp=100000;QString reason;
        QVERIFY(v.validate(1,t,100000,reason));t.timestamp+=100;t.lat=999;QVERIFY(!v.validate(1,t,100100,reason));
        t.lat=55;t.alt=800;QVERIFY(!v.validate(1,t,100100,reason));
        t.alt=-1;QVERIFY(!v.validate(1,t,100100,reason));QVERIFY(v.quarantined(1,100101));
        t.alt=0;t.timestamp=100200;QVERIFY(!v.validate(1,t,100200,reason));QVERIFY(v.validate(2,t,100200,reason));
        t.timestamp=110101;QVERIFY(v.validate(1,t,110101,reason));
        t.timestamp+=100;t.alt=std::numeric_limits<double>::quiet_NaN();QVERIFY(!v.validate(1,t,t.timestamp,reason));
        QVERIFY(!v.isFresh(100,3000));QVERIFY(!v.isFresh(4000,3000));
    }
    void rejectedDoesNotUpdateModel() {
        TelemetryModel model;QSignalSpy updates(&model,&TelemetryModel::telemetryChanged);
        Telemetry t;t.timestamp=QDateTime::currentMSecsSinceEpoch();model.accept(1,t);QCOMPARE(updates.count(),1);
        t.timestamp++;t.lat=999;model.accept(1,t);QCOMPARE(updates.count(),1);
        t.lat=55;t.alt=800;model.accept(1,t);QCOMPARE(updates.count(),1);
    }
    void linkHierarchy() {
        LinkMonitor l;QSignalSpy spy(&l,&LinkMonitor::linkStateChanged);QCOMPARE(l.state(),LinkState::Lost);
        l.check(10000);QCOMPARE(l.state(),LinkState::Lost);l.onPacketReceived(10000);QCOMPARE(l.state(),LinkState::Recovering);
        l.onPacketReceived(10100);QCOMPARE(l.state(),LinkState::Normal);l.check(11100);QCOMPARE(l.state(),LinkState::Degraded);
        l.check(13100);QCOMPARE(l.state(),LinkState::Lost);l.onPacketReceived(13200);QCOMPARE(l.state(),LinkState::Recovering);
        l.onPacketReceived(13300);QCOMPARE(l.state(),LinkState::Normal);QCOMPARE(spy.count(),6);
    }
    void retryThreeAttemptsAndAck() {
        CommandTracker tracker;QSignalSpy sent(&tracker,&CommandTracker::transmit),timeouts(&tracker,&CommandTracker::commandTimedOut);
        tracker.sendCommand(quint8(FlightMode::Takeoff),30,100);QCOMPARE(sent.count(),1);
        tracker.checkPending(1100);QCOMPARE(sent.count(),2);QVERIFY(tracker.busy());
        tracker.checkPending(2100);QCOMPARE(sent.count(),3);tracker.checkPending(3100);QCOMPARE(timeouts.count(),1);QVERIFY(!tracker.busy());
        auto token=tracker.sendCommand(quint8(FlightMode::Land),30,3200);QVERIFY(!tracker.onAckReceived(token,quint8(FlightMode::Takeoff),true));
        QVERIFY(tracker.onAckReceived(token,quint8(FlightMode::Land),true));QVERIFY(!tracker.busy());QVERIFY(!tracker.onAckReceived(token,quint8(FlightMode::Land),true));
        tracker.checkPending(5000);QCOMPARE(timeouts.count(),1);
    }
    void crcAndProtocol() {
        QCOMPARE(MyProtocolParser::crc16("123456789"),quint16(0x29b1));Telemetry t;t.timestamp=12345;
        auto bytes=MyProtocolParser::encode(65535,1,1,encodeTelemetry(t));Frame f;QString reason;
        QVERIFY(MyProtocolParser::decode(bytes,f,reason));QCOMPARE(f.header.seq,quint16(65535));Telemetry result;QVERIFY(decodeTelemetry(f.payload,result));QCOMPARE(result.timestamp,t.timestamp);
        bytes[10]=char(quint8(bytes[10])^0x40);QVERIFY(!MyProtocolParser::decode(bytes,f,reason));QVERIFY(reason.contains("CRC"));
        QVERIFY(!MyProtocolParser::decode(MyProtocolParser::encode(0,1,1,encodeTelemetry(t),2),f,reason));
        QVERIFY(!MyProtocolParser::decode("short",f,reason));
        auto valid=MyProtocolParser::encode(0,1,1,encodeTelemetry(t));QVERIFY(!MyProtocolParser::decode(valid+"x",f,reason));
    }
    void startupPolicyAndFault() {
        TelemetryModel model;QCOMPARE(model.mode(),FlightMode::Idle);QCOMPARE(model.link(),LinkState::Lost);
        QVERIFY(!model.canCommand(FlightMode::Armed));QVERIFY(!model.requestTransition(FlightMode::Takeoff));
        Telemetry t;t.timestamp=QDateTime::currentMSecsSinceEpoch();model.accept(1,t);t.timestamp++;model.accept(1,t);
        QCOMPARE(model.link(),LinkState::Normal);QVERIFY(model.canCommand(FlightMode::Armed));
        t.timestamp++;t.sensorFault=true;model.accept(1,t);QCOMPARE(model.mode(),FlightMode::Fault);
        QVERIFY(!model.canCommand(FlightMode::Takeoff));QVERIFY(model.canCommand(FlightMode::Land));
    }
    void udpSequenceWrapAndCorruption() {
        MyProtocolManager manager;QSignalSpy telemetry(&manager,&MyProtocolManager::telemetryReceived),gaps(&manager,&MyProtocolManager::sequenceGap),bad(&manager,&MyProtocolManager::malformed);
        QVERIFY(manager.start());QUdpSocket sender;QVERIFY(sender.bind(QHostAddress::LocalHost,14651));Telemetry t;t.timestamp=QDateTime::currentMSecsSinceEpoch();
        auto send=[&](quint16 seq){sender.writeDatagram(MyProtocolParser::encode(seq,1,1,encodeTelemetry(t)),QHostAddress::LocalHost,14650);};
        send(65534);send(1);QTRY_COMPARE(telemetry.count(),2);QCOMPARE(gaps.count(),1);QCOMPARE(gaps[0][0].toInt(),2);
        send(1);send(0);QTest::qWait(10);QCOMPARE(telemetry.count(),2);
        auto bytes=MyProtocolParser::encode(2,1,1,encodeTelemetry(t));bytes[10]=char(bytes[10]^1);sender.writeDatagram(bytes,QHostAddress::LocalHost,14650);
        QTRY_COMPARE(bad.count(),1);QCOMPARE(telemetry.count(),2);
    }
    void csv() {
        FlightLogger logger;logger.write("critical",1,"CRC; \"ошибка\"");QTemporaryDir d;auto path=d.filePath("log.csv");QVERIFY(logger.saveToFile(path));
        QFile f(path);QVERIFY(f.open(QIODevice::ReadOnly));auto bytes=f.readAll();QVERIFY(bytes.contains("critical"));QVERIFY(bytes.contains("\"\""));
    }
};
QTEST_GUILESS_MAIN(Tests)
#include "test_core.moc"
