#include "black_horizon_baked_sky.h"
#include <cassert>
#include <cstdlib>
#include <limits>
int main() {
    using namespace black::horizon;
    unsigned bad=0;
    const auto check=[&](bool ok){if(!ok)++bad;};
    BakedSkyLayerV1 sky;
    check(ValidateBakedSkyLayerV1(sky));
    sky.enabled=true;
    check(!ValidateBakedSkyLayerV1(sky));
    auto img=std::make_shared<MaterialImageRgba8V1>();
    img->width=3072;img->height=4096;img->encoding=ColorEncodingV1::Linear;
    img->rgba.resize(std::size_t(img->width)*img->height*4);
    sky.atlas=img;
    check(ValidateBakedSkyLayerV1(sky));
    const auto start=PackBakedSkyViewV1(sky,0.f,2.f);
    check(start[0]==1.f&&start[1]==0.f&&start[2]==0.f&&start[3]==1.f&&start[4]==1.f&&start[5]==2.f);
    auto drift=PackBakedSkyViewV1(sky,60.f,1.f);
    check(drift[1]>.09f && drift[1]<.10f&&drift[2]>1.53f&&drift[2]<1.54f);
    sky.windRadiansPerSecond=0;sky.shapeStrength=0;sky.cloudContrast=0;
    check(ValidateBakedSkyLayerV1(sky));
    check(PackBakedSkyViewV1(sky,60.f,1.f)[2]==0.f);
    sky.cloudContrast=std::numeric_limits<float>::quiet_NaN();
    check(!ValidateBakedSkyLayerV1(sky));
    return bad?EXIT_FAILURE:EXIT_SUCCESS;
}
