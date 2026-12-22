"""Real CLI compatibility qualification across an LTS and a stable Blender host.

The caller supplies separately verified host and native executable paths.
This test deliberately creates real source files and runs the public CLI
rather than testing a mocked version registry. No downloads or auto-install.
"""
import argparse, hashlib, json, subprocess, sys, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tests"))
from blender_bridge_integration import check_evaluated_cooked

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("lts","stable","cook","player","report"):
        p.add_argument("--"+name,required=True,type=Path)
    p.add_argument("--backward",action="store_true",help="Require explicit LTS source on newer stable host support")
    a=p.parse_args()
    for name in ("lts","stable","cook","player"):
        setattr(a,name,getattr(a,name).resolve(strict=True))
    a.report=a.report.resolve()
    if a.report.exists(): raise FileExistsError(a.report)
    results=[]
    with tempfile.TemporaryDirectory(prefix="black-blend-host-matrix-") as temp:
        t=Path(temp)
        hosts={"lts":a.lts,"stable":a.stable}
        cases={"panels":"static","pbr":"static","pbr-compressed":"static",
               "evaluated":"static","sleeve":"animated","multiskin":"animated",
               "mixed":"animated","multirig":"animated"}
        sources={}
        for name,host in hosts.items():
            dest=t/name;dest.mkdir(); sources[name]=dest
            args=[str(host),"--background","--factory-startup","--disable-autoexec","--python-exit-code","17"]
            for script in ("generate_fixtures.py","generate_multirig.py"):
                subprocess.run(args+["--python",str(ROOT/"tests/assets/interchange_blend_bridge"/script),"--",str(dest)],
                               capture_output=True,check=True,timeout=90)
        outputs=t/"outputs";outputs.mkdir()
        accepted={}
        def run(source_host,target_host,case,should_pass):
            src=sources[source_host]/(case+".blend")
            out=outputs/(source_host+"-"+target_host+"-"+case+".bchar")
            initial=sha(src)
            command=[sys.executable,str(ROOT/"tools/blender_asset_bridge.py"),
                     "--source",str(src),"--project-root",str(src.parent),"--output",str(out),
                     "--blender",str(hosts[target_host]),"--cook",str(a.cook),
                     "--player",str(a.player),"--mode",cases[case],"--trusted-local-project"]
            if case=="pbr-compressed":command.append("--allow-compressed")
            proc=subprocess.run(command,capture_output=True,text=True,timeout=180)
            data=json.loads(proc.stdout)
            assert sha(src)==initial,"Source mutated"
            label=f"{source_host}->{target_host}:{case}"
            if should_pass:
                assert proc.returncode==0 and data["status"]=="ok" and data["runtime_verified"],(label,data)
                assert out.is_file() and sha(out)==data["cooked_sha256"]
                if case=="evaluated":check_evaluated_cooked(out,src.parent/"evaluated_reference.json")
                entry={"case":label,"source_sha256":initial,"decoded_source_sha256":data["decoded_source_sha256"],
                       "glb_sha256":data["glb_sha256"],"cooked_sha256":data["cooked_sha256"],
                       "blender":data["blender"],"runtime_verified":True}
                accepted[(source_host,target_host,case)]=entry
            else:
                assert proc.returncode==2 and data["status"]=="error" and not out.exists(),(label,data)
                assert data["code"]=="PROCESS_FAILED" and "Unqualified source/host pair" in data["message"],(label,data)
                entry={"case":label,"expected_refusal":"Unqualified source/host pair","exit":proc.returncode}
            results.append(entry)
            print("PASS",label,flush=True)
        for host in hosts:
            for case in cases:run(host,host,case,True)
        for case in cases:
            run("lts","stable",case,a.backward)
            run("stable","lts",case,False)
        if a.backward:
            for case in cases:
                old=accepted[("lts","lts",case)]
                new=accepted[("lts","stable",case)]
                assert old["cooked_sha256"]==new["cooked_sha256"],(case,"Cross-host cooked bytes differ")
        for source_host in hosts:
            for file in sources[source_host].glob("*.blend"):file.unlink()
        for asset in outputs.glob("*.bchar"):
            subprocess.run([str(a.player),str(asset)],capture_output=True,check=True,timeout=60)
        print("PASS all accepted assets after removing all temporary Blend sources")
    a.report.parent.mkdir(parents=True,exist_ok=True)
    a.report.write_text(json.dumps({"cases":results,"accepted":sum("runtime_verified" in x for x in results),
                                    "refused":sum("expected_refusal" in x for x in results),
                                    "backward":a.backward},indent=2,sort_keys=True)+"\n",encoding="utf-8")
    print(f"PASS {len(results)} actual source/host CLI combinations")
if __name__=="__main__":main()
