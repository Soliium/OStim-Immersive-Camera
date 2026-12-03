#include "Camera.h"

#include "Game.h"
#include "PPA/PPA.h"

namespace oic
{
    namespace
    {
        constexpr float PollInterval = 0.25f;
        // PPA thrust zoom: the push-in at 100% intensity, never more than this share of the way to the
        // focus point, and none when the camera is already this close.
        constexpr float MaxThrustPush = 30.0f;
        constexpr float MaxThrustShare = 0.5f;
        constexpr float MinThrustDistance = 10.0f;
        constexpr float DebugInterval = 5.0f;
        constexpr float BlendTimeConstant = 0.2f;
        constexpr float MaxDeltaSeconds = 0.1f;
        constexpr float LongGapSeconds = 0.5f;
        constexpr float BlendEpsilon = 0.005f;
        // A same-target jump this large in one frame is a teleport, such as OStim moving a scene.
        constexpr float TeleportDistance = 512.0f;

        // Third-person zoom: used when the game doesn't have the INI setting. 1 is zoomed all the way out.
        constexpr float DefaultMinZoom = -0.2f;
        constexpr float DefaultZoomIncrement = 0.1f;
        constexpr float MinZoomIncrement = 0.01f;
        constexpr float MaxZoom = 1.0f;

        constexpr auto AnchorNode = "Camera3rd [Cam3]";
        constexpr auto AnchorFallbackNode = "NPC Head [Head]";

        [[nodiscard]] float IniFloat(const char* a_name, float a_fallback)
        {
            const auto* setting = RE::GetINISetting(a_name);
            return setting && setting->GetType() == RE::Setting::Type::kFloat ? setting->GetFloat() : a_fallback;
        }

        [[nodiscard]] bool IsZero(const RE::NiPoint3& a_point)
        {
            return a_point.x == 0.0f && a_point.y == 0.0f && a_point.z == 0.0f;
        }

        // The same writes SmoothCam's SetPosition makes: the camera root, its NiCamera, and the
        // world-to-screen matrix. Rotation is left alone.
        void WriteCameraPosition(RE::PlayerCamera* a_camera, const RE::NiPoint3& a_position)
        {
            auto* root = a_camera->cameraRoot.get();
            if (!root) {
                return;
            }
            root->local.translate = a_position;
            root->world.translate = a_position;
            for (const auto& child : root->GetChildren()) {
                if (auto* niCamera = child ? netimmerse_cast<RE::NiCamera*>(child.get()) : nullptr) {
                    niCamera->world.translate = a_position;
                    // NiCamera world-to-screen matrix update. SmoothCam's offset_ids.h: ComputeToScreenMatrix,
                    // SE 69271 / AE 70641, called as void(RE::NiCamera*). Not in CommonLibSSE-NG.
                    using ComputeToScreenMatrix_t = void(RE::NiCamera*);
                    static REL::Relocation<ComputeToScreenMatrix_t> computeToScreenMatrix{ RELOCATION_ID(69271, 70641) };
                    computeToScreenMatrix(niCamera);
                    return;
                }
            }
        }
    }

    Camera& Camera::Get()
    {
        static Camera camera;
        return camera;
    }

    void Camera::BeforeStateUpdate(RE::TESCameraState* a_state)
    {
        // Only the state that holds the offset is touched, and only while it's the one being updated.
        // The game and SmoothCam never see the offset, so it can't build up from frame to frame.
        if (_appliedState && _appliedState == a_state) {
            *_appliedTranslation -= _appliedOffset;
            _appliedState = nullptr;
            _appliedTranslation = nullptr;
        }
        ApplyScroll(a_state);
    }

