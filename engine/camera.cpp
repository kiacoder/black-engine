#include "camera.h"

#include <algorithm>
#include <cmath>

namespace black {

math::Vec3 Camera::Forward() const noexcept {
    const float horizontal = std::cos(pitch);
    return {std::sin(yaw) * horizontal, std::sin(pitch), -std::cos(yaw) * horizontal};
}

math::Mat4 Camera::View() const noexcept {
    const auto direction = Forward();
    // Direction-based view avoids eye + direction rounding back to eye at
    // large world coordinates.
    return math::LookToRH(position, direction, {0.0f, 1.0f, 0.0f});
}

void Camera::Look(float yawDelta, float pitchDelta) noexcept {
    constexpr float pitchLimit = 1.55334306f; // Keep a nonzero horizontal component near the poles.
    yaw = std::remainder(yaw + yawDelta, 6.283185307f);
    pitch = std::clamp(pitch + pitchDelta, -pitchLimit, pitchLimit);
}

void Camera::LookRaw(int deltaX, int deltaY, float radiansPerCount) noexcept {
    Look(static_cast<float>(deltaX) * radiansPerCount,
         -static_cast<float>(deltaY) * radiansPerCount);
}

void Camera::Move(float strafe, float vertical, float forward, float seconds) noexcept {
    constexpr float unitsPerSecond = 3.0f;
    const float length = std::sqrt(strafe * strafe + vertical * vertical + forward * forward);
    if (length <= 0.0f || seconds <= 0.0f) return;
    if (length > 1.0f) { strafe /= length; vertical /= length; forward /= length; }
    const float distance = unitsPerSecond * seconds;
    position.x += (std::cos(yaw) * strafe + std::sin(yaw) * forward) * distance;
    position.y += vertical * distance;
    position.z += (std::sin(yaw) * strafe - std::cos(yaw) * forward) * distance;
}

} // namespace black
