#include "mainwindow.h"
#include "uavsimulator.h"
MainWindow::MainWindow(bool demo) {
    setWindowTitle("Практика 6 · вариант 3");resize(900,620);
    auto root=new QWidget;auto layout=new QVBoxLayout(root);setCentralWidget(root);
    auto indicators=new QHBoxLayout;layout->addLayout(indicators);
    mode_=new QLabel("Режим: ожидание");mode_->setObjectName("modeIndicator");mode_->setProperty("mode",int(FlightMode::Idle));
    link_=new QLabel("Нет связи");link_->setObjectName("linkIndicator");link_->setProperty("state",int(LinkState::Lost));
    mode_->setStyleSheet("background:#d0d0d0;padding:14px;font-size:18px");
    link_->setStyleSheet("background:#f8b5b5;padding:14px;font-size:18px");indicators->addWidget(mode_,1);indicators->addWidget(link_,1);
    auto panels=new QHBoxLayout;layout->addLayout(panels);
    auto station=new QGroupBox("Станция");auto controls=new QVBoxLayout(station);panels->addWidget(station,1);
    telemetry_=new QLabel("Высота: нет данных");controls->addWidget(telemetry_);
    quality_=new QLabel("Пакетов: 0 · ошибок: 0 · пропусков: 0");controls->addWidget(quality_);
    autonomous_=new QLabel("Автономный возврат (RTL)");autonomous_->setObjectName("autonomousIndicator");autonomous_->setVisible(false);controls->addWidget(autonomous_);
    auto altitude=new QHBoxLayout;controls->addLayout(altitude);altitude->addWidget(new QLabel("Высота взлёта:"));
    height_=new QDoubleSpinBox;height_->setRange(1,5000);height_->setValue(5);height_->setSuffix(" м");altitude->addWidget(height_);
    auto commands=new QGridLayout;controls->addLayout(commands);
    const QList<QPair<FlightMode,QString>> names{{FlightMode::Armed,"Подготовить"},{FlightMode::Takeoff,"Взлёт"},{FlightMode::Land,"Посадка"},{FlightMode::Fault,"Стоп"}};
    int i=0;
    for(auto entry:names) {
        auto button=new QPushButton(entry.second);buttons_[entry.first]=button;commands->addWidget(button,i/2,i%2);++i;
        connect(button,&QPushButton::clicked,this,[this,mode=entry.first]{
            const bool degraded=model_.link()==LinkState::Degraded;
            if(degraded && QMessageBox::question(this,"Канал ухудшается","Отправить команду?")!=QMessageBox::Yes)return;
            model_.requestTransition(mode,height_->value(),degraded);
        });
    }
    status_=new QLabel("Дождись связи → Подготовить → Взлёт");status_->setWordWrap(true);controls->addWidget(status_);controls->addStretch();
    if(demo) {
        auto group=new QGroupBox("Эмулятор: проверки варианта 3");auto simulatorLayout=new QVBoxLayout(group);
        simulatorLayout->addWidget(new UavSimulator(100,group));panels->addWidget(group,1);
    }
    auto events=new QHBoxLayout;layout->addLayout(events);events->addWidget(new QLabel("Журнал событий"));events->addStretch();
    auto save=new QPushButton("Сохранить CSV");events->addWidget(save);
    log_=new QListWidget;layout->addWidget(log_,1);
    connect(save,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getSaveFileName(this,"Журнал","flight.csv","CSV (*.csv)");if(!path.isEmpty()&&!logger_.saveToFile(path))QMessageBox::warning(this,"Ошибка","Не удалось сохранить CSV");});
    connect(&model_,&TelemetryModel::event,&logger_,&FlightLogger::write);
    connect(&logger_,&FlightLogger::recorded,this,[this](QString line){log_->addItem(line);while(log_->count()>200)delete log_->takeItem(0);log_->scrollToBottom();});
    connect(&model_,&TelemetryModel::status,this,[this](QString text,bool error){status_->setText(text);status_->setStyleSheet(error?"color:#b00020":"color:#176b3a");});
    connect(&model_,&TelemetryModel::modeChanged,this,[this](FlightMode mode){
        mode_->setText("Режим: "+modeTitle(mode));mode_->setProperty("mode",int(mode));
        const auto color=mode==FlightMode::Idle?"#d0d0d0":mode==FlightMode::Armed?"#ffe28a":mode==FlightMode::Fault?"#f8b5b5":"#a7e4ba";
        mode_->setStyleSheet(QString("background:%1;padding:14px;font-size:18px").arg(color));
    });
    connect(&model_,&TelemetryModel::linkStateChanged,this,[this](LinkState state){
        link_->setText(linkTitle(state));link_->setProperty("state",int(state));
        const auto color=state==LinkState::Normal?"#a7e4ba":state==LinkState::Degraded?"#ffe28a":state==LinkState::Lost?"#f8b5b5":"#b4d7fa";
        link_->setStyleSheet(QString("background:%1;padding:14px;font-size:18px").arg(color));
    });
    connect(&model_,&TelemetryModel::telemetryChanged,this,[this](Telemetry data){telemetry_->setText(QString("Высота: %1 м").arg(data.alt,0,'f',1));});
    connect(&model_,&TelemetryModel::qualityChanged,this,[this](quint64 received,quint64 errors,quint64 lost){quality_->setText(QString("Пакетов: %1 · ошибок: %2 · пропусков: %3").arg(received).arg(errors).arg(lost));});
    connect(&model_,&TelemetryModel::autonomousChanged,autonomous_,&QLabel::setVisible);
    connect(&model_,&TelemetryModel::commandAvailabilityChanged,this,&MainWindow::refreshCommands);
    refreshCommands();model_.start();
}
void MainWindow::refreshCommands(){for(auto it=buttons_.begin();it!=buttons_.end();++it)it.value()->setEnabled(model_.canCommand(it.key()));}
