#include "Menu.h"

#include "Config.h"
#include "Input.h"
#include "PPA/PPA.h"

// Header-only API: every function is resolved from SKSEMenuFramework.dll by name at call time.
#include <SKSEMenuFramework.h>

namespace oic::Menu
{
    namespace
    {
        constexpr auto SectionName = "OImmersive Camera";
        constexpr std::int64_t PageVisibleMs = 500;

        // Every export this page calls. The header's ImGui wrappers don't null-check, so all of them must
        // exist before the page is registered; an older framework is then ignored instead of crashing.
        constexpr std::array RequiredExports{
            "AddSectionItem", "RegisterInpoutEvent", "IsAnyBlockingWindowOpened",
            "igCheckbox", "igCombo_Str", "igSliderFloat", "igButton", "igSameLine", "igSpacing",
            "igTextUnformatted", "igTextColoredV", "igTextDisabledV", "igAlignTextToFramePadding", "igPushID_Str", "igPopID",
            "igIsItemHovered", "igBeginTooltip", "igEndTooltip", "igPushTextWrapPos", "igPopTextWrapPos", "igGetFontSize",
            "igIsItemDeactivatedAfterEdit", "igBeginDisabled", "igEndDisabled"
        };

        namespace Color
        {
            constexpr ImGuiMCP::ImVec4 Section{ 180.0f / 255.0f, 160.0f / 255.0f, 240.0f / 255.0f, 1.0f };
            constexpr ImGuiMCP::ImVec4 Debug{ 220.0f / 255.0f, 90.0f / 255.0f, 90.0f / 255.0f, 1.0f };
        }

        // Tooltip width, in multiples of the font size.
        constexpr float TooltipWidth = 35.0f;

        bool g_registered = false;
        std::atomic<std::int64_t> g_lastDrawMs{ 0 };
        int g_headersDrawn = 0;  // reset every frame; only the render thread touches it

        // "- Name -" in colour, with a little space above every header but the first.
        void SectionHeader(const char* a_name, const ImGuiMCP::ImVec4& a_color = Color::Section)
        {
            if (g_headersDrawn++ > 0) {
                ImGuiMCP::Spacing();
            }
            ImGuiMCP::TextColored(a_color, "- %s -", a_name);
        }

        // Dim "(?)" after the widget drawn just before; the tooltip shows only while the marker is hovered,
        // also inside a disabled block.
        void HelpMarker(const char* a_text)
        {
            ImGuiMCP::SameLine();
            ImGuiMCP::TextDisabled("(?)");
            if (ImGuiMCP::IsItemHovered(ImGuiMCP::ImGuiHoveredFlags_AllowWhenDisabled) && ImGuiMCP::BeginTooltip()) {
                ImGuiMCP::PushTextWrapPos(ImGuiMCP::GetFontSize() * TooltipWidth);
                ImGuiMCP::TextUnformatted(a_text);
                ImGuiMCP::PopTextWrapPos();
                ImGuiMCP::EndTooltip();
            }
        }

        void Checkbox(const Config::BoolDef& a_def, const Settings& a_settings, void (*a_onChange)(bool) = nullptr)
        {
            bool value = a_settings.*a_def.member;
            if (ImGuiMCP::Checkbox(a_def.label, &value)) {
                Config::Modify([&](Settings& a_change) { a_change.*a_def.member = value; });
                logger::info("Menu: {} {}", a_def.label, value ? "on" : "off");
                if (a_onChange) {
                    a_onChange(value);
                }
            }
            HelpMarker(a_def.tooltip);
        }

        // Updates Config while dragging and writes the INI once, when the drag ends.
        void Slider(const Config::FloatDef& a_def, const Settings& a_settings)
        {
            float value = a_settings.*a_def.member;
            if (ImGuiMCP::SliderFloat(a_def.label, &value, a_def.min, a_def.max, a_def.format)) {
                const auto snapped = core::SnapClamp(value, a_def.min, a_def.max, a_def.step);
                Config::Modify([&](Settings& a_change) { a_change.*a_def.member = snapped; }, false);
            }
            // Checked before HelpMarker, which draws another item.
            if (ImGuiMCP::IsItemDeactivatedAfterEdit()) {
                Config::Save();
                logger::info("Menu: {} set to {}", a_def.label, Config::Get().get()->*a_def.member);
            }
            HelpMarker(a_def.tooltip);
        }

