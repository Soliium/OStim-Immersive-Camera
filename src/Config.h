#pragma once

#include "Core.h"

namespace oic
{
    // Every setting. Read with Config::Get(), change with Config::Modify().
    // Defaults live only in the definitions below; Config::Defaults() fills this struct from them.
    struct Settings
    {
        bool enabled{};
        core::LockOn lockOn{};
        bool notifications{};
        bool debugLogging{};

        std::uint32_t toggleKey{};
        std::uint32_t cycleKey{};

        float smoothing{};
        float verticalOffset{};
        float maxOffset{};
        bool scrollZoom{};

        bool thrustEffect{};
        float thrustIntensity{};  // percent

        std::vector<std::string> maleNodes;
        std::vector<std::string> femaleNodes;
    };

    namespace Config
    {
        // One definition per setting: INI location, menu label, default, range and tooltip.
        // Every setting on the menu has a tooltip, shown on its (?) marker.
        struct BoolDef
        {
            const char* section;
            const char* key;
            const char* label;
            const char* comment;
            const char* tooltip;
            bool Settings::*member;
            bool def;
        };

        struct KeyDef
        {
            const char* section;
            const char* key;
            const char* label;
            const char* comment;
            const char* tooltip;
            std::uint32_t Settings::*member;
            std::uint32_t def;
        };

        struct FloatDef
        {
            const char* section;
            const char* key;
            const char* label;
            const char* comment;
            const char* tooltip;
            float Settings::*member;
            float def;
            float min;
            float max;
            float step;
            const char* format;  // menu slider
            int decimals;        // INI
        };

        struct LockOnDef
        {
            const char* section;
            const char* key;
            const char* label;
            const char* comment;
            const char* tooltip;
            core::LockOn def;
        };

        struct ListDef
        {
            const char* section;
            const char* key;
            const char* comment;
            std::vector<std::string> Settings::*member;
            const char* def;
        };

