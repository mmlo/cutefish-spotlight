// SPDX-FileCopyrightText: 2026 Cutefish Contributors
// SPDX-License-Identifier: BSD-3-Clause

#ifndef CUTEFISH_SPOTLIGHT_PANEL_H_
#define CUTEFISH_SPOTLIGHT_PANEL_H_

#include <memory>

namespace cutefish::spotlight {

// One Spotlight for the session: a menu-bar icon, and a panel on request.
class Controller
{
public:
    struct State;

    Controller();
    ~Controller();

    Controller(const Controller &) = delete;
    Controller &operator=(const Controller &) = delete;

    void start();
    void toggle();
    void show();

private:
    std::unique_ptr<State> m_state;
};

} // namespace cutefish::spotlight

#endif // CUTEFISH_SPOTLIGHT_PANEL_H_
