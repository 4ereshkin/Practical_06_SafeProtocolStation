#pragma once
#include <QtWidgets>
#include "core.h"
class UavSimulator:public QWidget {
    Q_OBJECT
public:
    explicit UavSimulator(int ackProbability=50,QWidget *parent=nullptr);
    void setAckProbability(int probability){ackProbability_=qBound(0,probability,100);}
private:
    void receive();
    void tick();
    void send(quint8 msgid,QByteArray bytes);
    QUdpSocket socket_;QTimer timer_;
    QCheckBox *running_,*sensor_;QLabel *status_;
    int ackProbability_=50;
    QHostAddress station_;quint16 stationPort_=0,seq_=0;
    QMap<quint32,QPair<quint8,bool>> processed_;
    Telemetry t_;double target_=30;int ticks_=0,badCoords_=0;
};
