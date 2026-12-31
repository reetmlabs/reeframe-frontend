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
    parser.addOption({"deployment-id", "Coordinator deployment id at /status, empty for none.",
                      "id"});
    parser.addOption({"issuer", "Coordinator token issuer at /status.", "issuer"});
    parser.addOption({"edition", "Edition at /system/license.", "edition"});
    parser.addOption({"camera-prefix", "Put before every camera name, to tell sites apart.",
                      "prefix"});
    parser.addOption({"timezone", "The site's recordings.timezone setting.", "zone"});
    parser.addOption({"system-timezone", "The site's time zone at /system/health.", "zone"});
    parser.addOption({"available-bytes", "Free bytes of the recording storage.", "bytes"});
    parser.addOption({"tls", "Serve HTTPS with test certificate 1, or 2 for a changed one.", "n"});
    parser.addOption({"stopped-restreams", "Give added cameras no running restream."});
    parser.addOption({"setup-token", "Start as a fresh install that needs this setup token.", "token"});
    parser.addOption({"webrtc", "Live sessions: none (404, the default) or silent (an answer that never "
                                "connects).", "mode"});
    parser.process(app);
    if (!parser.isSet("scenario"))
        parser.showHelp(1);

    FakeBackendServer server(parser.value("scenario"), parser.value("port").toUShort());
    if (parser.isSet("deployment-id"))
        server.setDeployment(parser.value("deployment-id"), parser.value("issuer"));
    if (parser.isSet("edition"))
        server.setEdition(parser.value("edition"));
    if (parser.isSet("camera-prefix"))
        server.setCameraPrefix(parser.value("camera-prefix"));
    if (parser.isSet("timezone"))
        server.setTimezone(parser.value("timezone"));
    if (parser.isSet("system-timezone"))
        server.setSystemTimezone(parser.value("system-timezone"));
    if (parser.isSet("available-bytes"))
        server.setAvailableBytes(parser.value("available-bytes").toLongLong());
    if (parser.isSet("tls"))
        server.setTls(parser.value("tls").toInt());
    if (parser.isSet("stopped-restreams"))
        server.setStoppedRestreams(true);
    if (parser.isSet("setup-token"))
        server.setFreshInstall(parser.value("setup-token"));
    if (parser.isSet("webrtc"))
        server.setWebRtc(parser.value("webrtc"));
    QTextStream(stdout) << server.url() << Qt::endl;
    return app.exec();
}
