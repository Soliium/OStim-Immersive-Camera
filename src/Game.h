#pragma once

#include "Config.h"

namespace oic
{
    // Shows a top-left corner message on the main thread, if bNotifications is on.
    inline void Notify(std::string a_text)
    {
        if (!Config::Get()->notifications) {
            return;
        }
        if (auto* tasks = SKSE::GetTaskInterface()) {
            // Not cancelled if already queued, so pressing a key twice shows both messages.
            tasks->AddTask([text = std::move(a_text)] { RE::SendHUDMessage::ShowHUDMessage(text.c_str(), nullptr, false); });
        }
    }

    // A game menu has taken over, such as the journal or console.
    [[nodiscard]] inline bool IsGameMenuOpen()
    {
        auto* ui = RE::UI::GetSingleton();
        return ui && (ui->GameIsPaused() || ui->IsModalMenuOpen() || ui->IsApplicationMenuOpen());
    }
}
