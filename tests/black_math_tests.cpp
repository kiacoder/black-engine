#include "black_math.h"
#include "display_adjustment.h"
#include "render_extent.h"
#include "render_scene_orientation.h"
#include <bit>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <cstring>
#include <limits>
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
    {
        using namespace black;
        using Pixel=std::array<std::uint8_t,4>;
        for(unsigned i=0;i<256;++i){
            const Pixel pixel{static_cast<std::uint8_t>(i),static_cast<std::uint8_t>(255-i),
                static_cast<std::uint8_t>(i*37u),static_cast<std::uint8_t>(i*11u)};
            Pixel output{};
            Check(ApplyDisplayAdjustmentRgba8V1({},pixel,output)&&output==pixel,
                "neutral display adjustment is byte exact including alpha");
            Check(ApplyDisplayAdjustmentRgba8V1({1.f,1.f,0.f},pixel,output)&&
                output[0]==output[1]&&output[1]==output[2]&&output[3]==pixel[3],
                "display saturation zero maps to grayscale and preserves alpha");
            Check(ApplyDisplayAdjustmentRgba8V1({0.f,2.f,2.f},pixel,output)&&
                output==Pixel{0,0,0,pixel[3]},"zero brightness preserves alpha");
        }
        Pixel output{7,8,9,10};
        const auto unchanged=output;
        for(const auto invalid:{DisplayAdjustmentV1{-1.f,1.f,1.f},
            DisplayAdjustmentV1{1.f,2.01f,1.f},DisplayAdjustmentV1{1.f,1.f,std::numeric_limits<float>::quiet_NaN()},
            DisplayAdjustmentV1{std::numeric_limits<float>::infinity(),1.f,1.f}}){
            Check(!ApplyDisplayAdjustmentRgba8V1(invalid,{17,30,90,123},output)&&
                  output==unchanged,"invalid display profile preserves output");
        }
        // Saturation, contrast then brightness: independent hand-computed case.
        Check(ApplyDisplayAdjustmentRgba8V1({.5f,0.f,2.f},{255,0,0,42},output)&&
              output==Pixel{64,64,64,42},"display adjustment operation order");
    }

    {
        using black::rhi::Api;
        using black::rhi::GraphicsFrontFaceV1;
        using namespace black::render;
        const auto v=LookAtRH({1,3,7},{0,0,0},{0,1,0});
        const auto p=PerspectiveFovRH(1.0f,1.3f,.1f,100.f);
        const auto canonical=Multiply(v,p);
        for (const auto api:{Api::Direct3D,Api::Vulkan,Api::OpenGL,Api::OpenGL_ES,Api::WebGL,Api::WebGPU}) {
            const bool vk=api==Api::Vulkan;
            const auto actual=SceneViewProjection(api,v,p);
            for (int row=0;row<4;++row) for(int col=0;col<4;++col) {
                const auto expected=(vk&&col==1)?-canonical.at(row,col):canonical.at(row,col);
                Check(std::bit_cast<std::uint32_t>(actual.at(row,col))==
                      std::bit_cast<std::uint32_t>(expected),"scene clip policy changes exactly Y column");
            }
            Check(SceneSkyRayClipY(api,.75f)==(vk?-.75f:.75f),"scene sky ray Y policy");
            Check(SceneSkyRayClipY(api,0.f)==0.f && std::signbit(SceneSkyRayClipY(api,0.f))==vk,
                  "sky ray zero sign follows exact prior behavior");
            for (bool reflected:{false,true})
                Check(SceneFrontFace(api,reflected)==((vk!=reflected)?
                    GraphicsFrontFaceV1::Clockwise:GraphicsFrontFaceV1::CounterClockwise),
                    "scene winding combines camera and world reflection");
        }
        Check(Multiply(v,p).values==canonical.values,"canonical raw matrix remains unchanged");
        const Vec3 lo{-.5f,-.5f,.2f},hi{.5f,.5f,.8f};
        Check(!OutsideSceneClipBoundsV1(lo,hi,Identity()),"inside bound stays visible");
        auto outside=Identity();outside.at(3,0)=3;
        Check(OutsideSceneClipBoundsV1(lo,hi,outside),"entire off-right bounds rejected");
        outside.at(3,0)=-3;
        Check(OutsideSceneClipBoundsV1(lo,hi,outside),"entire off-left bounds rejected");
        outside.at(3,0)=1.2f;
        Check(!OutsideSceneClipBoundsV1(lo,hi,outside),"partially visible bounds retained");
        outside.at(3,0)=1.5f;
        Check(!OutsideSceneClipBoundsV1(lo,hi,outside),"touching clip edge retained");
        outside.at(3,0)=std::numeric_limits<float>::quiet_NaN();
        Check(!OutsideSceneClipBoundsV1(lo,hi,outside),"nonfinite clip transform retained conservatively");

        std::cout<<"Scene orientation oracle: six API families, exact matrix/sky/winding checks\n";
    }

    {
        using namespace black::limits;
        const auto limit=Maximum(Kind::SurfaceDimension);
        const auto prior=Snapshot(Kind::SurfaceDimension);
        Check(black::render::IsValidExtent({static_cast<std::uint32_t>(limit),1}),"surface ceiling is inclusive");
        Check(!black::render::IsValidExtent({static_cast<std::uint32_t>(limit+1),1}),"surface ceiling rejection");
        const auto after=Snapshot(Kind::SurfaceDimension);
        Check(after.rejections==prior.rejections+1&&after.largestRejected.observed>=limit+1&&
              after.largestRejected.maximum==limit,"surface structured rejection telemetry");
        for (std::size_t i=0;i<static_cast<std::size_t>(Kind::Count);++i) {
            const auto kind=static_cast<Kind>(i);
            const auto spec=Describe(kind);const auto before=Snapshot(kind);
            Check(!spec.name.empty()&&spec.maximum>0&&Within(kind,spec.maximum),"named limit inclusive");
            Check(!Within(kind,spec.maximum+1),"named limit rejects cap plus one");
            const auto observed=Snapshot(kind);
            const auto exact=ConsumeLastExceeded();
            Check(exact&&exact->kind==kind&&exact->observed==spec.maximum+1&&
                  exact->maximum==spec.maximum&&!ConsumeLastExceeded(),"exact structured rejection is consumable");
            Check(observed.rejections==before.rejections+1&&observed.largestRejected.kind==kind&&
                observed.largestRejected.maximum==spec.maximum&&observed.largestRejected.observed>=spec.maximum+1,
                "every structured limit kind reports exact boundary and rejection");
        }
        Check(SaturatingAdd(UINT64_MAX,1)==UINT64_MAX,"limit attempted value saturates instead of wrapping");
        std::cout<<"Named limit telemetry boundary oracle: ten kinds\n";
    }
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

    // BE-004: checked homogeneous transform distinguishes invalid w
    // from an ordinary affine point; it never mutates output on failure.
    Vec3 checked{9,8,7};
    auto rejectedW = [&](float w) {
        Mat4 m = Identity();m.at(3,3)=w;
        Check(!TryTransformPoint(point,m,checked), "zero/near-zero/nonfinite w rejected");
        Check(checked.x==9 && checked.y==8 && checked.z==7, "failed projection leaves output unchanged");
        const auto invalid=TransformPoint(point,m);
        Check(std::isnan(invalid.x)&&std::isnan(invalid.y)&&std::isnan(invalid.z), "legacy transform emits invalid sentinel");
    };
    rejectedW(0.0f);
    rejectedW(-0.0f);
    rejectedW(kMinHomogeneousW * 0.5f);
    rejectedW(-kMinHomogeneousW);
    rejectedW(std::numeric_limits<float>::infinity());
    rejectedW(std::numeric_limits<float>::quiet_NaN());
    Mat4 negativeW=Identity();negativeW.at(3,3)=-2.0f;
    Check(TryTransformPoint(point,negativeW,checked) &&
          Near(checked.x,-0.5f)&&Near(checked.y,1.0f)&&Near(checked.z,-1.5f),
          "negative finite homogeneous w still divides correctly");
    Mat4 overflow=Identity();overflow.at(3,3)=2*kMinHomogeneousW;
    checked={9,8,7};
    Check(!TryTransformPoint({std::numeric_limits<float>::max(),0,0},overflow,checked) &&
          checked.x==9&&checked.y==8&&checked.z==7, "nonfinite divided coordinate rejected");
    Mat4 nonfinite=Identity();nonfinite.at(0,0)=std::numeric_limits<float>::infinity();
    Check(!TryTransformPoint(point,nonfinite,checked), "nonfinite transformed numerator rejected");

    // BE-005: every accepted degenerate-up view remains orthonormal and
    // right-handed. Coincident or nonfinite directions fail transactionally.
    auto rigidRH = [](const Mat4& m) {
        for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
            double dot=0;for(int k=0;k<3;++k)dot+=double(m.at(k,i))*m.at(k,j);
            if(!std::isfinite(dot)||std::abs(dot-(i==j?1.0:0.0))>1.e-4)return false;
        }
        const double determinant =
            double(m.at(0,0))*(m.at(1,1)*m.at(2,2)-m.at(1,2)*m.at(2,1))-
            double(m.at(0,1))*(m.at(1,0)*m.at(2,2)-m.at(1,2)*m.at(2,0))+
            double(m.at(0,2))*(m.at(1,0)*m.at(2,1)-m.at(1,1)*m.at(2,0));
        return std::abs(determinant-1.0)<1.e-4;
    };
    for(const Vec3 up : {Vec3{0,1,0},Vec3{0,-1,0},Vec3{0,0,0},Vec3{1.e-9f,1,0}}) {
        Mat4 pole{};
        Check(TryLookAtRH({0,5,0},{0,0,0},up,pole) && rigidRH(pole), "parallel/zero/near-parallel up finds rigid alternate basis");
        const auto eye=TransformPoint({0,5,0},pole),target=TransformPoint({0,0,0},pole);
        Check(Near(eye.x,0)&&Near(eye.y,0)&&Near(eye.z,0)&&Near(target.z,-5), "pole view maps eye to origin and target forward");
    }
    Mat4 kept=translate;
    Check(!TryLookAtRH({3,4,5},{3,4,5},{0,1,0},kept) && kept.values==translate.values,
          "coincident camera target refused transactionally");
    Check(LookAtRH({3,4,5},{3,4,5},{0,1,0}).values==Identity().values, "legacy invalid look-at returns identity");
    Check(!TryLookAtRH({0,0,0},{0,0,-1},{0,std::numeric_limits<float>::quiet_NaN(),0},kept),
          "nonfinite camera up rejected");
    Check(TryLookAtRH({1.e30f,0,0},{-1.e30f,0,0},{0,1,0},kept) && rigidRH(kept),
          "large finite direction normalizes without squared-length overflow");
    Check(TryLookToRH({0,0,0},{1.e-30f,0,0},{0,1,0},kept) && rigidRH(kept),
          "small finite direction normalizes without squared-length underflow");
    Check(!TryLookToRH({0,0,0},{0,0,0},{0,1,0},kept), "zero look direction refused");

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

    Mat4 checkedProjection = translate;
    Check(TryPerspectiveFovRH(pi/2, 2, 1, 10, checkedProjection) &&
          checkedProjection.values == wide.values, "checked projection matches legacy valid result exactly");
    for (const auto& params : {std::array<float,4>{0,1,1,10}, {pi,1,1,10},
                               {1,0,1,10}, {1,1,0,10}, {1,1,10,10},
                               {1,1,10,1}}) {
        Check(!TryPerspectiveFovRH(params[0],params[1],params[2],params[3],checkedProjection) &&
              checkedProjection.values==wide.values, "invalid projection preserves previous matrix");
    }
    for (const float invalid : {std::numeric_limits<float>::infinity(),
                                std::numeric_limits<float>::quiet_NaN()}) {
        for (std::size_t component=0; component<4; ++component) {
            std::array<float,4> params{1,1,1,10};
            params[component]=invalid;
            Check(!TryPerspectiveFovRH(params[0],params[1],params[2],params[3],checkedProjection) &&
                  checkedProjection.values==wide.values, "nonfinite projection preserves previous matrix");
        }
    }
    Check(PerspectiveFovRH(1,0,1,10).values==Mat4{}.values,
          "legacy invalid projection still returns zero sentinel");
    Check(TryPerspectiveFovRH(1,1,1.e20f,1.e21f,checkedProjection) &&
          std::isfinite(checkedProjection.at(3,2)) && checkedProjection.at(3,2)<0,
          "representable depth coefficient survives intermediate product overflow");
    Check(TryPerspectiveFovRH(1,1,1.e-25f,1.e-24f,checkedProjection) &&
          std::isfinite(checkedProjection.at(3,2)) && checkedProjection.at(3,2)<0,
          "representable depth coefficient survives intermediate product underflow");

    // BE-007/008: the same pure extent policy drives allocation, graph,
    // viewport and packed shadow/lighting factors on all platforms.
    using namespace black::render;
    static_assert(IsValidExtent({7680,4320}));
    static_assert(IsValidExtent({16384,16384}));
    static_assert(!IsValidExtent({0,480}));
    static_assert(!IsValidExtent({640,0}));
    static_assert(!IsValidExtent({kMaxSurfaceDimension+1,720}));
    Extent transport{7,9};
    Check(TryAerialCacheExtent({1920,1080},transport) &&
          transport.width==3840&&transport.height==1080, "1080p aerial cache checked double width");
    Check(TryAerialCacheExtent({4096,500},transport) &&
          transport.width==8192&&transport.height==500, "wide aerial cache within original pixel budget");
    for (Extent invalid : {Extent{0,100},Extent{100,0},Extent{4097,1},
                           Extent{1920,1081},Extent{3840,2160},
                           Extent{(std::numeric_limits<std::uint32_t>::max)(),1}}) {
        const auto previous=transport;
        Check(!TryAerialCacheExtent(invalid,transport)&&
              transport.width==previous.width&&transport.height==previous.height,
              "invalid/ineligible aerial extent refused without mutating output");
    }
    std::array<float,2> factors{7.0f,9.0f};
    Check(!TryViewportFactors({0,100},factors)&&factors[0]==7&&factors[1]==9,
          "zero-width viewport refused before division");
    Check(!TryViewportFactors({100,0},factors)&&factors[0]==7&&factors[1]==9,
          "zero-height viewport refused before division");
    Check(!TryViewportFactors({kMaxSurfaceDimension+1,100},factors)&&factors[0]==7&&factors[1]==9,
          "oversized viewport refused before division");
    Check(TryViewportFactors({1920,1080},factors)&&Near(factors[0],2.0f/1920)&&
          Near(factors[1],2.0f/1080)&&std::isfinite(factors[0])&&std::isfinite(factors[1]),
          "validated viewport factors match original ABI");
    Check(TryViewportFactors({1,1},factors)&&factors[0]==2&&factors[1]==2,
          "smallest live viewport is finite");

    if (failures) { std::cerr << failures << " BlackMath check(s) failed\n"; return EXIT_FAILURE; }
    std::cout << "All BlackMath checks passed\n";
    return EXIT_SUCCESS;
}
