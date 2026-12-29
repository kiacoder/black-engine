#include "camera.h"

#include <algorithm>
#include <cmath>

namespace black {

namespace {
bool Finite(math::Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
} // namespace

bool Camera::IsValid() const noexcept {
    return Finite(position) && std::isfinite(yaw) && std::isfinite(pitch);
}

math::Vec3 Camera::Forward() const noexcept {
    if (!std::isfinite(yaw) || !std::isfinite(pitch)) return {0.0f,0.0f,-1.0f};
    const float horizontal = std::cos(pitch);
    return {std::sin(yaw) * horizontal, std::sin(pitch), -std::cos(yaw) * horizontal};
}

bool Camera::TryView(math::Mat4& output) const noexcept {
    if (!IsValid()) return false;
    // Direction-based view avoids eye + direction rounding back to eye at
    // large world coordinates.
    return math::TryLookToRH(position, Forward(), {0.0f, 1.0f, 0.0f}, output);
}

math::Mat4 Camera::View() const noexcept {
    auto output = math::Identity();
    (void)TryView(output);
    return output;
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
    if (!IsValid() || !Finite({strafe,vertical,forward}) ||
        !std::isfinite(seconds) || seconds <= 0.0f) return;
    const float length = std::sqrt(strafe * strafe + vertical * vertical + forward * forward);
    if (length <= 0.0f) return;
    if (!std::isfinite(length)) {
        // Finite but very large inputs can overflow their float squared sum.
        const double robust = std::hypot(double(strafe),double(vertical),double(forward));
        strafe = float(strafe / robust);
        vertical = float(vertical / robust);
        forward = float(forward / robust);
    } else if (length > 1.0f) {
        strafe /= length; vertical /= length; forward /= length;
    }
    const float distance = unitsPerSecond * seconds;
    if (!std::isfinite(distance)) return;
    const math::Vec3 next{
        position.x + (std::cos(yaw) * strafe + std::sin(yaw) * forward) * distance,
        position.y + vertical * distance,
        position.z + (std::sin(yaw) * strafe - std::cos(yaw) * forward) * distance};
    // Reject overflow transactionally; never accept only part of a movement.
    if (Finite(next)) position = next;
}

} // namespace black
