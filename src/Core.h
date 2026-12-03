#pragma once

// Game-independent logic, kept free of CommonLib so tests/core_tests.cpp can run it outside Skyrim.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace oic::core
{
    // Share of the remaining distance to cover this frame. Frame-rate independent:
    // after a_timeConstant seconds about 63% of a step has been covered. Zero or less snaps.
    [[nodiscard]] inline float DampAlpha(float a_deltaSeconds, float a_timeConstant)
    {
        if (a_timeConstant <= 0.0f) {
            return 1.0f;
        }
        return 1.0f - std::exp(-std::max(a_deltaSeconds, 0.0f) / a_timeConstant);
    }

    // Factor that scales a vector of this length down to a_maxLength. A limit of zero or less means none.
    [[nodiscard]] inline float ClampLengthFactor(float a_length, float a_maxLength)
    {
        if (a_maxLength <= 0.0f || a_length <= a_maxLength || a_length <= 0.0f) {
            return 1.0f;
        }
        return a_maxLength / a_length;
    }

    // Rounds to the nearest multiple of a_step (if positive), then clamps.
    [[nodiscard]] inline float SnapClamp(float a_value, float a_min, float a_max, float a_step)
    {
        if (a_step > 0.0f) {
            a_value = std::round(a_value / a_step) * a_step;
        }
        return std::clamp(a_value, a_min, a_max);
    }

    // Next index when cycling, wrapping around. With no current selection it starts at the first entry.
    [[nodiscard]] inline std::optional<std::size_t> NextIndex(std::optional<std::size_t> a_current, std::size_t a_count)
    {
        if (a_count == 0) {
            return std::nullopt;
        }
        if (!a_current || *a_current >= a_count) {
            return std::size_t{ 0 };
        }
        return (*a_current + 1) % a_count;
    }

    [[nodiscard]] inline std::string_view Trim(std::string_view a_text)
    {
        constexpr std::string_view whitespace = " \t\r\n";
        const auto first = a_text.find_first_not_of(whitespace);
        if (first == std::string_view::npos) {
            return {};
        }
        return a_text.substr(first, a_text.find_last_not_of(whitespace) - first + 1);
    }

    // Splits a comma-separated INI value. Node names can contain spaces and brackets, so only
    // commas separate. Empty entries and exact duplicates are dropped, and order is kept.
    [[nodiscard]] inline std::vector<std::string> ParseList(std::string_view a_text)
    {
        std::vector<std::string> result;
        while (true) {
            const auto comma = a_text.find(',');
            const auto entry = Trim(a_text.substr(0, comma));
            if (!entry.empty() && std::find(result.begin(), result.end(), entry) == result.end()) {
                result.emplace_back(entry);
            }
            if (comma == std::string_view::npos) {
                return result;
            }
            a_text.remove_prefix(comma + 1);
        }
    }

    [[nodiscard]] inline std::string JoinList(const std::vector<std::string>& a_items)
    {
        std::string text;
        for (const auto& item : a_items) {
            if (!text.empty()) {
                text += ',';
            }
            text += item;
        }
        return text;
    }

    // Thread index from an event's string argument, if it's a whole number below a_count.
    // From SL Immersive Camera, where SexLab sent it as text. OStim sends a float, see ThreadIdFromArg.
    [[nodiscard]] inline std::optional<int> ParseThreadIndex(std::string_view a_text, int a_count)
    {
        int value = -1;
        const auto end = a_text.data() + a_text.size();
        const auto [last, error] = std::from_chars(a_text.data(), end, value);
        if (a_text.empty() || error != std::errc{} || last != end || value < 0 || value >= a_count) {
            return std::nullopt;
        }
        return value;
    }

    // Which threads are playing, from their events. Safe from any thread. Thread numbers 0 to 31.
    //
    // Playing runs from a thread's first stage until it starts finishing. Once finishing, stage
    // events are ignored until the thread sets up a new scene, since events can arrive out of order.
    // For OStim: setup = thread start, stage = a scene (node) starting to play, finishing = thread stop.
    class ThreadStages
    {
    public:
        void OnSetup(int a_thread)  // OStim: thread start
        {
            _finishing.fetch_and(~Bit(a_thread));
            _playing.fetch_and(~Bit(a_thread));
        }

        void OnStage(int a_thread)  // OStim: scene changed, including the first scene
        {
            if ((_finishing.load() & Bit(a_thread)) == 0) {
                _playing.fetch_or(Bit(a_thread));
            }
        }

        void OnFinishing(int a_thread)  // OStim: thread stop
        {
            _finishing.fetch_or(Bit(a_thread));
            _playing.fetch_and(~Bit(a_thread));
        }

        void OnEnded(int a_thread)  // Stops playing without blocking later stages. Unused for OStim.
        {
            _playing.fetch_and(~Bit(a_thread));
        }

        void Reset()
        {
            _playing.store(0);
            _finishing.store(0);
        }

        [[nodiscard]] bool IsPlaying(int a_thread) const { return a_thread >= 0 && (_playing.load() & Bit(a_thread)) != 0; }
        [[nodiscard]] bool IsFinishing(int a_thread) const { return a_thread >= 0 && (_finishing.load() & Bit(a_thread)) != 0; }

    private:
        [[nodiscard]] static constexpr std::uint32_t Bit(int a_thread) { return std::uint32_t{ 1 } << a_thread; }

        std::atomic<std::uint32_t> _playing{ 0 };
        std::atomic<std::uint32_t> _finishing{ 0 };
    };

    // Rank on SexLab's animating faction: 1 or 2 while in a scene, 0 after unlock, -1 once cleared.
    // Kept from SL Immersive Camera with its tests. The OStim build doesn't use it.
    [[nodiscard]] constexpr bool IsAnimatingRank(int a_rank)
    {
        return a_rank >= 1;
    }

    // A version packed the way SKSE packs plugin versions (REL::Version::pack), which is also how OStim
    // Standalone numbers itself since 7.3: 7.5.2a = 7.5.2.1 = 0x07050021.
    [[nodiscard]] constexpr std::uint32_t PackVersion(std::uint32_t a_major, std::uint32_t a_minor, std::uint32_t a_patch, std::uint32_t a_hotfix)
    {
        return ((a_major & 0xFF) << 24) | ((a_minor & 0xFF) << 16) | ((a_patch & 0xFFF) << 4) | (a_hotfix & 0xF);
    }

    [[nodiscard]] inline std::string VersionText(std::uint32_t a_packed)
    {
        return std::format("{}.{}.{}.{}", a_packed >> 24, (a_packed >> 16) & 0xFF, (a_packed >> 4) & 0xFFF, a_packed & 0xF);
    }

    // OStim 7.3.1 is the first with every ostim_thread_* event this mod reads (scenechanged 7.2d,
    // speedchanged 7.3, the end event's JSON 7.3.1). Anything below 7 is OStim SE or OStim NG.
    inline constexpr std::uint32_t OStimMinimumVersion = PackVersion(7, 3, 1, 0);
    inline constexpr std::uint32_t OStimFirstStandalone = PackVersion(7, 0, 0, 0);

    // The ThreadInterface ABI the vendored headers (OStim 7.5.2a) describe, and the newest OStim checked to have it.
    inline constexpr std::uint32_t OStimThreadAbi = 3;
    inline constexpr std::uint32_t OStimNewestKnownVersion = PackVersion(7, 5, 2, 1);

    // ThreadInterface::getVersion() returned a small ABI number up to 7.5b (1, 2, then 3 from 7.5a) and the
    // packed plugin version from 7.5c (0x07050003) on. Maps either to an ABI number, or nothing for a version
    // newer than this build knows, whose interface may have changed.
    [[nodiscard]] constexpr std::optional<std::uint32_t> OStimAbiFromInterfaceVersion(std::uint32_t a_reported)
    {
        constexpr std::uint32_t firstPacked = PackVersion(7, 5, 0, 3);
        if (a_reported < PackVersion(1, 0, 0, 0)) {
            return a_reported;
        }
        if (a_reported >= firstPacked && a_reported <= OStimNewestKnownVersion) {
            return OStimThreadAbi;
        }
        return std::nullopt;
    }

    // Thread ID from an OStim mod event's numArg, which carries it as a float.
    [[nodiscard]] inline std::optional<int> ThreadIdFromArg(float a_arg)
    {
        if (!std::isfinite(a_arg) || a_arg < -0.5f || a_arg > 1.0e6f) {
            return std::nullopt;
        }
        return static_cast<int>(std::lround(a_arg));
    }

    [[nodiscard]] inline std::int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Who the camera follows when tracking starts. The menu shows these in this order.
    enum class LockOn : int
    {
        Npc,
        Player
    };

    [[nodiscard]] constexpr std::string_view LockOnName(LockOn a_lockOn)
    {
        return a_lockOn == LockOn::Player ? "Player" : "NPC";
    }

    [[nodiscard]] inline bool EqualsNoCase(std::string_view a_a, std::string_view a_b)
    {
        return std::ranges::equal(a_a, a_b, [](char a_x, char a_y) {
            return std::tolower(static_cast<unsigned char>(a_x)) == std::tolower(static_cast<unsigned char>(a_y));
        });
    }

    [[nodiscard]] inline std::optional<LockOn> ParseLockOn(std::string_view a_text)
    {
        if (EqualsNoCase(a_text, "npc")) {
            return LockOn::Npc;
        }
        if (EqualsNoCase(a_text, "player")) {
            return LockOn::Player;
        }
        return std::nullopt;
    }

    // How far the camera is pushed in for PPA thrusts, 0 to 1. It follows the penetration depth
    // (1 = full length), smoothed by its own Smoothing constant (not the fSmoothing setting), and
    // eases back to 0 without contact.
    class ThrustZoom
    {
    public:
        static constexpr float Smoothing = 0.08f;
        static constexpr float Epsilon = 0.001f;

        // a_depth: normalized depth this frame, or nothing without contact. Returns the new level.
        float Update(std::optional<float> a_depth, float a_deltaSeconds)
        {
            const float target = a_depth ? std::clamp(*a_depth, 0.0f, 1.0f) : 0.0f;
            _level += (target - _level) * DampAlpha(a_deltaSeconds, Smoothing);
            if (target == 0.0f && _level < Epsilon) {
                _level = 0.0f;
            }
            return _level;
        }

        void Reset() { _level = 0.0f; }

        [[nodiscard]] float Level() const { return _level; }

    private:
        float _level{ 0.0f };
    };

    struct TargetTraits
    {
        bool isPlayer{ false };
        bool isMale{ false };
    };

    // Index of the default target, in the order the targets are listed.
    // NPC: first male NPC, then any NPC, then the player. Player: the player, then the same NPC order.
    [[nodiscard]] inline std::optional<std::size_t> PickDefaultTarget(const std::vector<TargetTraits>& a_targets, LockOn a_lockOn)
    {
        const auto first = [&](auto a_matches) -> std::optional<std::size_t> {
            const auto it = std::ranges::find_if(a_targets, a_matches);
            if (it == a_targets.end()) {
                return std::nullopt;
            }
            return static_cast<std::size_t>(std::distance(a_targets.begin(), it));
        };
        const auto player = first([](const TargetTraits& a_target) { return a_target.isPlayer; });
        if (a_lockOn == LockOn::Player && player) {
            return player;
        }
        if (const auto maleNpc = first([](const TargetTraits& a_target) { return !a_target.isPlayer && a_target.isMale; })) {
            return maleNpc;
        }
        if (const auto npc = first([](const TargetTraits& a_target) { return !a_target.isPlayer; })) {
            return npc;
        }
        return player;
    }

    // New third-person zoom target after scrolling. Positive notches zoom out. Improved Camera shows first
    // person while the target is within 0.03 of a_min, so the first notch out always clears that, and
    // zooming back in close to it goes all the way to a_min.
    [[nodiscard]] inline float ScrollZoom(float a_target, int a_notches, float a_increment, float a_min, float a_max)
    {
        constexpr float firstPersonMargin = 0.05f;
        const float nearest = std::min(a_min + firstPersonMargin, a_max);
        const float value = std::clamp(a_target + static_cast<float>(a_notches) * a_increment, a_min, a_max);
        if (a_notches > 0) {
            return std::max(value, nearest);
        }
        return value < nearest ? a_min : value;
    }

    constexpr std::uint32_t UnboundKey = 0;
    constexpr std::uint32_t EscapeKey = 1;
    constexpr std::uint32_t MaxKeyboardKey = 255;

    // A DirectInput scan code as a readable label.
    [[nodiscard]] inline std::string KeyName(std::uint32_t a_key)
    {
        struct Entry
        {
            std::uint32_t key;
            std::string_view name;
        };
        static constexpr Entry names[]{
            { 0x01, "Esc" }, { 0x02, "1" }, { 0x03, "2" }, { 0x04, "3" }, { 0x05, "4" }, { 0x06, "5" }, { 0x07, "6" }, { 0x08, "7" },
            { 0x09, "8" }, { 0x0A, "9" }, { 0x0B, "0" }, { 0x0C, "-" }, { 0x0D, "=" }, { 0x0E, "Backspace" }, { 0x0F, "Tab" },
            { 0x10, "Q" }, { 0x11, "W" }, { 0x12, "E" }, { 0x13, "R" }, { 0x14, "T" }, { 0x15, "Y" }, { 0x16, "U" }, { 0x17, "I" },
            { 0x18, "O" }, { 0x19, "P" }, { 0x1A, "[" }, { 0x1B, "]" }, { 0x1C, "Enter" }, { 0x1D, "Left Ctrl" },
            { 0x1E, "A" }, { 0x1F, "S" }, { 0x20, "D" }, { 0x21, "F" }, { 0x22, "G" }, { 0x23, "H" }, { 0x24, "J" }, { 0x25, "K" },
            { 0x26, "L" }, { 0x27, ";" }, { 0x28, "'" }, { 0x29, "`" }, { 0x2A, "Left Shift" }, { 0x2B, "\\" },
            { 0x2C, "Z" }, { 0x2D, "X" }, { 0x2E, "C" }, { 0x2F, "V" }, { 0x30, "B" }, { 0x31, "N" }, { 0x32, "M" }, { 0x33, "," },
            { 0x34, "." }, { 0x35, "/" }, { 0x36, "Right Shift" }, { 0x37, "Num *" }, { 0x38, "Left Alt" }, { 0x39, "Space" },
            { 0x3A, "Caps Lock" }, { 0x3B, "F1" }, { 0x3C, "F2" }, { 0x3D, "F3" }, { 0x3E, "F4" }, { 0x3F, "F5" }, { 0x40, "F6" },
            { 0x41, "F7" }, { 0x42, "F8" }, { 0x43, "F9" }, { 0x44, "F10" }, { 0x45, "Num Lock" }, { 0x46, "Scroll Lock" },
            { 0x47, "Num 7" }, { 0x48, "Num 8" }, { 0x49, "Num 9" }, { 0x4A, "Num -" }, { 0x4B, "Num 4" }, { 0x4C, "Num 5" },
            { 0x4D, "Num 6" }, { 0x4E, "Num +" }, { 0x4F, "Num 1" }, { 0x50, "Num 2" }, { 0x51, "Num 3" }, { 0x52, "Num 0" },
            { 0x53, "Num ." }, { 0x56, "<>" }, { 0x57, "F11" }, { 0x58, "F12" }, { 0x9C, "Num Enter" }, { 0x9D, "Right Ctrl" },
            { 0xB5, "Num /" }, { 0xB7, "Print Screen" }, { 0xB8, "Right Alt" }, { 0xC5, "Pause" }, { 0xC7, "Home" }, { 0xC8, "Up" },
            { 0xC9, "Page Up" }, { 0xCB, "Left" }, { 0xCD, "Right" }, { 0xCF, "End" }, { 0xD0, "Down" }, { 0xD1, "Page Down" },
            { 0xD2, "Insert" }, { 0xD3, "Delete" },
        };
        if (a_key == UnboundKey) {
            return "None";
        }
        const auto it = std::ranges::find(names, a_key, &Entry::key);
        return it != std::ranges::end(names) ? std::string(it->name) : std::format("Key {}", a_key);
    }
}
