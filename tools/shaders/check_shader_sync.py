"""Offline shader source/artifact lock and a bounded read-only compiler suite."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import struct
import subprocess
import sys
import tempfile
import time

from spirv_artifacts import module_header_name

ROOT=Path(__file__).resolve().parents[2]
SHADERS=ROOT/"engine"/"shaders"
MANIFEST=Path(__file__).with_name("shader_sync_manifest.json")
TEXT_SUFFIXES={".h",".hpp",".frag",".vert",".comp",".hlsl",".glsl",".py",".ps1",".cmake",".json"}
TRACE_PREFIX="BLACK_SHADER_SYNC_TRACE "

def rel(path: Path) -> str:
    return path.resolve().relative_to(ROOT).as_posix()

def tracked_files() -> list[str]:
    result=subprocess.check_output(["git","ls-files","-z","engine/shaders","tools/compile_*.py",
       "tools/shaders/*.py","tools/shaders/*.ps1","tools/horizon/compile_baked_sky.py",
       "tests/skin_gpu_compile.py","tests/skin_scene_gpu_compile.py",
       "cmake/MaterializeBlackSpirvHeaders.cmake"],cwd=ROOT)
    files=[f for f in result.decode("utf-8").split("\0") if f and not f.endswith("/.gitignore")]
    files.append(rel(Path(__file__)))
    return sorted(set(files))

def digest(path: Path) -> str:
    data=path.read_bytes()
    if path.suffix.lower() in TEXT_SUFFIXES:
        data=data.replace(b"\r\n",b"\n").replace(b"\r",b"\n")
    return hashlib.sha256(data).hexdigest()

def fingerprints() -> dict[str,str]:
    return {f:digest(ROOT/f) for f in tracked_files()}

def compiler_tools():
    sys.path.insert(0,str(ROOT/"tools"))
    from compile_preview_shader import find_tool
    return str(find_tool("glslc")),str(find_tool("spirv-val"))

def generator_specs(glslc="glslc",spirv_val="spirv-val"):
    result={}
    for name in tracked_files():
        path=ROOT/name
        if path.parent!=ROOT/"tools" or not path.name.startswith("compile_") or path.suffix!=".py":
            continue
        if path.name=="compile_d3d12_builtin_bytecode.py":
            result[name]={"args":["--check-archive"],"scope":"archive_integrity_only"}
        elif path.name=="compile_stayborough_sky.py":
            result[name]={"args":[glslc,"--check"],"scope":"compiler"}
        else:
            result[name]={"args":["--check"],"scope":"compiler"}
    for path in ("tests/skin_gpu_compile.py","tests/skin_scene_gpu_compile.py"):
        result[path]={"args":["--check","--glslc",glslc,"--spirv-val",spirv_val],"scope":"compiler"}
    result["tools/horizon/compile_baked_sky.py"]={"args":[glslc,"--check"],"scope":"compiler"}
    result["tools/shaders/verify_black_horizon_pbr_spirv.py"]={"args":["--compile-check","--glslc",glslc,"--spirv-val",spirv_val],"scope":"compiler"}
    return result

def trace_one(name,args):
    """Run only a registered read-only check in an isolated child process."""
    specs=generator_specs(*compiler_tools())
    if name not in specs or args!=specs[name]["args"]:
        raise ValueError("unregistered or non-read-only shader check")
    sys.path.insert(0,str(ROOT/"tools"))
    sys.path.insert(0,str(ROOT/"tools"/"shaders"))
    import shaders.spirv_artifacts as artifacts
    sys.modules["spirv_artifacts"]=artifacts
    checked=set()
    original=artifacts.output_matches
    def instrument(path,candidate):
        matches=original(path,candidate)
        if matches:
            module=artifacts.canonical_module(path)
            checked.add(rel(module if module is not None else path))
        return matches
    artifacts.output_matches=instrument
    reads=set()
    def audit(event,values):
        if event!="open" or not values or not isinstance(values[0],(str,bytes)):
            return
        try:
            path=Path(values[0]).resolve()
            if path.is_relative_to(SHADERS) and path.is_file():
                reads.add(rel(path))
        except (OSError,ValueError,TypeError):
            return
    sys.addaudithook(audit)
    sys.argv=[str(ROOT/name),*args]
    code=0
    try:
        runpy.run_path(str(ROOT/name),run_name="__main__")
    except SystemExit as exc:
        code=exc.code if isinstance(exc.code,int) else (0 if exc.code is None else 1)
        if exc.code is not None and not isinstance(exc.code,int):
            print(str(exc.code),file=sys.stderr)
    finally:
        print(TRACE_PREFIX+json.dumps({"reads":sorted(reads),"checked":sorted(checked)}))
    return code

def compiler_run(timeout,record):
    glslc,validator=compiler_tools()
    compiler=subprocess.check_output([glslc,"--version"],text=True).strip()
    validator_version=subprocess.check_output([validator,"--version"],text=True).strip()
    if compiler!=record["compiler"] or validator_version!=record["validator"]:
        raise ValueError("Shader compiler/validator differs from recorded toolchain")
    results={}
    for name,spec in generator_specs(glslc,validator).items():
        started=time.monotonic()
        proc=subprocess.run([sys.executable,str(Path(__file__)),"--trace-one",name,*spec["args"]],
           cwd=ROOT,capture_output=True,text=True,timeout=timeout)
        trace=None
        lines=(proc.stdout+"\n"+proc.stderr).splitlines()
        for line in lines:
            if line.startswith(TRACE_PREFIX):
                trace=json.loads(line[len(TRACE_PREFIX):])
        if proc.returncode!=0 or not trace:
            raise ValueError("Shader check failed: "+name+" | "+" | ".join(x for x in lines if x and not x.startswith(TRACE_PREFIX))[-600:])
        results[name]={"scope":spec["scope"],"result":"pass","reads":trace["reads"],"checked":trace["checked"]}
        print(f'{name}: pass ({time.monotonic()-started:.2f}s)',flush=True)
    return results

def module_inventory(files,generators):
    modules={}
    for path in sorted(SHADERS.glob("*.spv")):
        name=rel(path)
        if path.name=="black_horizon_lit.spv":
            source="engine/shaders/black_horizon_lit.frag"
        elif path.name=="black_fp32_replay_probe_producer_comp.spv":
            source="engine/shaders/black_fp32_replay_probe.comp"
        else:
            stem,stage=path.stem.rsplit("_",1)
            source=f"engine/shaders/{stem}.{stage}"
        if source not in files or name not in files:
            raise ValueError("Missing canonical shader source or tracked binary: "+name)
        checks=sorted(g for g,r in generators.items()
                      if r["scope"]=="compiler" and r["result"]=="pass" and name in r["checked"])
        modules[name]={"source":source,"sourceSha256":files[source],"binarySha256":files[name],
                       "header":module_header_name(path),"compilerVerifiedBy":checks}
    return modules

def source_fnv64(text: str) -> str:
    value=14695981039346656037
    for byte in text.replace("\r\n","\n").replace("\r","\n").rstrip("\n").encode("utf-8"):
        value=((value^byte)*1099511628211)&((1<<64)-1)
    return f"{value:016x}"

def source_receipts():
    result={}
    embedded={
        "black_mesh_hierarchy_cull_vulkan_hlsl_spv.h":"kHierarchyCullVulkanHlsl",
        "black_mesh_leaf_cull_vulkan_hlsl_spv.h":"kLeafCullVulkanHlsl",
    }
    for header in sorted((SHADERS/"generated").glob("black_mesh*.h")):
        stamp=re.search(r"BLACK_SHADER_SOURCE_FNV1A64: ([0-9a-f]{16})",header.read_text(encoding="utf-8"))
        if stamp is None:
            continue
        if header.name in embedded:
            source=SHADERS/"black_mesh_topdown_sources.h"
            symbol=embedded[header.name]
            match=re.search(r'inline constexpr char '+symbol+r'\[\] = R"\((.*?)\)";',
                            source.read_text(encoding="utf-8"),re.S)
            if not match:
                raise ValueError("Missing canonical embedded source: "+symbol)
            text=match.group(1)
        elif header.name.endswith("_comp.h"):
            source=SHADERS/(header.stem[:-5]+".comp")
            symbol=None
            text=source.read_text(encoding="utf-8")
        else:
            raise ValueError("Unmapped provenance receipt: "+header.name)
        actual=source_fnv64(text)
        if actual!=stamp.group(1):
            raise ValueError("Stale shader source receipt: "+header.name)
        result[rel(header)]={"source":rel(source),"symbol":symbol,"fnv64":actual}
    return result

def d3d12_archive_inventory():
    sys.path.insert(0,str(ROOT/"tools"))
    import compile_d3d12_builtin_bytecode as dxbc
    prior=set(dxbc.previous_bytecode())
    current=set(dxbc.sources())
    return {"scope":"archive_integrity_only; exact source match gates the existing runtime compiler fallback",
            "publishedEntries":len(prior),"currentEntries":len(current),"exactMatches":len(prior&current),
            "currentWithoutExactArchiveEntry":sorted(n for n,_,_,_ in current-prior),
            "fallbackSourceSha256":{n:hashlib.sha256(json.dumps([src,entry,target],ensure_ascii=False).encode("utf-8")).hexdigest()
                                    for n,src,entry,target in sorted(current-prior)},
            "supersededArchiveEntries":sorted(n for n,_,_,_ in prior-current)}

def direct_specs(modules):
    result={name:{"source":module["source"],"kind":"standalone_binary"}
            for name,module in modules.items() if not module["compilerVerifiedBy"]}
    for path in tracked_files():
        header=ROOT/path
        if header.parent!=SHADERS/"generated" or not header.name.endswith(("_frag.h","_vert.h","_comp.h")):
            continue
        stem,stage=header.stem.rsplit("_",1)
        source=SHADERS/(stem+"."+stage)
        if source.is_file():
            result[rel(header)]={"source":rel(source),"kind":"source_only_word_array"}
    return result

def decode_retained_header(path: Path) -> bytes:
    text=path.read_text(encoding="utf-8")
    words=[int(word,16) for word in re.findall(r"0x([0-9a-fA-F]{8})",text)]
    if not words or words[0]!=0x07230203:
        raise ValueError("Invalid retained SPIR-V array: "+rel(path))
    return struct.pack("<"+str(len(words))+"I",*words)

def direct_run(modules,timeout):
    glslc,validator=compiler_tools()
    receipts=source_receipts()
    results={}
    with tempfile.TemporaryDirectory(prefix="black-shader-sync-") as temp:
        candidate=Path(temp)/"candidate.spv"
        original=Path(temp)/"original.spv"
        for name,spec in direct_specs(modules).items():
            data=(ROOT/name).read_bytes() if spec["kind"]=="standalone_binary" else decode_retained_header(ROOT/name)
            original.write_bytes(data)
            subprocess.run([validator,"--target-env","vulkan1.0",str(original)],check=True,capture_output=True,timeout=timeout)
            source=ROOT/spec["source"]
            flags=["--target-env=vulkan1.0","-fshader-stage="+source.suffix[1:]]
            subprocess.run([glslc,*flags,str(source),"-o",str(candidate)],check=True,capture_output=True,timeout=timeout)
            subprocess.run([validator,"--target-env","vulkan1.0",str(candidate)],check=True,capture_output=True,timeout=timeout)
            exact=candidate.read_bytes()==data
            if exact:
                status="compiler_exact"
            elif name in receipts and spec["kind"]=="source_only_word_array":
                status="source_receipt_only_compiler_differs"
            else:
                raise ValueError("Fresh standalone shader compilation differs: "+name)
            results[name]={**spec,"result":status,"flags":flags,
                           "binarySha256":hashlib.sha256(data).hexdigest()}
            print(f"{name}: {status}",flush=True)
        for name,receipt in receipts.items():
            if name in results:
                continue
            data=decode_retained_header(ROOT/name)
            original.write_bytes(data)
            subprocess.run([validator,"--target-env","vulkan1.0",str(original)],check=True,capture_output=True,timeout=timeout)
            results[name]={"source":receipt["source"],"kind":"embedded_hlsl_word_array",
                           "result":"source_receipt_only_no_dxc_compilation",
                           "binarySha256":hashlib.sha256(data).hexdigest()}
    return results

def compare_fingerprints(recorded,live):
    details=[]
    for title,paths in (("missing",set(recorded)-set(live)),("new",set(live)-set(recorded)),
                        ("changed",{f for f in live.keys()&recorded.keys() if live[f]!=recorded[f]})):
        details.extend(f"{title}: {p}" for p in sorted(paths))
    if details:
        raise ValueError("Shader inventory drift; requalify and review manifest:\n"+"\n".join(details))

def compare_record(record):
    live=fingerprints()
    compare_fingerprints(record["files"],live)
    modules=module_inventory(live,record["generators"])
    if modules!=record["modules"]:
        raise ValueError("Shader module mapping/identity inventory drift")
    if set(generator_specs())!=set(record["generators"]) or any(r["result"]!="pass" for r in record["generators"].values()):
        raise ValueError("Registered shader generator inventory drift or failed check")
    receipts=source_receipts()
    if receipts!=record["sourceReceipts"]:
        raise ValueError("Generated source provenance receipt inventory drift")
    if d3d12_archive_inventory()!=record["d3d12Archive"]:
        raise ValueError("D3D12 archive exact-source coverage drift")
    direct=record["directChecks"]
    specs=direct_specs(modules)
    if set(direct)!=set(specs)|set(receipts):
        raise ValueError("Direct shader check inventory drift")
    for name,result in direct.items():
        spec=specs.get(name)
        if spec and any(result[k]!=v for k,v in spec.items()):
            raise ValueError("Direct shader check source mapping drift: "+name)
        data=(ROOT/name).read_bytes() if result["kind"]=="standalone_binary" else decode_retained_header(ROOT/name)
        if hashlib.sha256(data).hexdigest()!=result["binarySha256"]:
            raise ValueError("Direct shader check binary drift: "+name)
    qualified=sum(bool(m["compilerVerifiedBy"]) or direct.get(n,{}).get("result")=="compiler_exact"
                  for n,m in modules.items())
    if qualified!=len(modules):
        raise ValueError("Canonical SPIR-V compiler coverage incomplete")
    return len(live),len(modules),qualified

def reviewed_coverage(results,direct):
    covered={rel(Path(__file__))}
    for name,result in results.items():
        if result["scope"]=="compiler":
            covered.add(name)
            covered.update(result["reads"])
            covered.update(result["checked"])
    for name,result in direct.items():
        if result["result"]=="compiler_exact":
            covered.update((name,result["source"]))
    for name,result in direct.items():
        if result["result"]!="compiler_exact":
            covered.discard(name)
            covered.discard(result["source"])
    return covered

def validate_refresh_scope(record,results,direct,d3d12):
    previous=record["d3d12Archive"]["fallbackSourceSha256"]
    if any(previous.get(name)!=digest for name,digest in d3d12["fallbackSourceSha256"].items()):
        raise ValueError("New or changed D3D12 offline source fallback requires separate qualification")
    for name,old in record["generators"].items():
        new=results.get(name,{})
        if (new.get("scope")!=old["scope"] or
            not set(old["checked"])<=set(new.get("checked",[])) or
            not set(old["reads"])<=set(new.get("reads",[]))):
            raise ValueError("Existing shader compiler coverage was lost: "+name)
    for name,old in record["directChecks"].items():
        if old["result"]=="compiler_exact" and direct.get(name,{}).get("result")!="compiler_exact":
            raise ValueError("Existing direct compiler qualification was lost: "+name)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compile-check",action="store_true")
    parser.add_argument("--verify-and-refresh",action="store_true",
                        help="rerun exact compiler checks before refreshing reviewed covered changes")
    parser.add_argument("--timeout",type=int,default=20,help="per-generator test timeout seconds")
    parser.add_argument("--trace-one",nargs=argparse.REMAINDER,help=argparse.SUPPRESS)
    args=parser.parse_args()
    if args.trace_one:
        return trace_one(args.trace_one[0],args.trace_one[1:])
    record=json.loads(MANIFEST.read_text(encoding="utf-8"))
    if args.verify_and_refresh:
        results=compiler_run(args.timeout,record)
        files=fingerprints()
        modules=module_inventory(files,results)
        direct=direct_run(modules,args.timeout)
        receipts=source_receipts()
        d3d12=d3d12_archive_inventory()
        validate_refresh_scope(record,results,direct,d3d12)
        covered=reviewed_coverage(results,direct)
        changes={name for name in files.keys()|record["files"].keys()
                 if files.get(name)!=record["files"].get(name)}
        if changes-covered:
            raise ValueError("Unqualified shader inputs changed; separate review required: "+
                             ", ".join(sorted(changes-covered)))
        record.update(files=files,generators=results,modules=modules,directChecks=direct,
                      sourceReceipts=receipts,d3d12Archive=d3d12)
        compare_record(record)
        tmp=MANIFEST.with_suffix(".tmp")
        tmp.write_text(json.dumps(record,indent=2,sort_keys=True)+"\n",encoding="utf-8",newline="\n")
        tmp.replace(MANIFEST)
        print("Reviewed exact-compiler-covered shader inventory refreshed.")
    files,count,qualified=compare_record(record)
    print(f"Shader inventory exact: {files} files, {count} SPIR-V modules, {qualified} exact compiler-qualified")
    if args.compile_check:
        results=compiler_run(args.timeout,record)
        if results!=record["generators"]:
            raise ValueError("Shader compiler checked-output/source coverage changed")
        if direct_run(record["modules"],args.timeout)!=record["directChecks"]:
            raise ValueError("Direct shader compilation/provenance result changed")
    return 0

if __name__=="__main__":
    try:
        raise SystemExit(main())
    except (OSError,ValueError,subprocess.CalledProcessError,subprocess.TimeoutExpired,KeyError) as error:
        print(f"Shader sync failed: {error}",file=sys.stderr)
        raise SystemExit(1)