    void Camera::ApplyScroll(RE::TESCameraState* a_state)
    {
        // Taken in any state, so scrolling in free camera isn't saved up for later.
        const int notches = _scrollNotches.exchange(0);
        if (notches == 0 || a_state->id != RE::CameraState::kThirdPerson || !_track.sceneReady || _track.paused) {
            return;
        }
        const auto settings = Config::Get();
        if (!settings->enabled || !settings->scrollZoom) {
            return;
        }
        auto* state = static_cast<RE::ThirdPersonState*>(a_state);
        const float minZoom = IniFloat("fMinCurrentZoom:Camera", DefaultMinZoom);
        const float increment = std::max(IniFloat("fMouseWheelZoomIncrement:Camera", DefaultZoomIncrement), MinZoomIncrement);
        const float before = state->targetZoomOffset;
        state->targetZoomOffset = core::ScrollZoom(before, notches, increment, minZoom, MaxZoom);
        logger::debug("Camera: scroll {} zoom {:.3f} -> {:.3f} (min {:.3f}, step {:.3f})", notches, before, state->targetZoomOffset,
            minZoom, increment);
    }

    void Camera::AfterStateUpdate(RE::TESCameraState* a_state, RE::NiPoint3& a_translation)
    {
        auto* camera = RE::PlayerCamera::GetSingleton();
        if (!camera || camera->currentState.get() != a_state) {
            return;
        }
        if (!_loggedFirstUpdate) {
            _loggedFirstUpdate = true;
            logger::info("Camera: update hook reached its first update");
        }

        const auto now = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration<float>(now - _lastUpdate).count();
        _lastUpdate = now;
        _lastUpdateMs.store(core::NowMs());

        const auto settings = Config::Get();

        // Does nothing without PPA.
        PPA::SetListening(settings->enabled && settings->thrustEffect);

        // Disabled and fully eased back: nothing to do until it's turned on again.
        if (!settings->enabled && _track.blend == 0.0f && _track.thrustZoom == 0.0f && !_resetRequested.load()) {
            if (!_track.idle) {
                _track.idle = true;
                _track.focus.reset();
                _track.rawTarget.reset();
                _track.freeDelta = {};
                logger::debug("Camera: idle while disabled");
            }
            return;
        }
        if (_track.idle) {
            // Look at the scene straight away after being turned back on.
            _track.idle = false;
            _track.pollTimer = 0.0f;
        }

        const bool longGap = elapsed > LongGapSeconds;
        // Switching state makes the game move the camera anyway. Don't carry a free camera delta across.
        const bool stateChanged = a_state->id != _track.cameraState;
        _track.cameraState = a_state->id;

        Update(*settings, std::clamp(elapsed, 0.0f, MaxDeltaSeconds), longGap || stateChanged);

        // Free camera keeps the target's movement. Everything in 'offset' is taken back out before the next update.
        const bool free = a_state->id == RE::CameraState::kFree;
        bool moved = false;
        RE::NiPoint3 offset;
        if (free) {
            if (!_track.paused && _track.active && _track.targetValid && !IsZero(_track.freeDelta)) {
                a_translation += _track.freeDelta;
                moved = true;
            }
        } else if (_track.blend > 0.0f) {
            offset = _track.thirdPersonOffset * _track.blend;
            moved = true;
        }
        offset += ComputeThrustOffset(*settings, a_translation + offset, free);

        if (!IsZero(offset)) {
            _appliedOffset = offset;
            a_translation += offset;
            _appliedState = a_state;
            _appliedTranslation = &a_translation;
            moved = true;
        }
        if (moved) {
            WriteCameraPosition(camera, a_translation);
        }
        _track.freeDelta = {};
    }

    void Camera::Update(const Settings& a_settings, float a_deltaSeconds, bool a_longGap)
    {
        ProcessRequests(a_settings);

        const bool paused = IsGameMenuOpen();
        if (paused != _track.paused) {
            _track.paused = paused;
            logger::debug("Camera: tracking {} (menu)", paused ? "paused" : "resumed");
        }
        // The camera keeps its last offset, so the scene behind a menu doesn't jump.
        if (paused) {
            return;
        }

        PollScene(a_settings, a_deltaSeconds);
        Follow(a_settings, a_deltaSeconds, a_longGap);
        UpdateThrustZoom(a_settings, a_deltaSeconds);
    }

