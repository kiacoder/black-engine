import asyncio, json, os, sys, time, subprocess, socket, statistics, hashlib, base64, traceback, shutil
from pathlib import Path
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
ROOT=Path(__file__).parent.resolve()
blender_exe=os.environ.get("BLENDER_MCP_BENCH_EXE") or shutil.which("blender")
if not blender_exe: raise SystemExit("Set BLENDER_MCP_BENCH_EXE or add Blender to PATH.")
B=Path(blender_exe).expanduser().resolve()
if not B.is_file(): raise SystemExit("Blender executable not found: "+str(B))
PY=sys.executable
def sha(x):return hashlib.sha256(Path(x).read_bytes()).hexdigest()
def pct(a,p):return sorted(a)[min(len(a)-1,int((len(a)-1)*p+.999))]
def env_for(lane,port):
 out=ROOT/lane;out.mkdir(exist_ok=True)
 env={k:v for k,v in os.environ.items() if not any(t in k.upper() for t in ("API_KEY","TOKEN","SECRET","PASSWORD","CREDENTIAL","BLENDERMCP_","BLENDER_MCP_"))}
 for key,sub in (("BLENDER_USER_CONFIG","config"),("BLENDER_USER_SCRIPTS","scripts"),("BLENDER_USER_DATAFILES","datafiles"),("BLENDER_USER_EXTENSIONS","extensions")):
  dest=out/"profile"/sub;dest.mkdir(parents=True,exist_ok=True);env[key]=str(dest)
 env.update(MCP_BENCH_ROOT=str(ROOT),MCP_BENCH_LANE=lane,MCP_BENCH_OUTPUT=str(out),BLENDER_MCP_PORT=str(port),BLENDER_MCP_HOST="127.0.0.1",BLENDER_PORT=str(port),BLENDER_HOST="127.0.0.1",BLENDER_EXECUTABLE=str(B),DISABLE_TELEMETRY="1",BLENDERMCP_DISABLE_TELEMETRY="1",BLENDER_MCP_DISABLE_TELEMETRY="1",BLENDERMCP_TELEMETRY="false",DO_NOT_TRACK="1")
 return env
def tool_dump(x): return x.model_dump(mode="json",exclude_none=True)
def require_success(response,label):
 if response.isError:raise RuntimeError(f"{label}: {str(tool_dump(response))[:500]}")
 return response
