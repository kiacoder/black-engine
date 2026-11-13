#include "black_math.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {
int failures = 0;
void Check(bool condition, const char* name) {
    if (!condition) { std::cerr << "FAIL: " << name << '\n'; ++failures; }
}
bool Near(float a, float b, float epsilon = 1e-4f) { return std::fabs(a - b) <= epsilon; }
}

int main() {
    using namespace black::math;

    const Mat4 identity = Identity();
    const Vec3 point{1.0f, -2.0f, 3.0f};
    const Vec3 unchanged = TransformPoint(point, identity);
    Check(Near(unchanged.x, 1.0f) && Near(unchanged.y, -2.0f) && Near(unchanged.z, 3.0f), "identity point transform");

    Mat4 scale = Identity();
    scale.at(0, 0) = 2.0f; scale.at(1, 1) = 3.0f; scale.at(2, 2) = 4.0f;
    Mat4 translate = Identity();
    translate.at(3, 0) = 5.0f; translate.at(3, 1) = 6.0f; translate.at(3, 2) = 7.0f;
    const Vec3 composed = TransformPoint(point, Multiply(scale, translate));
    Check(Near(composed.x, 7.0f) && Near(composed.y, 0.0f) && Near(composed.z, 19.0f), "row-vector matrix composition");

    const Mat4 view = LookAtRH({0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const Vec3 originInView = TransformPoint({0.0f, 0.0f, 0.0f}, view);
    Check(Near(originInView.z, -5.0f), "right-handed look-at view space");

    constexpr float pi = 3.14159265358979323846f;
    const Mat4 projection = PerspectiveFovRH(pi / 2.0f, 1.0f, 1.0f, 10.0f);
    const Vec3 center = TransformPoint({0.0f, 0.0f, -2.0f}, projection);
    Check(Near(center.x, 0.0f) && Near(center.y, 0.0f), "perspective center maps to center");
    Check(center.z > 0.0f && center.z < 1.0f, "perspective depth lies in zero-to-one range");
    const Vec3 nearDepth = TransformPoint({0.0f, 0.0f, -1.0f}, projection);
    const Vec3 farDepth = TransformPoint({0.0f, 0.0f, -10.0f}, projection);
    Check(Near(nearDepth.z, 0.0f) && Near(farDepth.z, 1.0f), "near and far map to D3D depth endpoints");

    const Mat4 wide = PerspectiveFovRH(pi / 2.0f, 2.0f, 1.0f, 10.0f);
    Check(Near(wide.at(0, 0), projection.at(0, 0) * 0.5f), "aspect ratio changes horizontal field mapping");

    if (failures) { std::cerr << failures << " BlackMath check(s) failed\n"; return EXIT_FAILURE; }
    std::cout << "All BlackMath checks passed\n";
    return EXIT_SUCCESS;
}
