#pragma once
#include "scene.h"
#include "png_image.h"
#include <filesystem>
#include <fstream>
#include <numbers>
#include <sstream>

namespace black {
inline bool LoadProjectHorizonBakedSky(
    Scene& scene,const std::filesystem::path& dataRoot,std::string& error) {
    namespace fs=std::filesystem;
    const auto config=dataRoot/"project-horizon-cumulus.sky";
    std::error_code ec;
    const auto configSize=fs::file_size(config,ec);
    if(ec||configSize>4096){error="Missing or oversized Project Horizon .sky profile";return false;}
    std::ifstream in(config);
    std::string magic,key,name,extra;
    float azimuth=0.f;
    int enabled=0;
    horizon::BakedSkyLayerV1 sky;
    const auto field=[&](const char* expected,auto& out){
        return bool(in>>key>>out)&&key==expected;
    };
    if(!(in>>magic)||magic!="BLACK_BAKED_SKY_V1"||!field("enabled",enabled)||
       (enabled!=0&&enabled!=1)||!field("atlas",name)||
       !field("cloud_yaw_degrees",azimuth)||!field("wind_radians_per_second",sky.windRadiansPerSecond)||
       !field("cloud_contrast",sky.cloudContrast)||!field("shape_strength",sky.shapeStrength)||
       bool(in>>extra)){error="Invalid Project Horizon .sky profile";return false;}
    sky.enabled=enabled==1;
    sky.cloudYawRadians=azimuth*std::numbers::pi_v<float>/180.f;
    if(sky.enabled){
        const auto relative=fs::path(name);
        if(relative!=relative.filename()||relative.extension()!=".png"){error="Invalid baked sky asset name";return false;}
        const auto path=dataRoot/relative;
        const auto expected=fs::file_size(path,ec);
        if(ec||expected>16u*1024u*1024u||expected==0){error="Missing or oversized baked sky PNG";return false;}
        std::vector<std::uint8_t> png(static_cast<std::size_t>(expected));
        std::ifstream bytes(path,std::ios::binary);
        if(!bytes.read(reinterpret_cast<char*>(png.data()),png.size())){error="Incomplete baked sky PNG";return false;}
        DecodedImageRgba8V1 image;
        if(!DecodePngRgba8V1(png,image,error))return false;
        sky.atlas=std::make_shared<horizon::MaterialImageRgba8V1>(
            horizon::MaterialImageRgba8V1{image.width,image.height,horizon::ColorEncodingV1::Linear,std::move(image.rgba)});
    }
    if(!scene.SetBakedSkyLayerV1(std::move(sky))){error="Invalid baked sky settings or atlas dimensions";return false;}
    return true;
}
}