async def run(lane,port):
 out=ROOT/lane;out.mkdir(exist_ok=True)
 if (out/"ready.txt").exists():(out/"ready.txt").unlink()
 env=env_for(lane,port)
 with socket.socket() as test:test.bind(("127.0.0.1",port))
 args=[str(B),"--factory-startup","--disable-autoexec","--python",str(ROOT/"setup.py")]
 report={"lane":lane,"blender_sha256":sha(B),"port":port}
 with (out/"blender.log").open("w",encoding="utf-8") as blog:
  proc=subprocess.Popen(args,env=env,cwd=out,stdout=blog,stderr=subprocess.STDOUT)
  try:
   start=time.perf_counter()
   for _ in range(150):
    if (out/"ready.txt").exists():break
    if proc.poll() is not None:raise RuntimeError(f"Blender process exit {proc.returncode}")
    await asyncio.sleep(.2)
   else:raise RuntimeError("Blender not ready")
   report["blender_ready_s"]=time.perf_counter()-start
   exe=Path(PY).parent/("blender-mcp.exe" if lane=="lab" else "mcp-for-blender.exe")
   params=StdioServerParameters(command=str(exe),args=[],env=env,cwd=str(out))
   with (out/"server.log").open("w",encoding="utf-8") as err:
    start=time.perf_counter()
    async with stdio_client(params,errlog=err) as (read,write):
     async with ClientSession(read,write) as session:
      handshake=await session.initialize();report["initialize_ms"]=(time.perf_counter()-start)*1e3
      start=time.perf_counter();listing=await session.list_tools();report["list_tools_ms"]=(time.perf_counter()-start)*1e3
      tools={t.name:t for t in listing.tools};report["tools"]=sorted(tools)
      (out/"tool-schema.json").write_text(json.dumps(tool_dump(listing),indent=2),encoding="utf-8")
      report["schema_bytes"]=len(json.dumps(tool_dump(listing),separators=(",",":")).encode())
      print(lane,"tools",len(tools),"handshake",report["initialize_ms"],flush=True)
      native="get_objects_summary" if lane=="lab" else "get_scene_info"
      generic="execute_blender_code"
      report["queries"]={}
      async def call(name,params=None):
       st=time.perf_counter();res=await session.call_tool(name,arguments=params or {});return res,(time.perf_counter()-st)*1000
      code="import bpy, json\nresult={'objects': sorted(o.name for o in bpy.context.scene.objects), 'cube_x': float(bpy.data.objects['Cube'].location.x)}\nprint(json.dumps(result))"
      for name,params in ((native,{}),(generic,{"code":code})):
       samples=[]
       for i in range(10):
        res,dt=await call(name,params);require_success(res,name)
        if i==0:
         (out/(name+"-response.json")).write_text(json.dumps(tool_dump(res),indent=2),encoding="utf-8")
         assert "Cube" in str(tool_dump(res)),name
        samples.append(dt)
       report["queries"][name]={"samples_ms":samples,"p50":statistics.median(samples),"p95":pct(samples,.95)}
      edit="import bpy, json\nbpy.data.objects['Cube'].location.z=5.0\nresult={'z':float(bpy.data.objects['Cube'].location.z)}\nprint(json.dumps(result))"
      res,dt=await call(generic,{"code":edit});require_success(res,"edit cube");report["edit_ms"]=dt
      res,dt=await call(generic,{"code":"import bpy, json\nassert abs(bpy.data.objects['Cube'].location.z-5)<1e-8\nresult={'verified_z':float(bpy.data.objects['Cube'].location.z)}\nprint(json.dumps(result))"});require_success(res,"read cube")
      report["edit_receipt"]=tool_dump(res)
      res,dt=await call(generic,{"code":"raise ValueError('BENCH_EXPECTED_ERROR')"});report["intentional_error"]=tool_dump(res)
      res,dt=await call(generic,{"code":"result={'recovered':True}\nprint('BENCH_RECOVERED')"});require_success(res,"recovery");report["recovery"]=tool_dump(res)
      if lane=="lab":
       res,dt=await call("get_python_api_docs",{"identifier":"bpy.types.Object"});report["api_docs"]={"ms":dt,"isError":res.isError,"response_bytes":len(json.dumps(tool_dump(res)))}
      fixture=(ROOT/"fixture.py").read_text(encoding="utf-8-sig")
      res,dt=await call(generic,{"code":fixture});require_success(res,"fixture");report["fixture_ms"]=dt
      for artifact in ("fixture.blend","fixture.glb","after.png"):assert (out/artifact).is_file() and (out/artifact).stat().st_size>100,artifact
      report["artifacts"]={x:{"bytes":(out/x).stat().st_size,"sha256":sha(out/x)} for x in ("fixture.blend","fixture.glb","after.png")}
      shot="get_screenshot_of_window_as_image" if lane=="lab" else "look"
      if shot in tools:
       try:
        res,dt=await call(shot,{} if lane=="lab" else {"mode":"camera","shading":"solid","max_size":768});report["screenshot"]={"ms":dt,"isError":res.isError}
        for c in res.content:
         if c.type=="image":
          (out/"mcp-screenshot.png").write_bytes(base64.b64decode(c.data));report["screenshot"]["bytes"]=(out/"mcp-screenshot.png").stat().st_size;break
       except Exception as e:report["screenshot"]={"error":str(e)}
      (out/"report-partial.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
  finally:
   if proc.poll() is None:proc.terminate()
   try:proc.wait(timeout=15)
   except subprocess.TimeoutExpired:proc.kill();proc.wait()
 st=time.perf_counter()
 val=subprocess.run([str(B),"--factory-startup","--disable-autoexec","-b",str(out/"fixture.blend"),"--python-exit-code","11","--python",str(ROOT/"verify.py")],env=env,cwd=out,capture_output=True,text=True,errors="replace",timeout=120)
 (out/"independent.log").write_text(val.stdout+val.stderr,encoding="utf-8")
 if val.returncode!=0:raise RuntimeError("Independent validator failed: "+val.stdout[-800:])
 line=next(x for x in val.stdout.splitlines() if x.startswith("INDEPENDENT_VERIFICATION="));report["independent"]=json.loads(line.split("=",1)[1]);report["independent_s"]=time.perf_counter()-st
 (out/"report.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
 print(lane,"PASS",report["queries"],"fixture",report["fixture_ms"],"screenshot",report.get("screenshot"),flush=True)
 return report
async def main():
 results={}
 for lane,port in (("community",19877),("lab",19876)):
  try:results[lane]=await asyncio.wait_for(run(lane,port),timeout=240)
  except Exception as e:results[lane]={"error":str(e),"traceback":traceback.format_exc()};print(lane,"FAIL",traceback.format_exc(),flush=True)
 (ROOT/"results.json").write_text(json.dumps(results,indent=2),encoding="utf-8")
 if any("error" in r for r in results.values()):sys.exit(1)
asyncio.run(main())
