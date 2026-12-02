#pragma once
#include <QtWidgets>
#include "core.h"
class UavSimulator:public QWidget {
    Q_OBJECT
public:
    UavSimulator();
private:
    void receive();
    void tick();
    void send(quint8 msgid,QByteArray bytes);
    QUdpSocket socket_;QTimer timer_;
    QCheckBox *running_,*sensor_;QSpinBox *ackProbability_;QLabel *status_;
    QHostAddress station_;quint16 stationPort_=0,seq_=0;
    QMap<quint32,QPair<quint8,bool>> processed_;
    Telemetry t_;double target_=30;int ticks_=0,badCoords_=0;
    bool jump_=false,stale_=false;
};
