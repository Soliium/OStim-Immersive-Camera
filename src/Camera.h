#pragma once

#include "Targets.h"

namespace oic
{
    // Moves the camera along with the selected target, on top of whatever else controls the camera.
    //
    // Called from the TESCameraState::Update hooks (see Hooks.cpp), installed outside SmoothCam's own
    // wrapper on the same slot, so it sees the finished pose from vanilla or SmoothCam. Third person
    // takes its offset back out of the state before the next update, so nothing feeds into orbit, zoom,
    // collision or SmoothCam. Free camera adds the target's movement to the state's own position, so the
    // player's flying still adds to it and switching off leaves the camera in place.
    //
    // With Accurate Penetration (PPA) installed, thrusts by or into the followed actor also push the
    // camera toward the focus point, as far as the thrust depth, in both states. That push is always
    // taken back out.
    class Camera
    {
    public:
        [[nodiscard]] static Camera& Get();

        // Safe from any thread. Picked up on the next camera update.
        void RequestCycle() { _cycleRequested.store(true); }
        void RequestReset() { _resetRequested.store(true); }

        // True if the camera hook ran in the last second. False in other camera states.
        [[nodiscard]] bool IsUpdating() const { return core::NowMs() - _lastUpdateMs.load() < UpdatingWindowMs; }

        // Main thread, from the hooks.
        void BeforeStateUpdate(RE::TESCameraState* a_state);
        void AfterStateUpdate(RE::TESCameraState* a_state, RE::NiPoint3& a_translation);

        // From the input sink. Positive notches zoom out. Applied before the next third-person update.
        void RequestScroll(int a_notches) { _scrollNotches.fetch_add(a_notches); }

    private:
        static constexpr std::int64_t UpdatingWindowMs = 1000;

        // Everything a game load clears.
        struct Tracking
        {
            RE::CameraState cameraState{ RE::CameraState::kTotal };
            float pollTimer{ 0.0f };
            float debugTimer{ 0.0f };
            bool paused{ false };
            bool sceneReady{ false };   // the player's scene is between its first stage and its ending
            bool targetValid{ false };  // the target resolved this frame
            bool active{ false };       // should be following right now
            bool idle{ false };         // disabled and fully eased back: no per-frame work
            std::optional<RE::NiPoint3> rawTarget;  // unsmoothed position last frame, to spot teleports
            std::optional<RE::NiPoint3> focus;      // smoothed position
            RE::NiPoint3 freeDelta;                 // how far focus moved this frame, for free camera
            RE::NiPoint3 thirdPersonOffset;
            float blend{ 0.0f };                    // 0 is vanilla, 1 is fully following
            std::optional<RE::NiPoint3> zoomFocus;  // what thrusts push the camera toward; kept while easing out
            float thrustZoom{ 0.0f };               // 0 to 1, from core::ThrustZoom
        };

        // OStim turns off the zoom controls during a scene when Improved Camera is installed. This moves the
        // game's own zoom target instead, so the game (or SmoothCam) and Improved Camera do the rest.
        void ApplyScroll(RE::TESCameraState* a_state);
        void Update(const Settings& a_settings, float a_deltaSeconds, bool a_longGap);
        void ProcessRequests(const Settings& a_settings);
        void PollScene(const Settings& a_settings, float a_deltaSeconds);
        void Follow(const Settings& a_settings, float a_deltaSeconds, bool a_longGap);
        [[nodiscard]] RE::NiPoint3 ComputeThirdPersonOffset(const Settings& a_settings, const RE::NiPoint3& a_focus);
        // PPA thrust zoom. Both return at once without PPA.
        void UpdateThrustZoom(const Settings& a_settings, float a_deltaSeconds);
        [[nodiscard]] RE::NiPoint3 ComputeThrustOffset(const Settings& a_settings, const RE::NiPoint3& a_cameraPosition, bool a_free) const;

        std::atomic<bool> _cycleRequested{ false };
        std::atomic<bool> _resetRequested{ false };
        std::atomic<int> _scrollNotches{ 0 };
        std::atomic<std::int64_t> _lastUpdateMs{ 0 };

        bool _loggedFirstUpdate{ false };
        std::chrono::steady_clock::time_point _lastUpdate{};

        Targets _targets;
        NodeCache _anchorCache;
        Tracking _track;
        core::ThrustZoom _thrustZoom;

        // The camera state whose translation holds our offset, and that offset. The state is only
        // written again while it's the one being updated, so a stale pointer is never dereferenced.
        RE::TESCameraState* _appliedState{ nullptr };
        RE::NiPoint3* _appliedTranslation{ nullptr };
        RE::NiPoint3 _appliedOffset;
    };
}
