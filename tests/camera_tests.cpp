#include "camera.h"
#include <cmath>
#include <cstdint>
#include <limits>
#include <cstdlib>
#include <iostream>

int main() {
    int failures = 0;
    auto check = [&](bool condition, const char* name) {
        if (!condition) { std::cerr << "FAIL: " << name << '\n'; ++failures; }
    };
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    black::Camera camera;
    auto forward = camera.Forward();
    check(near(forward.x, 0.0f) && near(forward.y, 0.0f) && near(forward.z, -1.0f), "default forward");
    camera.Move(0, 0, 1, 1.0f);
    check(near(camera.position.z, 1.0f), "forward movement");
    black::Camera split;
    for (int i = 0; i < 10; ++i) split.Move(0, 0, 1, 0.1f);
    check(near(split.position.z, camera.position.z), "time-step independent movement");
    black::Camera diagonal;
    diagonal.Move(1, 0, 1, 1.0f);
    const float dx = diagonal.position.x;
    const float dz = diagonal.position.z - 4.0f;
    check(near(std::sqrt(dx * dx + dz * dz), 3.0f), "diagonal speed normalized");
    camera.Look(1.5707963268f, 100.0f);
    check(camera.pitch < 1.5707963268f && camera.pitch > 1.5f, "pitch clamped");
    camera.Look(0.0f, -200.0f);
    check(camera.pitch > -1.5707963268f && camera.pitch < -1.5f, "negative pitch clamped");
    black::Camera raw;
    raw.LookRaw(10, 5, 0.01f);
    check(near(raw.yaw, 0.1f) && near(raw.pitch, -0.05f), "raw relative mouse deltas preserve sign and scale");
    black::Camera rawSplit;
    rawSplit.LookRaw(4, 2, 0.01f);
    rawSplit.LookRaw(6, 3, 0.01f);
    check(near(rawSplit.yaw, raw.yaw) && near(rawSplit.pitch, raw.pitch), "raw relative deltas accumulate");
    const auto previousYaw=raw.yaw,previousPitch=raw.pitch;
    for(float sensitivity:{0.f,-.01f,.1f,1e20f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
        raw.LookRaw(100,50,sensitivity);
        check(raw.yaw==previousYaw&&raw.pitch==previousPitch,"invalid sensitivity ignored");
    }
    raw.Look(std::numeric_limits<float>::infinity(),0);
    check(raw.yaw==previousYaw,"nonfinite direct look ignored");
    black::Camera huge;
    huge.LookRaw(std::numeric_limits<int>::max(),std::numeric_limits<int>::min(),.003f);
    check(std::isfinite(huge.yaw)&&std::abs(std::abs(huge.yaw)-3.14159265f)<1e-4f,
        "extreme raw count bounded without integer overflow");
    check(std::isfinite(huge.pitch)&&huge.pitch>1.5f&&huge.pitch<1.57f,"extreme pitch remains clamped");
    // A bad event must leave every component and the orientation unchanged,
    // and a later valid event must still work.
    black::Camera guarded;
    guarded.Look(0.25f,0.4f);
    const auto initial=guarded;
    const auto unchanged=[&] {
        return guarded.position.x==initial.position.x &&
            guarded.position.y==initial.position.y && guarded.position.z==initial.position.z &&
            guarded.yaw==initial.yaw && guarded.pitch==initial.pitch;
    };
    for(float invalid:{std::numeric_limits<float>::quiet_NaN(),
                      std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}) {
        guarded.Move(invalid,1,1,1); check(unchanged(),"invalid strafe rejected");
        guarded.Move(1,invalid,1,1); check(unchanged(),"invalid vertical rejected");
        guarded.Move(1,1,invalid,1); check(unchanged(),"invalid forward rejected");
        guarded.Move(1,1,1,invalid); check(unchanged(),"invalid seconds rejected");
        guarded.Look(invalid,1); check(unchanged(),"invalid yaw delta rejected");
        guarded.Look(1,invalid); check(unchanged(),"invalid pitch delta rejected");
    }
    guarded.Move(1,1,1,0); check(unchanged(),"zero seconds ignored");
    guarded.Move(1,1,1,-1); check(unchanged(),"negative seconds ignored");
    const float maxFloat=std::numeric_limits<float>::max();
    guarded.Move(1,1,1,maxFloat); check(unchanged(),"overflowing distance rejected");
    guarded.Move(0,0,1,1);
    check(guarded.IsValid()&&!unchanged(),"valid movement still works after invalid events");
    black::Camera largeMovement;
    largeMovement.Move(maxFloat,0,maxFloat,1);
    check(largeMovement.IsValid()&&near(largeMovement.position.x,std::sqrt(4.5f))&&
          near(largeMovement.position.z,4-std::sqrt(4.5f)),"large finite diagonal normalizes safely");
    black::Camera overflow;
    overflow.position={maxFloat,0,0};
    overflow.Move(1,1,0,maxFloat/4.0f);
    check(overflow.position.x==maxFloat&&overflow.position.y==0&&overflow.position.z==0,
          "position overflow rejects whole movement");
    const auto sentinel=black::math::Identity();
    for(float invalid:{std::numeric_limits<float>::quiet_NaN(),
                      std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}) {
        for(int component=0;component<5;++component) {
            black::Camera invalidPose;
            switch(component) {
                case 0: invalidPose.position.x=invalid; break;
                case 1: invalidPose.position.y=invalid; break;
                case 2: invalidPose.position.z=invalid; break;
                case 3: invalidPose.yaw=invalid; break;
                case 4: invalidPose.pitch=invalid; break;
            }
            auto output=sentinel;
            output.at(3,0)=42;
            const auto prior=output;
            check(!invalidPose.IsValid()&&!invalidPose.TryView(output)&&output.values==prior.values,
                  "checked view rejects nonfinite authored pose transactionally");
            check(invalidPose.View().values==sentinel.values,"legacy view fails closed");
            const auto direction=invalidPose.Forward();
            check(std::isfinite(direction.x)&&std::isfinite(direction.y)&&std::isfinite(direction.z),
                  "invalid authored fields never produce nonfinite forward");
            if(component>=3) {
                invalidPose.Move(1,1,1,1);
                check(invalidPose.position.x==0&&invalidPose.position.y==0&&invalidPose.position.z==4,
                      "invalid authored orientation cannot poison position");
                invalidPose.Look(0,0);
                check(invalidPose.IsValid(),"valid Look recovers authored invalid angles");
            }
        }
    }
    black::Camera turned;
    turned.Look(1.5707963268f, 0.0f);
    forward = turned.Forward();
    check(near(forward.x, 1.0f) && near(forward.z, 0.0f), "yaw rotates forward");
    black::Camera far;
    far.position={1073741824.0f,1073741824.0f,1073741824.0f};
    far.yaw=1.5707963268f;
    const auto farView=far.View();
    auto checkedView=black::math::Mat4{};
    check(far.IsValid()&&far.TryView(checkedView)&&checkedView.values==farView.values,
          "checked and compatibility views agree for valid pose");
    check(near(farView.at(0,2),-1.0f), "direction-based camera view preserves rotation at large world coordinates");
    const auto farEye=black::math::TransformPoint(far.position,farView);
    check(near(farEye.x,0)&&near(farEye.y,0)&&near(farEye.z,0), "large-coordinate eye maps to view origin");
    far.pitch=1.5707963268f; // explicit pole even if an external caller bypasses Look clamping
    const auto pole=far.View();
    bool rigid=true;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
        float dot=0;for(int k=0;k<3;++k)dot+=pole.at(k,i)*pole.at(k,j);
        rigid = rigid && near(dot,i==j?1.0f:0.0f);
    }
    check(rigid && near(pole.at(1,2),-1.0f), "direct pole view retains a valid camera basis");
    far.pitch=-1.5707963268f;
    const auto south=far.View();
    rigid=true;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j) {
        float dot=0;for(int k=0;k<3;++k)dot+=south.at(k,i)*south.at(k,j);
        rigid=rigid&&near(dot,i==j?1.0f:0.0f);
    }
    check(rigid&&near(south.at(1,2),1.0f),"direct negative pole view retains a valid camera basis");
    // Independent geometric oracle with bounded, reproducible camera poses.
    // Forward points must lie on negative view Z; the eye must be the origin,
    // and the rotated basis must remain orthonormal throughout the pitch range.
    std::uint32_t seed=0x9ca5e123u;
    auto uniform=[&]() {
        seed=1664525u*seed+1013904223u;
        return static_cast<float>(seed>>8u)/16777215.0f;
    };
    bool poses=true;
    for(unsigned i=0;i<512;++i) {
        black::Camera pose;
        pose.position={2000.f*uniform()-1000.f,2000.f*uniform()-1000.f,2000.f*uniform()-1000.f};
        pose.Look(6.2831853f*uniform()-3.14159265f,3.14159265f*uniform()-1.5707963f);
        const auto f=pose.Forward();
        const auto view=pose.View();
        const auto eye=black::math::TransformPoint(pose.position,view);
        const auto ahead=black::math::TransformPoint(
            {pose.position.x+f.x*13.f,pose.position.y+f.y*13.f,pose.position.z+f.z*13.f},view);
        auto closePose=[](float a,float b){return std::isfinite(a)&&std::abs(a-b)<0.001f;};
        poses=poses&&closePose(eye.x,0)&&closePose(eye.y,0)&&closePose(eye.z,0)&&
            closePose(ahead.x,0)&&closePose(ahead.y,0)&&closePose(ahead.z,-13.f)&&
            closePose(f.x*f.x+f.y*f.y+f.z*f.z,1);
        for(int a=0;a<3;++a)for(int b=0;b<3;++b) {
            float dot=0;for(int k=0;k<3;++k)dot+=view.at(k,a)*view.at(k,b);
            poses=poses&&closePose(dot,a==b?1.f:0.f);
        }
    }
    check(poses,"512 bounded camera poses map eye/forward correctly and retain an orthonormal view basis");
    if (failures) return EXIT_FAILURE;
    std::cout << "All camera checks passed\n";
    return EXIT_SUCCESS;
}
