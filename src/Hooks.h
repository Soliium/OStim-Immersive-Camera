#pragma once

namespace oic::Hooks
{
    // Wraps TESCameraState::Update on ThirdPersonState and FreeCameraState. Call from a task queued on
    // the first kPostLoadGame / kNewGame, after SmoothCam has wrapped the same slots, so these hooks sit
    // outside SmoothCam's and see its final pose. Safe to call more than once.
    void Install();
}
