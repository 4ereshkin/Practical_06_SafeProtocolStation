#include "uavsimulator.h"
UavSimulator::UavSimulator() {
    setWindowTitle("Эмулятор БПЛА — практика 6");resize(450,500);auto l=new QVBoxLayout(this);
    status_=new QLabel("Ожидание регистрации НСУ (UDP 14651)");l->addWidget(status_);
    running_=new QCheckBox("Передавать телеметрию, 10 Гц");running_->setChecked(true);l->addWidget(running_);
    sensor_=new QCheckBox("Отказ сенсора");l->addWidget(sensor_);connect(sensor_,&QCheckBox::toggled,this,[this](bool on){if(on)t_.mode=FlightMode::Fault;});
    autonomy_=new QCheckBox("Бортовой RTL при потере регистрации >3 с");l->addWidget(autonomy_);
    auto row=new QHBoxLayout;l->addLayout(row);row->addWidget(new QLabel("Вероятность ACK, %"));ackProbability_=new QSpinBox;ackProbability_->setRange(0,100);ackProbability_->setValue(50);row->addWidget(ackProbability_);
    auto button=[this,l](QString text,auto action){auto b=new QPushButton(text);l->addWidget(b);connect(b,&QPushButton::clicked,this,action);};
    button("Испортить координаты (999°)",[this]{badCoords_=1;});
    button("3 неверных пакета — карантин",[this]{badCoords_=3;});
    button("Прыжок высоты +800 м",[this]{jump_=true;});
    button("Повредить пакет (CRC)",[this]{corrupt_=true;});
    button("Пакет версии 2",[this]{v2_=true;});
    button("Устаревший пакет",[this]{stale_=true;});
    button("Расхождение GNSS +100 м",[this]{disagree_=true;});
    if(!socket_.bind(QHostAddress::LocalHost,14651)) status_->setText("Ошибка bind: "+socket_.errorString());
    connect(&socket_,&QUdpSocket::readyRead,this,&UavSimulator::receive);timer_.setInterval(100);connect(&timer_,&QTimer::timeout,this,&UavSimulator::tick);timer_.start();
}
void UavSimulator::send(quint8 msgid,QByteArray bytes) {
    if(!stationPort_)return;socket_.writeDatagram(MyProtocolParser::encode(seq_++,1,msgid,bytes),station_,stationPort_);
}
void UavSimulator::receive() {
    while(socket_.hasPendingDatagrams()) {
        auto d=socket_.receiveDatagram();Frame f;QString reason;
        if(d.senderAddress()!=QHostAddress::LocalHost || !MyProtocolParser::decode(d.data(),f,reason))continue;
        if(f.header.sysid!=255)continue;
        if(f.header.msgid==MyProtocolParser::Registration) {
            station_=d.senderAddress();stationPort_=d.senderPort();registered_=QDateTime::currentMSecsSinceEpoch();status_->setText("НСУ зарегистрирована: "+QString::number(stationPort_));continue;
        }
        if(d.senderAddress()!=station_ || d.senderPort()!=stationPort_ || !running_->isChecked())continue;
        if(f.header.msgid!=MyProtocolParser::Command || f.payload.size()!=13)continue;
        QDataStream s(f.payload);s.setVersion(QDataStream::Qt_6_0);quint32 token;quint8 mode;double height;s>>token>>mode>>height;
        if(mode>6 || !std::isfinite(height)||height<1||height>5000)continue;
        // Drop the whole command before execution: absent ACK means absent execution in this lab.
        if(QRandomGenerator::global()->bounded(100)>=ackProbability_->value())continue;
        bool accepted;
        if(processed_.contains(token)) {mode=processed_[token].first;accepted=processed_[token].second;}
        else {
            accepted=FlightStateMachine::allowed(t_.mode,FlightMode(mode));
            if(accepted) {t_.mode=FlightMode(mode);target_=height;}
            if(processed_.size()>=1000)processed_.erase(processed_.begin());processed_[token]={mode,accepted};
        }
        QByteArray ack;QDataStream out(&ack,QIODevice::WriteOnly);out.setVersion(QDataStream::Qt_6_0);out<<token<<mode<<quint8(accepted);send(MyProtocolParser::Ack,ack);
    }
}
void UavSimulator::tick() {
    const auto now=QDateTime::currentMSecsSinceEpoch();
    if(autonomy_->isChecked() && registered_ && now-registered_>3000) {t_.mode=FlightMode::Return;status_->setText("Борт в автономном режиме: RTL");}
    if(t_.mode==FlightMode::Takeoff) {t_.alt=qMin(target_,t_.alt+0.5);if(t_.alt>=target_)t_.mode=FlightMode::Cruise;}
    if(t_.mode==FlightMode::Land) {t_.alt=qMax(0.0,t_.alt-0.5);if(t_.alt<=0)t_.mode=FlightMode::Idle;}
    if(!running_->isChecked() || !stationPort_)return;
    Telemetry v=t_;v.timestamp=now;v.gnss=v.alt;v.sensorFault=sensor_->isChecked();
    if(badCoords_>0) {v.lat=999;--badCoords_;}
    if(jump_) {v.alt+=800;v.gnss=v.alt;jump_=false;}
    if(stale_) {v.timestamp-=5000;stale_=false;}
    if(disagree_) {v.gnss+=100;disagree_=false;}
    auto bytes=MyProtocolParser::encode(seq_++,1,MyProtocolParser::TelemetryMessage,encodeTelemetry(v),v2_?2:1);v2_=false;
    if(corrupt_) {bytes[10]=char(quint8(bytes[10])^0x40);corrupt_=false;}
    socket_.writeDatagram(bytes,station_,stationPort_);
}
