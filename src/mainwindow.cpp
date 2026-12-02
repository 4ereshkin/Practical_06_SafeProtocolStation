#include "mainwindow.h"
MainWindow::MainWindow() {
    setWindowTitle("Практика 6 — вариант 3");resize(1050,720);
    auto root=new QWidget;auto l=new QVBoxLayout(root);setCentralWidget(root);
    auto title=new QLabel("Надёжность НСУ · MyProtocol / CRC-16 / ACK");title->setStyleSheet("font-size:22px;font-weight:bold");l->addWidget(title);
    auto state=new QHBoxLayout;l->addLayout(state);mode_=new QLabel("Idle");mode_->setObjectName("modeIndicator");link_=new QLabel("Lost — связь отсутствует");link_->setObjectName("linkIndicator");state->addWidget(mode_);state->addWidget(link_);
    mode_->setStyleSheet("background:#d0d0d0;padding:16px");link_->setStyleSheet("background:#f8b5b5;padding:16px");
    telemetry_=new QLabel("Телеметрия не поступала");l->addWidget(telemetry_);
    quality_=new QLabel("Принято: 0 · ошибок: 0 · потеряно seq: 0");l->addWidget(quality_);
    autonomous_=new QLabel("Борт: управление с НСУ");autonomous_->setObjectName("autonomousIndicator");l->addWidget(autonomous_);
    auto commands=new QHBoxLayout;l->addLayout(commands);height_=new QDoubleSpinBox;height_->setRange(1,5000);height_->setValue(30);height_->setSuffix(" м");commands->addWidget(height_);
    const QList<QPair<FlightMode,QString>> names{{FlightMode::Armed,"Подготовить"},{FlightMode::Takeoff,"Взлёт"},{FlightMode::Cruise,"Крейсерский"},{FlightMode::Return,"Возврат"},{FlightMode::Land,"Посадка"},{FlightMode::Fault,"Стоп"}};
    for(auto entry:names) {
        auto b=new QPushButton(entry.second);buttons_[entry.first]=b;commands->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,m=entry.first]{
            bool confirmed=false;
            if(model_.link()==LinkState::Degraded) {confirmed=QMessageBox::question(this,"Канал деградирует","Отправить команду при деградации канала?")==QMessageBox::Yes;if(!confirmed)return;}
            model_.requestTransition(m,height_->value(),confirmed);
        });
    }
    status_=new QLabel("Запустите эмулятор, затем нажмите «Подготовить»");status_->setWordWrap(true);l->addWidget(status_);
    auto controls=new QHBoxLayout;l->addLayout(controls);auto save=new QPushButton("Экспорт CSV");controls->addWidget(save);
    connect(save,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getSaveFileName(this,"Журнал","safe-flight.csv","CSV (*.csv)");if(!path.isEmpty()&&!logger_.saveToFile(path))QMessageBox::warning(this,"Ошибка","Не удалось сохранить журнал");});
    log_=new QListWidget;l->addWidget(log_,1);
    connect(&model_,&TelemetryModel::event,&logger_,&FlightLogger::write);
    connect(&logger_,&FlightLogger::recorded,this,[this](QString s){log_->addItem(s);while(log_->count()>200)delete log_->takeItem(0);log_->scrollToBottom();});
    connect(&model_,&TelemetryModel::status,this,[this](QString s,bool error){status_->setText(s);status_->setStyleSheet(error?"color:#b00020":"color:#176b3a");});
    connect(&model_,&TelemetryModel::modeChanged,this,[this](FlightMode m){mode_->setText(modeName(m));const auto c=m==FlightMode::Idle?"#d0d0d0":m==FlightMode::Armed?"#ffe28a":m==FlightMode::Fault?"#f8b5b5":"#a7e4ba";mode_->setStyleSheet(QString("background:%1;padding:16px").arg(c));});
    connect(&model_,&TelemetryModel::linkStateChanged,this,[this](LinkState s){
        link_->setText(linkName(s));QString color=s==LinkState::Normal?"#a7e4ba":s==LinkState::Degraded?"#ffe28a":s==LinkState::Lost?"#f8b5b5":"#b4d7fa";
        link_->setStyleSheet("padding:16px;background:"+color);

    });
    connect(&model_,&TelemetryModel::telemetryChanged,this,[this](Telemetry t){telemetry_->setText(QString("Последняя телеметрия: широта %1 · долгота %2 · высота %3 м · режим в пакете: %4").arg(t.lat,0,'f',7).arg(t.lon,0,'f',7).arg(t.alt,0,'f',2).arg(modeName(t.mode)));});
    connect(&model_,&TelemetryModel::qualityChanged,this,[this](quint64 received,quint64 errors,quint64 lost){quality_->setText(QString("Принято: %1 · ошибок: %2 · потеряно seq: %3").arg(received).arg(errors).arg(lost));});
    connect(&model_,&TelemetryModel::autonomousChanged,this,[this](bool active){autonomous_->setText(active?"Борт в автономном режиме: RTL":"Борт: управление с НСУ");});
    connect(&model_,&TelemetryModel::commandAvailabilityChanged,this,&MainWindow::refreshCommands);
    refreshCommands();model_.start();
}
void MainWindow::refreshCommands() {for(auto it=buttons_.begin();it!=buttons_.end();++it)it.value()->setEnabled(model_.canCommand(it.key()));}
