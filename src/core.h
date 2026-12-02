#pragma once
#include <QtCore>
#include <QtNetwork>
#include <cmath>
enum class FlightMode: quint8 { Idle, Armed, Takeoff, Cruise, Return, Land, Fault };
enum class LinkState { Normal, Degraded, Lost, Recovering };
QString modeName(FlightMode mode);
QString linkName(LinkState state);
QString modeTitle(FlightMode mode);
QString linkTitle(LinkState state);
constexpr quint8 CMD_AUTONOMOUS=0x80;
QString commandName(quint8 command);
Q_DECLARE_METATYPE(FlightMode)
Q_DECLARE_METATYPE(LinkState)
struct ProtocolHeader {
    quint8 magic=0xa7,version=1,len=0;
    quint16 seq=0;
    quint8 sysid=1,msgid=0;
    quint16 checksum=0;
};
struct Frame { ProtocolHeader header; QByteArray payload; };
class MyProtocolParser {
public:
    enum Message: quint8 { TelemetryMessage=1, Command=2, Ack=3, Registration=4, RecoveryProbe=5 };
    static quint16 crc16(const QByteArray &bytes);
    static QByteArray encode(quint16 seq,quint8 sysid,quint8 msgid,const QByteArray &payload,quint8 version=1);
    static bool decode(const QByteArray &bytes,Frame &frame,QString &reason);
};
struct Telemetry {
    double lat=55.75,lon=37.61,alt=0;
    qint64 timestamp=0;
    FlightMode mode=FlightMode::Idle;
    bool sensorFault=false,autonomous=false;
};
Q_DECLARE_METATYPE(Telemetry)
QByteArray encodeTelemetry(const Telemetry &t);
bool decodeTelemetry(const QByteArray &bytes,Telemetry &t);
QByteArray encodeRegistration(quint32 address,quint16 port);
bool decodeRegistration(const QByteArray &bytes,quint32 &address,quint16 &port);
class FlightStateMachine: public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    FlightMode mode() const { return current_; }
    bool requestTransition(FlightMode next);
    static bool allowed(FlightMode from,FlightMode to);
    void rollback(FlightMode previous);
    void sensorFault();
    void autonomousReturn();
signals:
    void modeChanged(FlightMode mode);
    void transitionRejected(QString reason);
private:
    void enter(FlightMode next);
    FlightMode current_=FlightMode::Idle;
};
class TelemetryValidator {
public:
    bool validate(int sysid,const Telemetry &t,qint64 now,QString &reason);
    bool isFresh(qint64 timestamp,qint64 now) const { return now-timestamp<=2000 && timestamp-now<=500; }
    bool quarantined(int sysid,qint64 now) const;
private:
    struct State { bool hasLast=false; double alt=0; qint64 last=0,quarantineUntil=0; int bad=0; };
    QMap<int,State> sources_;
};
class LinkMonitor: public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    LinkState state() const { return state_; }
    void onPacketReceived(qint64 now);
    void check(qint64 now);
signals:
    void linkStateChanged(LinkState state);
private:
    void change(LinkState state);
    LinkState state_=LinkState::Lost; qint64 last_=0;
};
struct PendingCommand { quint32 token=0; quint8 command=0; double height=30; int attempts=0; qint64 sent=0; };
Q_DECLARE_METATYPE(PendingCommand)
class CommandTracker: public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    bool busy() const { return waiting_; }
    quint32 sendCommand(quint8 command,double height,qint64 now);
    bool onAckReceived(quint32 token,quint8 command,bool accepted);
    void checkPending(qint64 now);
signals:
    void transmit(PendingCommand command);
    void acknowledged(quint8 command,bool accepted);
    void commandTimedOut(quint8 command,QString reason);
private:
    PendingCommand pending_;
    bool waiting_=false;
    quint32 nextToken_=QRandomGenerator::global()->generate();
};
class MyProtocolManager: public QObject {
    Q_OBJECT
public:
    explicit MyProtocolManager(QObject *parent=nullptr);
    bool start();
    void sendCommand(PendingCommand command);
signals:
    void telemetryReceived(int sysid,Telemetry data);
    void ackReceived(quint32 token,quint8 command,bool accepted);
    void recoveryAttempt();
    void malformed(QString reason);
    void sequenceGap(int count);
private:
    QUdpSocket socket_; quint16 seq_=0;
    bool hasSeq_=false; quint16 lastSeq_=0; qint64 lastPacket_=0;
    QTimer registration_;
};
struct LogRecord { QString time,severity; int sysid; QString message; };
class FlightLogger: public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    void write(QString severity,int sysid,QString message);
    bool saveToFile(const QString &path) const;
signals:
    void recorded(QString line);
private:
    QList<LogRecord> records_;
};
class TelemetryModel: public QObject {
    Q_OBJECT
public:
    explicit TelemetryModel(QObject *parent=nullptr);
    bool start() { return manager_.start(); }
    FlightMode mode() const { return fsm_.mode(); }
    LinkState link() const { return link_.state(); }
    bool canCommand(FlightMode mode) const;
    bool requestTransition(FlightMode mode,double height=30,bool confirmed=false);
public slots:
    void accept(int sysid,Telemetry data);
signals:
    void telemetryChanged(Telemetry data);
    void modeChanged(FlightMode mode);
    void linkStateChanged(LinkState state);
    void event(QString severity,int sysid,QString reason);
    void status(QString text,bool error);
    void qualityChanged(quint64 received,quint64 errors,quint64 lost);
    void autonomousChanged(bool active);
    void commandAvailabilityChanged();
private:
    void tick();
    void quality();
    MyProtocolManager manager_; FlightStateMachine fsm_; TelemetryValidator validator_;
    LinkMonitor link_; CommandTracker tracker_; QTimer timer_;
    FlightMode beforeCommand_=FlightMode::Idle;
    bool sensorFaultActive_=false,autonomyRequested_=false,autonomous_=false;
    quint64 received_=0,errors_=0,lost_=0;
};
