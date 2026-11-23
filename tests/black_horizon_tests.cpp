#include "black_horizon.h"
#include "black_horizon_gpu.h"
#include "black_horizon_material.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

int main() {
    using namespace black::horizon;
    int failures=0;
    auto check=[&](bool ok,const char* why) {
        if (!ok) { std::cerr<<"FAIL: "<<why<<'\n'; ++failures; }
    };
    DirectionalLight light;
    Surface surface;
    LightingEnvironment ambient;
    check(Validate(light) && Validate(surface) && Validate(ambient),"valid defaults");
    const auto up=Float3{0,1,0};
    const auto direct=EvaluateDirect(light,surface,up,up);
    check(direct[0]>0 && std::isfinite(direct[0]),"frontlit finite and positive");
    check(EvaluateDirect(light,surface,Float3{0,-1,0},up)==Float3{},"backface is dark");
    check(EvaluateDirect(light,surface,Float3{},up)==Float3{},"invalid normal fails closed");
    check(EvaluateDirect(light,surface,up,Float3{})==Float3{},"invalid view fails closed");
    auto scaled=light; scaled.illuminanceLux*=2;
    const auto brighter=EvaluateDirect(scaled,surface,up,up);
    check(std::abs(brighter[0]-2*direct[0])<0.001f,"radiance scales with illuminance");
    auto rotated=light; rotated.directionToLight={0,-1,0};
    check(EvaluateDirect(rotated,surface,up,up)==Float3{},"rotated light changes shading");
    auto invalid=light; invalid.directionToLight={0,0,0};
    check(!Validate(invalid) && EvaluateDirect(invalid,surface,up,up)==Float3{},"zero direction rejected");
    invalid=light; invalid.color[0]=std::numeric_limits<float>::quiet_NaN();
    check(!Validate(invalid),"nonfinite radiance rejected");
    auto metal=surface; metal.metallic=1;
    check(Validate(metal) && EvaluateDirect(light,metal,up,up)[0]>0,"metal specular survives");
    auto bad=surface; bad.roughness=0;
    check(!Validate(bad),"invalid zero roughness rejected");
    ambient.ambientRadiance={1,2,3};
    check(EvaluateAmbient(ambient,surface)==Float3{0.8f,1.6f,2.4f},"ambient RGB behavior");
    check(EvaluateAmbient(ambient,metal)==Float3{},"no fake diffuse on metal");
    GpuDirectionalLightingV1 gpu{};
    light.directionToLight={0,2,0};
    check(PackDirectionalLightingV1(light,ambient,true,gpu),"pack valid lighting");
    check(gpu.directionToLight[0]==0 && gpu.directionToLight[1]==1 &&
          gpu.directionToLight[2]==0 && gpu.directionToLight[3]==0,
          "GPU ABI normalizes light direction and zeros reserved lane");
    check(gpu.colorAndLux[3]==light.illuminanceLux &&
          gpu.ambientRadiance[1]==2 && gpu.parameters[0]==1,
          "GPU ABI field mapping");
    check(alignof(GpuDirectionalLightingV1)==16 &&
          sizeof(GpuDirectionalLightingV1)==64,"GPU ABI alignment and size");
    auto saved=gpu;
    invalid=light;
    invalid.color[2]=std::numeric_limits<float>::infinity();
    check(!PackDirectionalLightingV1(invalid,ambient,false,gpu) &&
          gpu.directionToLight[1]==saved.directionToLight[1] &&
          gpu.parameters[0]==saved.parameters[0],
          "invalid pack is transactional");
    check(PackDirectionalLightingV1(light,ambient,false,gpu) &&
          gpu.parameters[0]==0 && gpu.parameters[1]==0,
          "disabled light and reserved lanes");
    GpuMaterialV1 gpuMaterial{};
    const auto eye=Float3{0,0,2};
    check(PackMaterialV1(surface,eye,gpuMaterial),"valid GGX material packing");
    check(gpuMaterial.colorAndMetallic[0]==surface.baseColor[0] &&
          gpuMaterial.colorAndMetallic[3]==surface.metallic &&
          gpuMaterial.roughnessAndView[0]==surface.roughness &&
          gpuMaterial.roughnessAndView[3]==1.0f,
          "material GPU layout and normalized view");
    auto previousMaterial=gpuMaterial;
    check(!PackMaterialV1(surface,Float3{},gpuMaterial) &&
          gpuMaterial.roughnessAndView[3]==previousMaterial.roughnessAndView[3],
          "zero view rejects material transactionally");
    check(!PackMaterialV1(bad,eye,gpuMaterial) &&
          gpuMaterial.colorAndMetallic[0]==previousMaterial.colorAndMetallic[0],
          "invalid roughness rejects material transactionally");
    auto nonFiniteView=eye;
    nonFiniteView[0]=std::numeric_limits<float>::infinity();
    check(!PackMaterialV1(surface,nonFiniteView,gpuMaterial),
          "nonfinite view direction rejected");
    check(sizeof(GpuMaterialV1)==32 && alignof(GpuMaterialV1)==16,
          "material GPU ABI size and alignment");

    // H1.0G: one backend-neutral scene sun source for direct lighting,
    // atmosphere, shadows and later sky-light capture.
    SunLightV1 sun{};
    SceneLightingV1 sceneLighting{};
    check(Validate(sun) && Validate(sceneLighting),
          "H1.0G scene sun/lighting defaults are valid");
    Float3 authoredDirection{9.0f,8.0f,7.0f};
    check(SunDirectionToLightFromAnglesV1(
              0.0f,0.0f,authoredDirection) &&
          std::abs(authoredDirection[0])<1.0e-6f &&
          std::abs(authoredDirection[1])<1.0e-6f &&
          std::abs(authoredDirection[2]-1.0f)<1.0e-6f,
          "H1.0G azimuth zero points sun toward +Z");
    check(SunDirectionToLightFromAnglesV1(
              1.57079632679f,0.0f,authoredDirection) &&
          std::abs(authoredDirection[0]-1.0f)<1.0e-6f &&
          std::abs(authoredDirection[1])<1.0e-6f &&
          std::abs(authoredDirection[2])<1.0e-6f,
          "H1.0G quarter-turn azimuth points sun toward +X");
    check(SunDirectionToLightFromAnglesV1(
              0.0f,1.57079632679f,authoredDirection) &&
          std::abs(authoredDirection[0])<1.0e-6f &&
          std::abs(authoredDirection[1]-1.0f)<1.0e-6f &&
          std::abs(authoredDirection[2])<1.0e-6f,
          "H1.0G zenith elevation points sun toward +Y");
    const auto directionBeforeInvalid=authoredDirection;
    check(!SunDirectionToLightFromAnglesV1(
              0.0f,2.0f,authoredDirection) &&
          authoredDirection==directionBeforeInvalid,
          "H1.0G invalid elevation is transactional");
    check(!SunDirectionToLightFromAnglesV1(
              std::numeric_limits<float>::quiet_NaN(),0.0f,
              authoredDirection) &&
          authoredDirection==directionBeforeInvalid,
          "H1.0G nonfinite sun angle is transactional");
    auto invalidSun=sun;
    invalidSun.angularDiameterRadians=0.0f;
    check(!Validate(invalidSun),
          "H1.0G rejects nonpositive sun angular diameter");

    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
