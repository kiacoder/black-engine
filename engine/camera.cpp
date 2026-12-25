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
    constexpr double pitchLimit = 1.55334306; // Keep a nonzero horizontal component near the poles.
    if (!std::isfinite(yawDelta) || !std::isfinite(pitchDelta)) return;
    const double currentYaw=std::isfinite(yaw)?yaw:0.0;
    const double currentPitch=std::isfinite(pitch)?pitch:0.0;
    yaw=static_cast<float>(std::remainder(currentYaw+double(yawDelta),6.283185307179586));
    pitch=static_cast<float>(std::clamp(currentPitch+double(pitchDelta),-pitchLimit,pitchLimit));
}

void Camera::LookRaw(int deltaX, int deltaY, float radiansPerCount) noexcept {
    // Reject invalid sensitivities and bound anomalous event packets before
    // narrowing. Ordinary raw movement remains exactly additive.
    if (!std::isfinite(radiansPerCount) || radiansPerCount <= 0.0f || radiansPerCount >= 0.1f) return;
    constexpr double limit=3.141592653589793;
    const double x=std::clamp(double(deltaX)*double(radiansPerCount),-limit,limit);
    const double y=std::clamp(-double(deltaY)*double(radiansPerCount),-limit,limit);
    Look(static_cast<float>(x),static_cast<float>(y));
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
