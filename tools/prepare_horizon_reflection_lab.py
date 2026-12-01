"""Create a diagnostic polished-floor scene without changing geometry."""
from upgrade_horizon_furniture import ROOT,load,save
def main():
    source="architecture/v54_contact_refresh/floor.glb"
    asset=ROOT/"architecture/v60_reflection_lab"
    scene=ROOT/"scenes/v60_reflection_lab"
    if asset.exists() or scene.exists():raise FileExistsError("reflection lab already exists")
    j,b=load(ROOT/source)
    assert len(j["materials"])==1
    m=j["materials"][0]["pbrMetallicRoughness"]
    assert m["roughnessFactor"]==1
    m["roughnessFactor"]=0.18
    asset.mkdir(parents=True);scene.mkdir(parents=True)
    save(asset/"floor.glb",j,b)
    manifest=(ROOT/"scenes/v59_cable_quality/scene.txt").read_text()
    assert manifest.count(source)==1
    (scene/"scene.txt").write_text(manifest.replace(source,"architecture/v60_reflection_lab/floor.glb"))
    print("Diagnostic polished floor: roughness factor 1 -> .18; original geometry and other materials retained.")
if __name__=="__main__":main()
