#include "black_math.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <cstring>
#include <type_traits>
#include <utility>

#if defined(__linux__)
#include <sys/resource.h>
#endif

namespace {
int failures = 0;
void Check(bool condition, const char* name) {
    if (!condition) { std::cerr << "FAIL: " << name << '\n'; ++failures; }
}
bool Near(float a, float b, float epsilon = 1e-4f) { return std::fabs(a - b) <= epsilon; }
}

int main(int argc, char** argv) {
    using namespace black::math;
    static_assert(sizeof(Mat4) == 16 * sizeof(float));
    static_assert(std::is_aggregate_v<Mat4> && std::is_trivially_copyable_v<Mat4>);
    static_assert(noexcept(std::declval<Mat4&>().at(0, 0)));
    static_assert(noexcept(std::declval<const Mat4&>().at(0, 0)));

    // Invoked only by the subprocess regression harness. The operation must
    // terminate before reading/writing; a returned value is a test failure.
    if (argc == 5 && std::strcmp(argv[1], "--invalid-matrix-access") == 0) {
#if defined(_MSC_VER)
        // Do not open Windows Error Reporting dialogs for intentional crashes.
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#elif defined(__linux__)
        const rlimit noCore{0, 0};
        (void)setrlimit(RLIMIT_CORE, &noCore);
#endif
        const int row = std::atoi(argv[2]);
        const int column = std::atoi(argv[3]);
        Mat4 matrix{};
        if (std::strcmp(argv[4], "mutable") == 0) {
            matrix.at(row, column) = 123.0f;
        } else if (std::strcmp(argv[4], "const") == 0) {
            const Mat4& readOnly = matrix;
            volatile float value = readOnly.at(row, column);
            (void)value;
        } else {
            return EXIT_FAILURE;
        }
        std::cerr << "FAIL: invalid matrix index returned instead of aborting\n";
        return EXIT_SUCCESS;
    }

    Mat4 cells{};
    const Mat4& readOnlyCells = cells;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            const float value = float(row * 4 + column) + 0.25f;
            cells.at(row, column) = value;
            Check(&cells.at(row, column) == &cells.values[row * 4 + column], "mutable access aliases exactly its own cell");
            Check(readOnlyCells.at(row, column) == value, "const valid-cell read");
        }
    }
    for (int i = 0; i < 16; ++i) {
        Check(cells.values[i] == float(i) + 0.25f, "row-major layout preserved");
    }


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
