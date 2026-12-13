// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#include "shortcut.h"

#include <cstdint>
#include <iostream>
#include <string>

#include "base/dbus.h"
#include "base/json.h"

namespace cutefish::spotlight {
namespace {

constexpr const char *kService = "org.cutefish.Shortcuts1";
constexpr const char *kPath = "/org/cutefish/Shortcuts1";
constexpr const char *kInterface = "org.cutefish.Shortcuts1";
constexpr const char *kCommand = "/usr/bin/cutefish-spotlight --toggle";
constexpr uint32_t kSpaceKeycode = 57;
constexpr uint32_t kSpaceKeysym = 0x20;
constexpr uint32_t kMetaModifier = 8;

std::string resultCode(const std::string &text)
{
    const std::optional<base::json::Value> parsed = base::json::Value::parse(text);
    if (!parsed)
        return {};
    return (*parsed)["result"].toString();
}

bool commandIsOurs(const std::string &command)
{
    return command.find("cutefish-spotlight") != std::string::npos;
}

bool boundToSuperSpace(const base::json::Value &action)
{
    const base::json::Value &accelerators = action["accelerators"];
    if (!accelerators.isArray())
        return false;
    for (size_t i = 0; i < accelerators.size(); ++i) {
        const base::json::Value &item = accelerators[i];
        const int64_t keysym = item["keysym"].toInt();
        const int64_t modifiers = item["modifiers"].toInt();
        if (keysym == int64_t(kSpaceKeysym) && (uint32_t(modifiers) & kMetaModifier) == kMetaModifier)
            return true;
    }
    return false;
}

std::string addSuperSpace(base::dbus::Proxy &proxy, const std::string &action)
{
    auto call = [&] {
        return proxy.call("addAccelerator", action, kSpaceKeycode, kSpaceKeysym, kMetaModifier);
    };
    base::dbus::Reply reply = call();
    std::string body;
    if (!reply.read(body))
        return {};
    std::string code = resultCode(body);
    // Under the Command convention a lone Super asks to be confirmed.
    if (code == "non-meta-accelerator-warning") {
        reply = call();
        if (!reply.read(body))
            return {};
        code = resultCode(body);
    }
    return code;
}

} // namespace

void registerToggleShortcut(base::dbus::Connection *bus)
{
    if (!bus)
        return;
    base::dbus::Proxy proxy(bus, kService, kPath, kInterface);
    base::dbus::Reply listing = proxy.call("accelerators");
    std::string jsonText;
    if (!listing.read(jsonText))
        return;
    const std::optional<base::json::Value> root = base::json::Value::parse(jsonText);
    if (!root || !(*root)["actions"].isArray())
        return;

    const base::json::Value &actions = (*root)["actions"];
    for (size_t i = 0; i < actions.size(); ++i) {
        const base::json::Value &action = actions[i];
        if (!commandIsOurs(action["custom"]["command"].toString()))
            continue;
        if (boundToSuperSpace(action))
            return;
        const std::string code = addSuperSpace(proxy, action["name"].toString());
        if (code == "conflict" || code == "conflict-can-override")
            std::cerr << "cutefish-spotlight: Super+Space is already in use\n";
        return;
    }

    base::dbus::Reply created = proxy.call("setCustomCommand", std::string(), std::string("Spotlight"),
                                          std::string(kCommand));
    std::string createdText;
    if (!created.read(createdText))
        return;
    const std::optional<base::json::Value> createdJson = base::json::Value::parse(createdText);
    if (!createdJson || (*createdJson)["result"].toString() != "success")
        return;
    const std::string code = addSuperSpace(proxy, (*createdJson)["action"].toString());
    if (code == "success")
        std::cerr << "cutefish-spotlight: Super+Space opens Spotlight\n";
    else if (code == "conflict" || code == "conflict-can-override")
        std::cerr << "cutefish-spotlight: Super+Space is already in use\n";
}

} // namespace cutefish::spotlight
