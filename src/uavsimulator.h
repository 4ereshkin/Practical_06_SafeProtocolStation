#pragma once
#include <QtWidgets>
#include "core.h"
class UavSimulator: public QWidget {
    Q_OBJECT
public:
    UavSimulator();
private:
    void receive();
    void tick();
    void send(quint8 msgid,QByteArray bytes);
    QUdpSocket socket_;QTimer timer_;
    QCheckBox *running_,*sensor_,*autonomy_;
    QSpinBox *ackProbability_;
    QLabel *status_;
    QHostAddress station_;quint16 stationPort_=0,seq_=0;
    QMap<quint32,QPair<quint8,bool>> processed_;
    Telemetry t_; double target_=30;
    int badCoords_=0; bool jump_=false,corrupt_=false,v2_=false,stale_=false,disagree_=false;
    qint64 registered_=0;
};
