#include "Input.h"

#include "Camera.h"
#include "Config.h"
#include "Game.h"
#include "Menu.h"

namespace oic::Input
{
    namespace
    {
        std::atomic<Bind> g_capture{ Bind::None };
        std::atomic<bool> g_refused{ false };

        const Config::KeyDef& Def(Bind a_bind)
        {
            return a_bind == Bind::Toggle ? Config::ToggleKey : Config::CycleKey;
        }

        const Config::KeyDef& OtherDef(Bind a_bind)
        {
            return a_bind == Bind::Toggle ? Config::CycleKey : Config::ToggleKey;
        }

        // A keyboard key going down, or nothing.
        std::optional<std::uint32_t> KeyDown(const RE::InputEvent* a_event)
        {
            if (a_event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton || a_event->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
                return std::nullopt;
            }
            const auto* button = a_event->AsButtonEvent();
            if (!button || !button->IsDown()) {
                return std::nullopt;
            }
            const auto key = button->GetIDCode();
            return key != core::UnboundKey && key <= core::MaxKeyboardKey ? std::optional{ key } : std::nullopt;
        }

        void OnToggle(const Settings& a_settings)
        {
            const bool enabled = !a_settings.enabled;
            Config::Modify([&](Settings& a_change) { a_change.enabled = enabled; });
            logger::info("Tracking toggled {}", enabled ? "ON" : "OFF");
            Notify(enabled ? "OImmersive Camera: ON" : "OImmersive Camera: OFF");
        }

        void OnCycle()
        {
            logger::info("Input: cycle key pressed");
            // Only the camera hook can change targets. Say so if it isn't running.
            if (Camera::Get().IsUpdating()) {
                Camera::Get().RequestCycle();
            } else {
                logger::info("Input: cycle ignored, the camera hook isn't running in this camera state");
                Notify("OImmersive Camera: needs third person or free camera");
            }
        }

        class KeySink final : public RE::BSTEventSink<RE::InputEvent*>
        {
        public:
            static KeySink* Get()
            {
                static KeySink sink;
                return &sink;
            }

            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
            {
                if (!a_event || g_capture.load() != Bind::None) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto settings = Config::Get();
                for (const auto* event = *a_event; event; event = event->next) {
                    const auto key = KeyDown(event);
                    if (!key) {
                        continue;
                    }
                    const bool isToggle = *key == settings->toggleKey;
                    // Disabled: only the toggle key still works, to turn the mod back on.
                    const bool isCycle = settings->enabled && *key == settings->cycleKey;
                    if (!isToggle && !isCycle) {
                        continue;
                    }
                    // Keys typed into a menu, including the console and the settings page, aren't meant for this.
                    if (IsGameMenuOpen() || Menu::IsBlockingWindowOpen()) {
                        logger::debug("Input: key {} ignored, a menu is open", core::KeyName(*key));
                        continue;
                    }
                    if (isToggle) {
                        OnToggle(*settings);
                    }
                    if (isCycle) {
                        OnCycle();
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Register()
    {
        if (auto* input = RE::BSInputDeviceManager::GetSingleton()) {
            input->AddEventSink(KeySink::Get());
            logger::info("Input: listening for keys");
        } else {
            logger::error("Input: no input device manager, keys won't work");
        }
    }

    void BeginCapture(Bind a_bind)
    {
        g_refused = false;
        g_capture = a_bind;
        logger::debug("Input: waiting for a key for {}", Def(a_bind).label);
    }

    void CancelCapture()
    {
        g_capture = Bind::None;
        g_refused = false;
    }

    Bind Capturing()
    {
        return g_capture.load();
    }

    bool CaptureRefused()
    {
        return g_refused.load();
    }

    bool OnMenuInput(RE::InputEvent* a_event)
    {
        const auto bind = g_capture.load();
        if (bind == Bind::None || !a_event) {
            return false;
        }
        if (!Menu::IsPageVisible()) {
            CancelCapture();
            return false;
        }
        const auto key = KeyDown(a_event);
        if (!key) {
            return false;
        }

        if (*key == core::EscapeKey) {
            CancelCapture();
            logger::debug("Input: capture cancelled");
            return true;
        }
        const auto settings = Config::Get();
        const auto& def = Def(bind);
        const auto& other = OtherDef(bind);
        if (*key == settings.get()->*other.member) {
            g_refused = true;
            return true;
        }
        Config::Modify([&](Settings& a_change) { a_change.*def.member = *key; });
        CancelCapture();
        logger::info("Menu: {} set to {} ({})", def.label, core::KeyName(*key), *key);
        return true;
    }
}