        // "Toggle key: F1 [Clear] (?)". Clicking the key name captures the next key press; Esc cancels.
        void KeyRow(const Config::KeyDef& a_def, Input::Bind a_bind, const Settings& a_settings)
        {
            const bool capturing = Input::Capturing() == a_bind;
            ImGuiMCP::PushID(a_def.key);

            ImGuiMCP::AlignTextToFramePadding();
            ImGuiMCP::TextUnformatted(std::format("{}:", a_def.label).c_str());
            ImGuiMCP::SameLine();
            const auto name = capturing ? "Press a key..."s : core::KeyName(a_settings.*a_def.member);
            if (ImGuiMCP::Button(std::format("{}##key", name).c_str())) {
                if (capturing) {
                    Input::CancelCapture();
                } else {
                    Input::BeginCapture(a_bind);
                }
            }

            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button("Clear")) {
                if (capturing) {
                    Input::CancelCapture();
                }
                Config::Modify([&](Settings& a_change) { a_change.*a_def.member = core::UnboundKey; });
                logger::info("Menu: {} cleared", a_def.label);
            }
            HelpMarker(a_def.tooltip);

            if (capturing && Input::CaptureRefused()) {
                ImGuiMCP::SameLine();
                ImGuiMCP::TextUnformatted("That key is already in use.");
            }
            ImGuiMCP::PopID();
        }

        void LockOnCombo(const Settings& a_settings)
        {
            int index = static_cast<int>(a_settings.lockOn);
            if (ImGuiMCP::Combo(Config::LockOn.label, &index, "NPC\0Player\0\0")) {
                const auto lockOn = static_cast<core::LockOn>(index);
                Config::Modify([&](Settings& a_change) { a_change.lockOn = lockOn; });
                logger::info("Menu: lock on set to {}", core::LockOnName(lockOn));
            }
            HelpMarker(Config::LockOn.tooltip);
        }

        // Greyed out, with a note, when Accurate Penetration isn't installed.
        void PPASection(const Settings& a_settings)
        {
            SectionHeader("PPA Integration");
            const bool installed = PPA::IsInstalled();
            if (!installed) {
                ImGuiMCP::TextDisabled("Accurate Penetration (PPA) not detected.");
            }
            ImGuiMCP::BeginDisabled(!installed);
            Checkbox(Config::ThrustEffect, a_settings);
            Slider(Config::ThrustIntensity, a_settings);
            ImGuiMCP::EndDisabled();
        }

        void OnEnabledChanged(bool a_enabled)
        {
            logger::info("Tracking toggled {}", a_enabled ? "ON" : "OFF");
        }

        void OnDebugChanged(bool)
        {
            Config::ApplyLogLevel();
        }

        void __stdcall Render()
        {
            g_lastDrawMs = core::NowMs();
            g_headersDrawn = 0;
            const auto settings = Config::Get();

            SectionHeader("General");
            Checkbox(Config::Enabled, *settings, OnEnabledChanged);

            SectionHeader("Keybinds");
            KeyRow(Config::ToggleKey, Input::Bind::Toggle, *settings);
            KeyRow(Config::CycleKey, Input::Bind::Cycle, *settings);
            Checkbox(Config::Notifications, *settings);

            SectionHeader("Camera");
            LockOnCombo(*settings);
            Slider(Config::Smoothing, *settings);
            Slider(Config::VerticalOffset, *settings);
            Slider(Config::MaxOffset, *settings);
            Checkbox(Config::ScrollZoom, *settings);

            PPASection(*settings);

            SectionHeader("Debug", Color::Debug);
            Checkbox(Config::DebugLogging, *settings, OnDebugChanged);
        }

        bool __stdcall OnInput(RE::InputEvent* a_event)
        {
            return Input::OnMenuInput(a_event);
        }
    }

    void Register()
    {
        const HMODULE module = ::GetModuleHandleW(L"SKSEMenuFramework");
        if (!module) {
            logger::info("Menu: SKSE Menu Framework isn't loaded, settings come from the INI only");
            return;
        }
        for (const auto* name : RequiredExports) {
            if (!::GetProcAddress(module, name)) {
                logger::warn("Menu: SKSE Menu Framework is missing '{}' (too old?), settings come from the INI only", name);
                return;
            }
        }

        SKSEMenuFramework::SetSection(SectionName);
        SKSEMenuFramework::AddSectionItem("Settings", Render);
        SKSEMenuFramework::AddInputEvent(OnInput);  // owned by the framework for the rest of the session
        g_registered = true;
        logger::info("Menu: settings page registered (framework {:.2f})", SKSEMenuFramework::GetMenuFrameworkVersion());
    }

    bool IsBlockingWindowOpen()
    {
        return g_registered && SKSEMenuFramework::IsAnyBlockingWindowOpened();
    }

    bool IsPageVisible()
    {
        return g_registered && SKSEMenuFramework::IsAnyBlockingWindowOpened() && core::NowMs() - g_lastDrawMs.load() < PageVisibleMs;
    }
}
