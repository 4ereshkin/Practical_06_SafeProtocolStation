#include "uavsimulator.h"
UavSimulator::UavSimulator() {
    setWindowTitle("Эмулятор БПЛА — практика 6, вариант 3");resize(470,360);auto l=new QVBoxLayout(this);
    status_=new QLabel("Ожидание регистрации НСУ (UDP 14651)");status_->setWordWrap(true);l->addWidget(status_);
    running_=new QCheckBox("Канал телеметрии, 10 Гц");running_->setObjectName("telemetryEnabled");running_->setChecked(true);l->addWidget(running_);
    sensor_=new QCheckBox("Отказ сенсора");sensor_->setObjectName("sensorFault");l->addWidget(sensor_);
    connect(sensor_,&QCheckBox::toggled,this,[this](bool on){if(on)t_.mode=FlightMode::Fault;});
    auto row=new QHBoxLayout;l->addLayout(row);row->addWidget(new QLabel("Вероятность ACK команд полёта, %"));
    ackProbability_=new QSpinBox;ackProbability_->setRange(0,100);ackProbability_->setValue(50);row->addWidget(ackProbability_);
    auto button=[this,l](QString text,auto action){auto b=new QPushButton(text);l->addWidget(b);connect(b,&QPushButton::clicked,this,action);};
    button("Испортить координаты (999°)",[this]{badCoords_=1;});
    button("3 неверных пакета — карантин",[this]{badCoords_=3;});
    button("Прыжок высоты +800 м",[this]{jump_=true;});
    button("Устаревший пакет",[this]{stale_=true;});
    l->addWidget(new QLabel("При потере телеметрии НСУ отправляет AUTONOMOUS_RTL.\nБорт продолжает движение и посылает пробы канала каждые 2 с."));
    if(!socket_.bind(QHostAddress::LocalHost,14651))status_->setText("Ошибка bind: "+socket_.errorString());
    connect(&socket_,&QUdpSocket::readyRead,this,&UavSimulator::receive);
    timer_.setInterval(100);connect(&timer_,&QTimer::timeout,this,&UavSimulator::tick);timer_.start();
}
void UavSimulator::send(quint8 msgid,QByteArray bytes) {
    if(stationPort_)socket_.writeDatagram(MyProtocolParser::encode(seq_++,1,msgid,bytes),station_,stationPort_);
}
void UavSimulator::receive() {
    while(socket_.hasPendingDatagrams()) {
        auto d=socket_.receiveDatagram();Frame f;QString reason;
        if(d.senderAddress()!=QHostAddress::LocalHost || !MyProtocolParser::decode(d.data(),f,reason) || f.header.sysid!=255)continue;
        if(f.header.msgid==MyProtocolParser::Registration) {
            quint32 address;quint16 port;
            if(!decodeRegistration(f.payload,address,port) || address!=d.senderAddress().toIPv4Address() || port!=d.senderPort())continue;
            station_=QHostAddress(address);stationPort_=port;
            if(!t_.autonomous)status_->setText("НСУ зарегистрирована: "+station_.toString()+":"+QString::number(stationPort_));
            continue;
        }
        if(!stationPort_ || d.senderAddress()!=station_ || d.senderPort()!=stationPort_)continue;
        if(f.header.msgid==MyProtocolParser::RecoveryProbe && f.payload==QByteArray(1,char(1))) {
            status_->setText("Борт в автономном режиме: RTL. Ответ на пробу получен.");continue;
        }
        if(f.header.msgid!=MyProtocolParser::Command || f.payload.size()!=13)continue;
        QDataStream s(f.payload);s.setVersion(QDataStream::Qt_6_0);quint32 token;quint8 command;double height;s>>token>>command>>height;
        if((command>6 && command!=CMD_AUTONOMOUS) || !std::isfinite(height)||height<1||height>5000)continue;
        // The switch mutes the telemetry uplink. The safety command downlink remains available.
        if(command!=CMD_AUTONOMOUS && (!running_->isChecked() || QRandomGenerator::global()->bounded(100)>=ackProbability_->value()))continue;
        bool accepted;
        if(processed_.contains(token)){command=processed_[token].first;accepted=processed_[token].second;}
        else {
            accepted=command==CMD_AUTONOMOUS || FlightStateMachine::allowed(t_.mode,FlightMode(command));
            if(accepted) {
                if(command==CMD_AUTONOMOUS) {
                    t_.autonomous=true;
                    if(t_.mode==FlightMode::Takeoff || t_.mode==FlightMode::Cruise)t_.mode=FlightMode::Return;
                    status_->setText("Борт в автономном режиме: RTL");
                } else {t_.mode=FlightMode(command);target_=height;t_.autonomous=false;}
            }
            if(processed_.size()>=1000)processed_.erase(processed_.begin());processed_[token]={command,accepted};
        }
        QByteArray ack;QDataStream out(&ack,QIODevice::WriteOnly);out.setVersion(QDataStream::Qt_6_0);out<<token<<command<<quint8(accepted);send(MyProtocolParser::Ack,ack);
    }
}
void UavSimulator::tick() {
    ++ticks_;const auto now=QDateTime::currentMSecsSinceEpoch();
    // Board dynamics run independently of registration, telemetry and ground-station availability.
    if(t_.mode==FlightMode::Takeoff){t_.alt=qMin(target_,t_.alt+0.5);if(t_.alt>=target_)t_.mode=FlightMode::Cruise;}
    if(t_.mode==FlightMode::Cruise || t_.mode==FlightMode::Takeoff){t_.lat+=0.000002;t_.lon+=0.000003;}
    if(t_.mode==FlightMode::Return){t_.lat+=(55.75-t_.lat)*0.02;t_.lon+=(37.61-t_.lon)*0.02;}
    if(t_.mode==FlightMode::Land){t_.alt=qMax(0.0,t_.alt-0.5);if(t_.alt<=0)t_.mode=FlightMode::Idle;}
    if(t_.autonomous && stationPort_ && ticks_%20==0)send(MyProtocolParser::RecoveryProbe,{});
    if(!running_->isChecked() || !stationPort_)return;
    Telemetry v=t_;v.timestamp=now;v.sensorFault=sensor_->isChecked();
    if(badCoords_>0){v.lat=999;--badCoords_;}
    if(jump_){v.alt+=800;jump_=false;}
    if(stale_){v.timestamp-=5000;stale_=false;}
    send(MyProtocolParser::TelemetryMessage,encodeTelemetry(v));
}