        inline constexpr BoolDef Enabled{ "General", "bEnabled", "Enabled",
            "; Master switch, also flipped by the toggle key. 0 = off",
            "Turns camera tracking on or off.",
            &Settings::enabled, true };
        inline constexpr LockOnDef LockOn{ "General", "sLockOn", "Lock on",
            "; Who the camera follows when a scene starts: NPC or Player.",
            "Who the camera follows when a scene starts. NPC: NPC first. Player: you first.",
            core::LockOn::Npc };
        inline constexpr BoolDef Notifications{ "General", "bNotifications", "Notifications",
            "; Corner message when you press a key. 0 = off",
            "Shows a corner message when you press the toggle or cycle key.",
            &Settings::notifications, true };
        inline constexpr BoolDef DebugLogging{ "General", "bDebugLogging", "Debug logging",
            "; Debug logging. 0 = off",
            "Writes extra detail to " MOD_NAME ".log. Leave it off unless you're reporting a problem.",
            &Settings::debugLogging, false };
        inline constexpr KeyDef ToggleKey{ "Keys", "iToggleKey", "Toggle key",
            "; Turns tracking on or off. 0 = unbound. https://ck.uesp.net/wiki/Input_Script#DXScanCodes",
            "Turns tracking on or off.",
            &Settings::toggleKey, 59 };
        inline constexpr KeyDef CycleKey{ "Keys", "iCycleKey", "Cycle key",
            "; Next target in the scene. 0 = unbound. https://ck.uesp.net/wiki/Input_Script#DXScanCodes",
            "Moves the camera to the next target, across every actor in the scene.",
            &Settings::cycleKey, 60 };
        inline constexpr FloatDef Smoothing{ "Camera", "fSmoothing", "Smoothing",
            "; Follow lag in seconds (0-2). 0 = rigid.",
            "How far the camera lags behind the target, in seconds. 0 = rigid. Default 0.15.",
            &Settings::smoothing, 0.15f, 0.0f, 2.0f, 0.01f, "%.2f s", 2 };
        inline constexpr FloatDef VerticalOffset{ "Camera", "fVerticalOffset", "Up/down offset",
            "; Raise (+) or lower (-) the focus point in units (-100 to 100). 70 = about 1 m.",
            "Raises (+) or lowers (-) the point the camera looks at. 70 units is about 1 m. Default 0.",
            &Settings::verticalOffset, 0.0f, -100.0f, 100.0f, 1.0f, "%.0f", 1 };
        inline constexpr FloatDef MaxOffset{ "Camera", "fMaxOffset", "Max offset",
            "; Furthest tracking may move a third-person camera, in units (0-4096). 0 = no limit.",
            "The furthest tracking may move a third-person camera. Lower it if the camera clips through walls in small rooms. 0 = no limit. Default 1024.",
            &Settings::maxOffset, 1024.0f, 0.0f, 4096.0f, 16.0f, "%.0f", 1 };
        inline constexpr BoolDef ScrollZoom{ "Camera", "bScrollZoom", "Scroll zoom",
            "; Scroll out of first person and zoom in third person while OStim blocks it. 0 = off",
            "Lets the zoom controls (mouse wheel) scroll out to third person and back during a scene, where OStim blocks them when Improved Camera is installed. Default on.",
            &Settings::scrollZoom, true };
        // Accurate Penetration (PPA). These do nothing unless AccuratePenetration.dll is loaded.
        inline constexpr BoolDef ThrustEffect{ "PPA Integration", "bThrustEffect", "Thrust effect",
            "; Needs Accurate Penetration (PPA). Camera moves in and out with the thrust depth of the tracked actor. 0 = off",
            "Moves the camera in and out toward the target with the depth of thrusts by or into the actor the camera follows. Needs Accurate Penetration (PPA).",
            &Settings::thrustEffect, true };
        inline constexpr FloatDef ThrustIntensity{ "PPA Integration", "fThrustIntensity", "Thrust intensity",
            "; How far a full-depth thrust moves the camera in, in percent (0-100). 100 = about 30 units.",
            "How far a full-depth thrust moves the camera in. 100% is about 30 units (40 cm). Default 50%.",
            &Settings::thrustIntensity, 50.0f, 0.0f, 100.0f, 1.0f, "%.0f%%", 0 };
        inline constexpr ListDef MaleNodes{ "Nodes", "sMaleNodes",
            "; Nodes to follow on male, futa and creature actors, best first. Exact names, comma-separated.", &Settings::maleNodes,
            "NPC Genitals01 [Gen01],NPC GenitalsBase [GenBase],NPC Genitals04 [Gen04],NPC Genitals06 [Gen06],NPC Pelvis [Pelv]" };
        inline constexpr ListDef FemaleNodes{ "Nodes", "sFemaleNodes",
            "; Nodes to follow on female actors, best first. Exact names, comma-separated.", &Settings::femaleNodes,
            "VaginaB1,Clitoral1,NPC L Pussy02,NPC R Pussy02,VaginaDeep1,NPC Pelvis [Pelv]" };

        // Current settings. Cheap, safe from any thread, and never changes under the caller.
        [[nodiscard]] std::shared_ptr<const Settings> Get();

        // Every setting at its default, taken from the definitions above.
        [[nodiscard]] Settings Defaults();

        // Writes a fresh INI with every default and comment. The build uses it to make the packaged INI,
        // and Load() uses it when the INI is missing, so the two are always identical.
        bool WriteDefaultIni(const std::filesystem::path& a_path);

        // Reads the INI, creating it with defaults if it's missing. Called at startup and on every game load.
        void Load();

        // Applies a change. a_save = false skips writing the INI (a slider mid-drag).
        void Modify(const std::function<void(Settings&)>& a_change, bool a_save = true);

        // Writes every setting to the INI. Unknown keys already in the file are kept; known keys get
        // the current comments.
        void Save();

        // Sets the spdlog level from bDebugLogging.
        void ApplyLogLevel();
    }
}
