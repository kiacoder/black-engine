#pragma once
#include "black_math.h"

namespace black {

struct Camera {
    math::Vec3 position{0.0f, 0.0f, 4.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;

    // Directly authored fields remain public; check finite state before use.
    bool IsValid() const noexcept;
    // Invalid authored angles return the default forward direction.
    math::Vec3 Forward() const noexcept;
    // Checked view rejects invalid/unrepresentable poses without touching output.
    bool TryView(math::Mat4& output) const noexcept;
    // Compatibility wrapper returns identity when TryView fails.
    math::Mat4 View() const noexcept;
    void Look(float yawDelta, float pitchDelta) noexcept;
    // Apply device-independent raw relative mouse counts while look is active.
    // Sensitivity must be finite and in (0,0.1); each event is bounded to pi radians.
    void LookRaw(int deltaX, int deltaY, float radiansPerCount = 0.003f) noexcept;
    // Inputs are local horizontal strafe/forward and world vertical; diagonal motion is normalized.
    void Move(float strafe, float vertical, float forward, float seconds) noexcept;
};

} // namespace black