    void Camera::ProcessRequests(const Settings& a_settings)
    {
        if (_resetRequested.exchange(false)) {
            _targets.Clear();
            _anchorCache.Clear();
            _track = {};
            _thrustZoom.Reset();
            PPA::Reset();
            Scene::Get().Reset();
            logger::info("Reset: tracking cleared for game load");
        }
        if (_cycleRequested.exchange(false)) {
            const auto& scene = Scene::Get();
            if (!a_settings.enabled) {
                logger::info("Target cycle ignored: tracking is off");
            } else if (!scene.InScene()) {
                logger::info("Target cycle ignored: the player isn't in a scene");
                Notify("OImmersive Camera: no scene running");
            } else if (!_track.sceneReady) {
                const auto reason = scene.IsFinishing() ? "the scene is ending"sv : "waiting for the first stage"sv;
                logger::info("Target cycle ignored: {}", reason);
                Notify(std::format("OImmersive Camera: {}", reason));
            } else if (_targets.Cycle(scene.Participants())) {
                // The focus stays put so the camera glides to the new target, which mustn't read as a teleport.
                _track.rawTarget.reset();
                Notify(std::format("OImmersive Camera: {}", _targets.DescribeSelection()));
            } else {
                Notify("OImmersive Camera: no targets found");
            }
        }
    }

    void Camera::PollScene(const Settings& a_settings, float a_deltaSeconds)
    {
        auto& scene = Scene::Get();
        _track.pollTimer -= a_deltaSeconds;
        const bool dirty = scene.ConsumeDirty();
        if (_track.pollTimer > 0.0f && !dirty) {
            return;
        }
        _track.pollTimer = PollInterval;

        const bool wasReady = _track.sceneReady;
        const bool changed = scene.Poll();
        _track.sceneReady = scene.IsPlaying();
        if (!_track.sceneReady) {
            // The camera eases back from its last offset, so it doesn't move to whoever is left.
            _track.focus.reset();
            _track.rawTarget.reset();
            if (scene.IsPaused()) {
                // The player left a scene that keeps running; the target stays for when it resumes. OStim
                // has no such state (IsPaused() is always false), so this is kept only to match SL Immersive Camera.
                if (wasReady) {
                    logger::info("Tracking pauses: the player is unlocked");
                }
            } else if (_targets.HasTarget()) {
                logger::info("Tracking stops: the scene is finishing");
                _targets.Clear();
            }
            return;
        }
        if (!wasReady) {
            // The target is only chosen now, because actors join the thread one at a time during setup.
            logger::info("Tracking starts: thread={}", scene.ThreadIndex());
        }
        // A stage event, a changed cast or a lost target can all mean the 3D changed.
        if (!wasReady || changed || dirty || !_targets.HasTarget() || (a_settings.enabled && !_track.targetValid)) {
            _targets.Rebuild(scene.Participants());
        }
    }

