#include "baked_sky_editor.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

int main() {
    using namespace black;
    using namespace black::editor;
    using R=SkyEditResult;
    unsigned failures=0;
    const auto check=[&](bool ok,const char* label){if(!ok){std::fprintf(stderr,"%s\n",label);++failures;}};
    Scene scene;
    BakedSkyEditHistoryV1 history(scene);
    auto initial=ReadBakedSkyControlsV1(scene);
    auto invalid=initial;
    invalid.enabled=true;
    const auto rev=scene.Revision();
    check(history.Apply(invalid)==R::invalid&&scene.Revision()==rev,"enabling without atlas is rejected");
    check(history.Apply(initial)==R::unchanged&&scene.Revision()==rev,"no-op preserves revision");
    check(history.Undo()==R::empty,"invalid and no-op edits are not recorded");

    auto atlas=std::make_shared<horizon::MaterialImageRgba8V1>();
    atlas->width=3072;atlas->height=4096;atlas->encoding=horizon::ColorEncodingV1::Linear;
    atlas->rgba.resize(std::size_t(atlas->width)*atlas->height*4);
    auto layer=scene.BakedSkyLayerV1();
    layer.atlas=atlas;
    check(scene.SetBakedSkyLayerV1(layer),"install valid atlas");
    auto tuned=initial;
    tuned.enabled=true;tuned.cloudYawRadians=.5f;tuned.windRadiansPerSecond=-.02f;
    tuned.cloudContrast=1.5f;tuned.shapeStrength=.75f;
    check(history.Apply(tuned)==R::external_change,"refresh stale draft without overwriting scene");
    check(history.Apply(tuned)==R::applied&&scene.BakedSkyLayerV1().atlas.get()==atlas.get(),"apply valid controls without replacing atlas");
    check(history.Undo()==R::applied&&ReadBakedSkyControlsV1(scene)==initial,"undo all controls");
    invalid=tuned;
    invalid.cloudContrast=std::numeric_limits<float>::quiet_NaN();
    const auto beforeInvalid=scene.Revision();
    check(history.Apply(invalid)==R::invalid&&scene.Revision()==beforeInvalid,"invalid edit changes neither scene nor revision");
    check(history.Redo()==R::applied&&ReadBakedSkyControlsV1(scene)==tuned,"invalid edit preserves redo");
    check(history.Undo()==R::applied,"undo before branch");
    auto branched=initial;
    branched.cloudContrast=.7f;
    check(history.Apply(branched)==R::applied&&history.Redo()==R::empty,"new edit clears redo");

    for(std::size_t i=1;i<=BakedSkyEditHistoryV1::capacity+2;++i){
        auto v=branched;v.cloudYawRadians=.01f*float(i);
        check(history.Apply(v)==R::applied,"fill bounded history");
    }
    for(std::size_t i=0;i<BakedSkyEditHistoryV1::capacity;++i)
        check(history.Undo()==R::applied,"undo retained edit");
    check(history.Undo()==R::empty&&ReadBakedSkyControlsV1(scene).cloudYawRadians==.02f,"oldest edits are evicted");
    check(history.Redo()==R::applied,"redo after eviction");
    layer=scene.BakedSkyLayerV1();layer.atlas.reset();
    check(scene.SetBakedSkyLayerV1(layer),"remove atlas outside inspector");
    const auto external=scene.Revision();
    check(history.Undo()==R::external_change&&scene.Revision()==external&&!scene.BakedSkyLayerV1().atlas,
          "undo never resurrects an externally removed atlas");
    check(history.Redo()==R::empty,"external change clears both directions");
    return failures?EXIT_FAILURE:EXIT_SUCCESS;
}
