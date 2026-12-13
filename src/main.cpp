// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#include <cstdio>
#include <memory>
#include <string>

#include "base/dbus.h"
#include "base/i18n.h"
#include "panel.h"
#include "shortcut.h"
#include "ui/application.h"

namespace {

constexpr const char *kService = "org.cutefish.Spotlight";
constexpr const char *kPath = "/Spotlight";

void printHelp(const char *program)
{
    std::fprintf(stdout,
                 "Usage: %s [--toggle]\n"
                 "\n"
                 "Cutefish Spotlight searches applications, settings and files.\n"
                 "The first launch stays in the menu bar. --toggle, or another\n"
                 "launch, opens and closes the panel. Super+Space does the same\n"
                 "when the session can store a command shortcut.\n",
                 program);
}

} // namespace

int main(int argc, char **argv)
{
    bool toggle = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printHelp(argv[0]);
            return 0;
        }
        if (arg == "--toggle") {
            toggle = true;
            continue;
        }
        std::fprintf(stderr, "Unknown option '%s'.\n", arg.c_str());
        return 1;
    }

    cutefish::ui::Application application(argc, argv);
    application.setApplicationId("cutefish-spotlight");
    cutefish::i18n::setDomain("cutefish-spotlight");

    cutefish::base::dbus::Connection *bus = application.sessionBus();
    if (bus && !bus->requestName(kService)) {
        cutefish::base::dbus::Proxy existing(bus, kService, kPath, kService);
        existing.call("Toggle");
        return 0;
    }

    cutefish::spotlight::Controller controller;
    std::unique_ptr<cutefish::base::dbus::Object> object;
    if (bus) {
        object = std::make_unique<cutefish::base::dbus::Object>(bus, kPath, kService);
        object->addMethod("Toggle", [&controller] { controller.toggle(); });
        if (!object->publish())
            std::fprintf(stderr, "cutefish-spotlight: could not publish %s\n", kService);
    }

    cutefish::spotlight::registerToggleShortcut(bus);
    controller.start();
    if (toggle)
        controller.show();
    return application.run();
}