    void Camera::Follow(const Settings& a_settings, float a_deltaSeconds, bool a_longGap)
    {
        const bool enabled = a_settings.enabled;
        const auto target = (enabled && _track.sceneReady) ? _targets.ResolveWorld() : std::nullopt;
        _track.targetValid = target.has_value();
        _track.active = enabled && _track.sceneReady && _targets.HasTarget();

        // Turning back on starts from the target's current position, not from where it was.
        if (!enabled) {
            _track.focus.reset();
            _track.rawTarget.reset();
        }

        if (target) {
            const bool teleported = _track.focus && _track.rawTarget && _track.rawTarget->GetDistance(*target) > TeleportDistance;
            if (!_track.focus || a_longGap || teleported) {
                if (!_track.focus && a_longGap) {
                    _track.blend = 0.0f;
                }
                _track.focus = *target;
                _track.freeDelta = {};
            } else {
                const auto step = (*target - *_track.focus) * core::DampAlpha(a_deltaSeconds, a_settings.smoothing);
                *_track.focus += step;
                _track.freeDelta = step;
            }
            _track.rawTarget = *target;
            _track.zoomFocus = *_track.focus;
            _track.thirdPersonOffset = ComputeThirdPersonOffset(a_settings, *_track.focus);
        }

        // With no target this frame the last offset simply holds until a new one resolves.
        const float wanted = _track.active ? 1.0f : 0.0f;
        if (a_longGap && !_track.active) {
            _track.blend = 0.0f;
        } else {
            _track.blend += (wanted - _track.blend) * core::DampAlpha(a_deltaSeconds, BlendTimeConstant);
        }
        if (!_track.active && _track.blend < BlendEpsilon) {
            _track.blend = 0.0f;
        }

        if (a_settings.debugLogging && _track.active && _track.focus) {
            _track.debugTimer -= a_deltaSeconds;
            if (_track.debugTimer <= 0.0f) {
                _track.debugTimer = DebugInterval;
                logger::debug("Camera: following focus=({:.1f}, {:.1f}, {:.1f}) offset=({:.1f}, {:.1f}, {:.1f}) blend={:.2f} targetValid={}",
                    _track.focus->x, _track.focus->y, _track.focus->z, _track.thirdPersonOffset.x, _track.thirdPersonOffset.y,
                    _track.thirdPersonOffset.z, _track.blend, _track.targetValid);
                if (PPA::IsInstalled()) {
                    logger::debug("Camera: PPA thrust zoom={:.2f}", _track.thrustZoom);
                }
            }
        }
    }

    void Camera::UpdateThrustZoom(const Settings& a_settings, float a_deltaSeconds)
    {
        if (!PPA::IsInstalled()) {
            return;
        }
        const bool wanted = a_settings.thrustEffect && _track.active;
        PPA::SetTrackedActor(wanted ? _targets.SelectedActor() : RE::ActorHandle{});
        const auto depth = wanted ? PPA::TakeDepth() : std::nullopt;
        if (!depth && _track.thrustZoom == 0.0f) {
            _thrustZoom.Reset();
            return;
        }
        _track.thrustZoom = _thrustZoom.Update(depth, a_deltaSeconds);
    }

    RE::NiPoint3 Camera::ComputeThrustOffset(const Settings& a_settings, const RE::NiPoint3& a_cameraPosition, bool a_free) const
    {
        // While paused the zoom holds, like the follow offset, so the scene behind a menu doesn't jump.
        if (_track.thrustZoom <= 0.0f || !_track.zoomFocus) {
            return {};
        }
        // Third person looks at the raised focus point and eases with the follow blend. Free camera
        // doesn't use the vertical offset, and its zoom eases out on its own.
        auto focus = *_track.zoomFocus;
        float scale = 1.0f;
        if (!a_free) {
            focus.z += a_settings.verticalOffset;
            scale = _track.blend;
        }
        const auto toFocus = focus - a_cameraPosition;
        const float distance = toFocus.Length();
        if (distance < MinThrustDistance) {
            return {};
        }
        const float push = std::min(_track.thrustZoom * (a_settings.thrustIntensity / 100.0f) * MaxThrustPush, distance * MaxThrustShare) * scale;
        return toFocus * (push / distance);
    }

    RE::NiPoint3 Camera::ComputeThirdPersonOffset(const Settings& a_settings, const RE::NiPoint3& a_focus)
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return {};
        }

        // The node vanilla third person orbits, so moving by (target - anchor) moves the whole orbit.
        static const RE::BSFixedString anchorName(AnchorNode);
        static const RE::BSFixedString fallbackName(AnchorFallbackNode);
        const auto* anchorNode = _anchorCache.Resolve(player, anchorName);
        if (!anchorNode) {
            anchorNode = _anchorCache.Resolve(player, fallbackName);
        }
        const auto anchor = anchorNode ? anchorNode->world.translate : player->GetPosition();

        auto wanted = a_focus;
        wanted.z += a_settings.verticalOffset;

        const auto offset = wanted - anchor;
        return offset * core::ClampLengthFactor(offset.Length(), a_settings.maxOffset);
    }
}
