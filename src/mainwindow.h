#pragma once
#include <QtWidgets>
#include "core.h"
class MainWindow: public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
private:
    void refreshCommands();
    TelemetryModel model_; FlightLogger logger_;
    QLabel *mode_,*link_,*telemetry_,*quality_,*status_;
    QDoubleSpinBox *height_;
    QListWidget *log_;
    QMap<FlightMode,QPushButton*> buttons_;
    bool lostDialogShown_=false;
};
