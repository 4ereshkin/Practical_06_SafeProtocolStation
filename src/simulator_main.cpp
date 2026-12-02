#include "uavsimulator.h"
int main(int argc,char **argv){
    QApplication app(argc,argv);QCommandLineParser parser;parser.addHelpOption();
    parser.addOption({"ack","Вероятность подтверждения полётных команд, %","percent","50"});parser.process(app);
    UavSimulator simulator(parser.value("ack").toInt());simulator.show();return app.exec();
}
