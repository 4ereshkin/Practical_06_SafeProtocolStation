#pragma once
#include <QtWidgets>
#include "core.h"
class MainWindow:public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool demo=false);
private:
    void refreshCommands();
    TelemetryModel model_;FlightLogger logger_;
    QLabel *mode_,*link_,*telemetry_,*quality_,*status_,*autonomous_;
    QDoubleSpinBox *height_;
    QListWidget *log_;
    QMap<FlightMode,QPushButton*> buttons_;
};
