// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "FakeBackendServer.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QTextStream>

// Serves a scenario file as a backend for the end-to-end tests and prints
// its URL on the first line of stdout once it is listening.
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"scenario", "Scenario JSON file.", "path"});
    parser.addOption({"port", "Port to listen on, 0 for any free one.", "port", "0"});
    parser.process(app);
    if (!parser.isSet("scenario"))
        parser.showHelp(1);

    FakeBackendServer server(parser.value("scenario"), parser.value("port").toUShort());
    QTextStream(stdout) << server.url() << Qt::endl;
    return app.exec();
}
