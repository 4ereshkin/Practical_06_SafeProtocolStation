#include "core.h"
namespace {
void setup(QDataStream &s) { s.setVersion(QDataStream::Qt_6_0); s.setByteOrder(QDataStream::BigEndian); s.setFloatingPointPrecision(QDataStream::DoublePrecision); }
}
QString modeName(FlightMode m) { return QStringList{"Idle","Armed","Takeoff","Cruise","Return","Land","Fault"}.value(int(m),"Unknown"); }
QString linkName(LinkState s) { return QStringList{"Normal","Degraded","Lost","Recovering"}.value(int(s)); }
quint16 MyProtocolParser::crc16(const QByteArray &bytes) {
    quint16 crc=0xffff;
    for(auto byte:bytes) { crc^=quint16(quint8(byte))<<8; for(int i=0;i<8;++i) crc=(crc&0x8000)?quint16((crc<<1)^0x1021):quint16(crc<<1); }
    return crc;
}
QByteArray MyProtocolParser::encode(quint16 seq,quint8 sysid,quint8 msgid,const QByteArray &payload,quint8 version) {
    if(payload.size()>255) return {};
    QByteArray prefix; QDataStream s(&prefix,QIODevice::WriteOnly); setup(s);
    s<<quint8(0xa7)<<version<<quint8(payload.size())<<seq<<sysid<<msgid;
    QByteArray bytes=prefix; QDataStream out(&bytes,QIODevice::Append); setup(out); out<<crc16(prefix+payload); bytes+=payload; return bytes;
}
bool MyProtocolParser::decode(const QByteArray &bytes,Frame &f,QString &reason) {
    if(bytes.size()<9) {reason="Короткий заголовок";return false;}
    QDataStream s(bytes); setup(s); auto &h=f.header;
    s>>h.magic>>h.version>>h.len>>h.seq>>h.sysid>>h.msgid>>h.checksum;
    if(h.magic!=0xa7) {reason="Неверный magic";return false;}
    if(h.version!=1) {reason="Неподдерживаемая версия";return false;}
    if(bytes.size()!=9+h.len) {reason="Неверная длина";return false;}
    f.payload=bytes.mid(9);
    if(crc16(bytes.left(7)+f.payload)!=h.checksum) {reason="Ошибка CRC-16";return false;}
    if(!h.sysid || h.msgid<1 || h.msgid>4) {reason="Неверный sysid/msgid";return false;}
    return true;
}
QByteArray encodeTelemetry(const Telemetry &t) {
    QByteArray bytes; QDataStream s(&bytes,QIODevice::WriteOnly); setup(s);
    s<<t.lat<<t.lon<<t.alt<<t.gnss<<t.timestamp<<quint8(t.mode)<<quint8(t.sensorFault); return bytes;
}
bool decodeTelemetry(const QByteArray &bytes,Telemetry &t) {
    if(bytes.size()!=42) return false; QDataStream s(bytes); setup(s); quint8 mode,fault;
    s>>t.lat>>t.lon>>t.alt>>t.gnss>>t.timestamp>>mode>>fault;
    if(mode>6 || fault>1 || s.status()!=QDataStream::Ok) return false;
    t.mode=FlightMode(mode); t.sensorFault=fault; return true;
}
FlightStateMachine::FlightStateMachine(QObject *parent,int takeoffTimeoutMs):QObject(parent) {
    timeout_.setSingleShot(true); timeout_.setInterval(takeoffTimeoutMs);
    connect(&timeout_,&QTimer::timeout,this,[this]{ if(current_==FlightMode::Takeoff) {emit transitionRejected("Взлёт не завершён за 30 с"); enter(FlightMode::Fault);} });
}
bool FlightStateMachine::allowed(FlightMode from,FlightMode to) {
    switch(from) {
    case FlightMode::Idle:return to==FlightMode::Armed;
    case FlightMode::Armed:return to==FlightMode::Takeoff || to==FlightMode::Fault;
    case FlightMode::Takeoff:return to==FlightMode::Cruise || to==FlightMode::Fault;
    case FlightMode::Cruise:return to==FlightMode::Return || to==FlightMode::Land || to==FlightMode::Fault;
    case FlightMode::Return:return to==FlightMode::Land || to==FlightMode::Fault;
    case FlightMode::Land:return to==FlightMode::Idle || to==FlightMode::Fault;
    case FlightMode::Fault:return to==FlightMode::Land;
    } return false;
}
void FlightStateMachine::enter(FlightMode next) {
    timeout_.stop(); current_=next; if(next==FlightMode::Takeoff) timeout_.start(); emit modeChanged(next);
}
bool FlightStateMachine::requestTransition(FlightMode next,bool linkOk,bool navOk) {
    QString reason;
    if(!linkOk) reason="Нет подтверждённой связи";
    else if(next==FlightMode::Takeoff && !navOk) reason="Навигация недостоверна";
    else if(!allowed(current_,next)) reason=QString("Переход %1 → %2 запрещён").arg(modeName(current_),modeName(next));
    if(!reason.isEmpty()) { emit transitionRejected(reason); return false; }
    enter(next); return true;
}
void FlightStateMachine::rollback(FlightMode previous) {
    // Transport failure rollback is not an operator transition; never clear a sensor fault.
    if(current_!=FlightMode::Fault) enter(previous);
}
void FlightStateMachine::sensorFault() { if(current_!=FlightMode::Fault) enter(FlightMode::Fault); }
bool TelemetryValidator::quarantined(int id,qint64 now) const { return sources_.contains(id) && sources_[id].quarantineUntil>now; }
bool TelemetryValidator::validate(int id,const Telemetry &t,qint64 now,QString &reason) {
    auto &s=sources_[id];
    if(s.quarantineUntil>now) {reason="Данные недоверенные: карантин 10 с";return false;}
    if(s.quarantineUntil) { s=State{}; }
    reason.clear();
    if(!std::isfinite(t.lat)||!std::isfinite(t.lon)||!std::isfinite(t.alt)||!std::isfinite(t.gnss)) reason="NaN/Inf в телеметрии";
    else if(qAbs(t.lat)>90 || qAbs(t.lon)>180 || t.alt<0 || t.alt>5000 || t.gnss<0 || t.gnss>5000) reason="Телеметрия вне диапазона";
    else if(!isFresh(t.timestamp,now)) reason="Устаревший пакет / время из будущего";
    else if(qAbs(t.alt-t.gnss)>50) reason="Барометр и GNSS расходятся более чем на 50 м";
    else if(s.hasLast && t.timestamp<=s.last) reason="Повторное / обратное время";
    else if(s.hasLast && qAbs(t.alt-s.alt)>15.0*(t.timestamp-s.last)/1000.0) reason="Физически невозможный скачок высоты";
    if(!reason.isEmpty()) {
        if(++s.bad>=3) {s.quarantineUntil=now+10000; reason+="; источник в карантине на 10 с";}
        return false;
    }
    s.bad=0; s.hasLast=true; s.alt=t.alt; s.last=t.timestamp; return true;
}
void LinkMonitor::change(LinkState s) {if(s!=state_) {state_=s;emit linkStateChanged(s);}}
void LinkMonitor::onPacketReceived(qint64 now) {
    last_=now;
    if(state_==LinkState::Lost || state_==LinkState::Degraded) change(LinkState::Recovering);
    else if(state_==LinkState::Recovering) change(LinkState::Normal);
}
void LinkMonitor::check(qint64 now) {
    if(!last_ || now-last_>=3000) change(LinkState::Lost);
    else if(now-last_>=1000) change(LinkState::Degraded);
}
quint32 CommandTracker::sendCommand(FlightMode mode,double height,qint64 now) {
    if(busy()) return 0;
    PendingCommand p{++nextToken_,mode,height,1,now}; pending_[p.token]=p; emit transmit(p); return p.token;
}
bool CommandTracker::onAckReceived(quint32 token,FlightMode mode,bool accepted) {
    auto it=pending_.find(token); if(it==pending_.end() || it->mode!=mode) return false;
    pending_.erase(it); emit acknowledged(mode,accepted); return true;
}
void CommandTracker::checkPending(qint64 now) {
    for(auto it=pending_.begin();it!=pending_.end();) {
        if(now-it->sent<1000) {++it;continue;}
        if(it->attempts>=3) { const auto mode=it->mode; it=pending_.erase(it); emit commandTimedOut(mode,"Подтверждение не получено после 3 отправок"); }
        else {it->sent=now;++it->attempts; const auto p=*it; ++it;emit transmit(p);}
    }
}
MyProtocolManager::MyProtocolManager(QObject *parent):QObject(parent) {
    connect(&socket_,&QUdpSocket::readyRead,this,[this] {
        while(socket_.hasPendingDatagrams()) {
            auto d=socket_.receiveDatagram();
            if(d.senderAddress()!=QHostAddress::LocalHost || d.senderPort()!=14651) {emit malformed("Неизвестный UDP источник");continue;}
            Frame f;QString reason;
            if(!MyProtocolParser::decode(d.data(),f,reason)) {emit malformed(reason);continue;}
            if(f.header.sysid!=1) {emit malformed("Ожидался sysid 1");continue;}
            const auto now=QDateTime::currentMSecsSinceEpoch();
            if(hasSeq_ && now-lastPacket_<3000) {
                quint16 delta=quint16(f.header.seq-lastSeq_); if(delta==0 || delta>=32768) continue;
                if(delta>1) emit sequenceGap(delta-1);
            }
            hasSeq_=true;lastSeq_=f.header.seq;lastPacket_=now;
            if(f.header.msgid==MyProtocolParser::TelemetryMessage) {
                Telemetry t; if(decodeTelemetry(f.payload,t)) emit telemetryReceived(1,t); else emit malformed("Некорректная полезная нагрузка телеметрии");
            } else if(f.header.msgid==MyProtocolParser::Ack) {
                if(f.payload.size()!=6) {emit malformed("Неверная длина ACK");continue;}
                QDataStream s(f.payload); setup(s); quint32 token;quint8 mode,accepted;s>>token>>mode>>accepted;
                if(mode>6 || accepted>1) {emit malformed("Неверный ACK");continue;}
                emit ackReceived(token,FlightMode(mode),bool(accepted));
            }
        }
    });
    registration_.setInterval(1000);
    connect(&registration_,&QTimer::timeout,this,[this] {socket_.writeDatagram(MyProtocolParser::encode(seq_++,255,MyProtocolParser::Registration,{}),QHostAddress::LocalHost,14651);});
}
bool MyProtocolManager::start() {
    if(!socket_.bind(QHostAddress::LocalHost,14650)) {emit malformed(socket_.errorString());return false;}
    registration_.start(); return true;
}
void MyProtocolManager::sendCommand(PendingCommand c) {
    QByteArray bytes; QDataStream s(&bytes,QIODevice::WriteOnly); setup(s); s<<c.token<<quint8(c.mode)<<c.height;
    socket_.writeDatagram(MyProtocolParser::encode(seq_++,255,MyProtocolParser::Command,bytes),QHostAddress::LocalHost,14651);
}
void FlightLogger::write(QString severity,int sysid,QString message) {
    LogRecord r{QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),severity,sysid,message};records_.append(r);
    emit recorded(QString("%1 [%2] sysid=%3 %4").arg(r.time,severity).arg(sysid).arg(message));
}
bool FlightLogger::saveToFile(const QString &path) const {
    QSaveFile f(path);if(!f.open(QIODevice::WriteOnly))return false;QTextStream out(&f);out.setGenerateByteOrderMark(true);
    out<<"время;серьёзность;sysid;сообщение\n";
    auto q=[](QString s){s.replace('"',"\"\"");return '"'+s+'"';};
    for(const auto &r:records_) out<<q(r.time)<<';'<<q(r.severity)<<';'<<r.sysid<<';'<<q(r.message)<<'\n';
    out.flush();return f.commit();
}
TelemetryModel::TelemetryModel(QObject *parent):QObject(parent) {
    connect(&manager_,&MyProtocolManager::telemetryReceived,this,&TelemetryModel::accept);
    connect(&manager_,&MyProtocolManager::malformed,this,[this](QString reason){++malformed_;emit event("warning",1,reason);quality();});
    connect(&manager_,&MyProtocolManager::sequenceGap,this,[this](int n){lost_+=n;quality();});
    connect(&manager_,&MyProtocolManager::ackReceived,&tracker_,&CommandTracker::onAckReceived);
    connect(&tracker_,&CommandTracker::transmit,&manager_,&MyProtocolManager::sendCommand);
    connect(&tracker_,&CommandTracker::transmit,this,[this](PendingCommand p){emit event("info",1,QString("Команда %1, token %2, отправка %3/3").arg(modeName(p.mode)).arg(p.token).arg(p.attempts));});
    connect(&tracker_,&CommandTracker::acknowledged,this,[this](FlightMode mode,bool accepted){
        emit event(accepted?"info":"warning",1,"ACK "+modeName(mode)+(accepted?" принят":" отклонён"));
        if(!accepted) fsm_.rollback(beforeCommand_); emit commandAvailabilityChanged();
    });
    connect(&tracker_,&CommandTracker::commandTimedOut,this,[this](FlightMode,QString reason){fsm_.rollback(beforeCommand_);emit event("critical",1,reason);emit status(reason,true);emit commandAvailabilityChanged();});
    connect(&fsm_,&FlightStateMachine::modeChanged,this,[this](FlightMode m){emit modeChanged(m);emit status("Режим: "+modeName(m),m==FlightMode::Fault);emit commandAvailabilityChanged();emit event("info",1,"Режим: "+modeName(m));});
    connect(&fsm_,&FlightStateMachine::transitionRejected,this,[this](QString reason){emit status(reason,true);emit event("warning",1,reason);});
    connect(&link_,&LinkMonitor::linkStateChanged,this,[this](LinkState s){emit linkStateChanged(s);emit commandAvailabilityChanged();emit event(s==LinkState::Lost?"critical":s==LinkState::Degraded?"warning":"info",1,s==LinkState::Normal?"Связь восстановлена":linkName(s));});
    timer_.setInterval(100);connect(&timer_,&QTimer::timeout,this,&TelemetryModel::tick);timer_.start();
}
bool TelemetryModel::canCommand(FlightMode m) const {
    const bool linkOk=link_.state()==LinkState::Normal || link_.state()==LinkState::Degraded;
    return linkOk && !tracker_.busy() && FlightStateMachine::allowed(fsm_.mode(),m) && (m!=FlightMode::Takeoff || navOk_);
}
bool TelemetryModel::requestTransition(FlightMode m,double height,bool confirmed) {
    if(tracker_.busy()) {emit status("Ожидается подтверждение предыдущей команды",true);return false;}
    if(!std::isfinite(height)||height<1||height>5000) {emit status("Высота должна быть 1–5000 м",true);return false;}
    if(link_.state()==LinkState::Degraded && !confirmed) {emit status("Деградация: требуется подтверждение оператора",true);return false;}
    beforeCommand_=fsm_.mode();
    if(!fsm_.requestTransition(m,link_.state()==LinkState::Normal || link_.state()==LinkState::Degraded,navOk_)) return false;
    tracker_.sendCommand(m,height,QDateTime::currentMSecsSinceEpoch()); emit commandAvailabilityChanged();return true;
}
void TelemetryModel::accept(int id,Telemetry t) {
    ++received_; const auto now=QDateTime::currentMSecsSinceEpoch(); QString reason;
    if(!validator_.validate(id,t,now,reason)) {++rejected_;navOk_=false;emit event("warning",id,reason);emit status(reason,true);emit commandAvailabilityChanged();quality();return;}
    navOk_=true;lastValid_=now;link_.onPacketReceived(now);emit telemetryChanged(t);
    if(t.sensorFault && !sensorFaultActive_) fsm_.sensorFault();
    sensorFaultActive_=t.sensorFault;
    if(!tracker_.busy()) {
        if(fsm_.mode()==FlightMode::Takeoff && t.mode==FlightMode::Cruise) fsm_.requestTransition(FlightMode::Cruise);
        if(fsm_.mode()==FlightMode::Land && t.mode==FlightMode::Idle) fsm_.requestTransition(FlightMode::Idle);
    }
    emit commandAvailabilityChanged();quality();
}
void TelemetryModel::quality() {emit qualityChanged(received_,malformed_,rejected_,lost_);}
void TelemetryModel::tick() {
    const auto now=QDateTime::currentMSecsSinceEpoch();link_.check(now);tracker_.checkPending(now);
    if(navOk_ && now-lastValid_>2000) {navOk_=false;emit commandAvailabilityChanged();}
}
