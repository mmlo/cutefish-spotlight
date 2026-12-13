// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#ifndef CUTEFISH_SPOTLIGHT_SHORTCUT_H_
#define CUTEFISH_SPOTLIGHT_SHORTCUT_H_

namespace cutefish::base::dbus {
class Connection;
}

namespace cutefish::spotlight {

// Binds Super+Space to `cutefish-spotlight --toggle` when the session
// publishes org.cutefish.Shortcuts1. A session without that service, or a
// combination already taken, keeps the menu-bar icon as the way to open it.
void registerToggleShortcut(base::dbus::Connection *bus);

} // namespace cutefish::spotlight

#endif // CUTEFISH_SPOTLIGHT_SHORTCUT_H_
