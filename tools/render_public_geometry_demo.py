"""Original dependency-free WebGL terrain/LOD learning exhibit for public Pages.

This small illustration is not a Black Engine renderer, performance benchmark,
or actual rendering algorithm implementation. The mesh is generated locally by
the browser. No external scripts, tracking, cookies, or service calls.
"""
from __future__ import annotations

from pathlib import Path
from html.parser import HTMLParser
import tempfile

from render_public_seo import seo_head

STYLE = r"""
:root{color-scheme:dark;--text:#e9f1fb;--muted:#a6bad1;--cyan:#78e5ee;--bg:#08111a;--panel:#101d2b;--border:#31465a}
*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at 30% 0%,#142b3a 0,#08111a 55%);color:var(--text);font:16px/1.6 system-ui,Segoe UI,sans-serif}
a{color:var(--cyan)}a:hover{color:white}button,select{font:inherit;color:var(--text);background:#192c3d;border:1px solid #52687b;border-radius:8px;padding:.55rem .8rem;cursor:pointer}
button:hover,select:hover{border-color:var(--cyan)}button[aria-pressed=true]{background:#20565f;border-color:#76dfea;color:#fff}
button:focus-visible,select:focus-visible,a:focus-visible,canvas:focus-visible{outline:3px solid #9deffd;outline-offset:3px}
nav{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap;padding:16px max(5vw,20px);border-bottom:1px solid var(--border);background:#08111adb}
nav a{text-decoration:none}nav strong{font-size:1.04rem;letter-spacing:.04em}nav .links{display:flex;gap:18px;flex-wrap:wrap}
main{width:min(1200px,92vw);margin:auto;padding:35px 0 48px}.eyebrow{font-size:.77rem;letter-spacing:.2em;text-transform:uppercase;color:var(--cyan);font-weight:700}
h1{font-size:clamp(2rem,4vw,3.8rem);line-height:1.06;margin:8px 0 12px;letter-spacing:-.04em}h2{font-size:1.3rem;line-height:1.2}.intro{max-width:780px;color:var(--muted);margin:0 0 23px}
.exhibit{border:1px solid var(--border);border-radius:16px;background:var(--panel);overflow:hidden;box-shadow:0 24px 60px #0005}
.scene{position:relative;background:radial-gradient(ellipse at 50% 30%,#234051,#0a151f);min-height:320px;aspect-ratio:16/9}
canvas{display:block;width:100%;height:100%;min-height:320px;touch-action:none;cursor:grab}canvas:active{cursor:grabbing}
.overlay{position:absolute;inset:14px auto auto 14px;max-width:calc(100% - 28px);pointer-events:none;background:#07121cda;border:1px solid #405669;padding:10px 12px;border-radius:10px;font-size:.8rem;color:var(--muted)}.overlay strong{color:var(--text);display:block;font-size:1.07rem}.overlay span{color:var(--cyan)}
.controls{display:grid;grid-template-columns:1fr 1fr;gap:20px;padding:20px}.set{display:flex;gap:9px;flex-wrap:wrap;align-items:center;border:0;margin:0;padding:0;min-width:0}.set legend{color:var(--muted);font-size:.78rem;text-transform:uppercase;letter-spacing:.1em;margin-bottom:8px}
.status{margin:0;padding:0 20px 20px;color:var(--muted);font-size:.9rem}.help{font-size:.9rem;color:var(--muted);margin:10px 0}
.grid{display:grid;grid-template-columns:repeat(3,1fr);gap:14px;margin-top:24px}.card{background:#101d2acc;border:1px solid var(--border);border-radius:12px;padding:18px}.card p{color:var(--muted);margin-bottom:0}.card h2{margin-top:0}.kicker{color:var(--cyan);font-weight:700;font-size:.84rem;text-transform:uppercase;letter-spacing:.09em}
.fallback{display:none;padding:26px;max-width:760px;margin:auto;color:var(--muted)}.fallback svg{width:100%;height:auto}.fallback h2{color:var(--text)}
.scene.unavailable canvas,.scene.unavailable .overlay{display:none}.scene.unavailable .fallback{display:block}.scene.unavailable{aspect-ratio:auto}
footer{padding:24px 4vw;text-align:center;border-top:1px solid var(--border);color:var(--muted)}
@media(max-width:720px){.controls,.grid{grid-template-columns:1fr}.scene{aspect-ratio:4/5}.overlay{font-size:.72rem}.controls{gap:16px;padding:14px}.status{padding:0 14px 14px}nav{gap:7px}.intro{font-size:.95rem}}
@media(prefers-reduced-motion:reduce){*{scroll-behavior:auto!important;animation:none!important;transition:none!important}}
"""

BODY = r"""
<nav aria-label="Site navigation"><a href="./"><strong>BLACK ENGINE</strong></a><div class="links"><a href="./#features">Engine</a><a href="editor.html">Native editor</a><a href="ci.html">CI status</a><a href="https://github.com/kiacoder/black-engine">Source</a></div></nav>
<main>
<p class="eyebrow">Interactive geometry laboratory / Browser illustration</p>
<h1>Explore geometry clusters and level of detail</h1>
<p class="intro">Orbit a small, original procedural landscape. Highlight its clusters, inspect the triangles, or reduce tessellation with level of detail (LOD). This exhibit uses WebGL in your browser and illustrates geometry concepts. It is not the Black Engine renderer, an engine benchmark, or a representation of measured Black-Mesh performance.</p>
<section class="exhibit" aria-label="Interactive terrain">
<div class="scene" id="scene">
<canvas id="terrain" tabindex="0" aria-label="Interactive procedural terrain, use arrow keys to orbit and plus or minus to zoom" aria-describedby="canvas-help">Interactive 3D terrain requires WebGL. Use the explanation below instead.</canvas>
<div class="overlay" id="overlay" aria-hidden="true"><strong id="view-title">Cluster view</strong><span id="counts">Preparing terrain</span><br>Independent browser geometry</div>
<div class="fallback" id="fallback" role="status"><h2>Static geometry illustration</h2><p id="fallback-reason">WebGL is unavailable. The triangle diagram illustrates adjacent clusters with different levels of detail.</p>
<svg viewBox="0 0 400 180" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="Two triangular-grid clusters, the left contains many small triangles and the right fewer large triangles">
<path fill="#17465b" stroke="#90d5db" stroke-width="2" d="M25 120L110 28L215 70L130 162Z"/>
<path fill="#5b5033" stroke="#d4c588" stroke-width="2" d="M215 70L303 21L380 96L290 146L130 162Z"/>
<path fill="none" stroke="#90d5db" stroke-width="1" d="M47 97L151 139M69 74L173 116M90 51L194 93M51 130L137 38M76 141L162 48M103 151L188 59M47 97L91 120L69 74L114 97L90 51L135 75M91 120L130 162M114 97L151 139M135 75L173 116M160 61L194 93"/>
<path fill="none" stroke="#d4c588" stroke-width="1.5" d="M215 70L290 146L303 21M215 70L380 96"/>
</svg><p><strong>Fine cluster:</strong> many small triangles. <strong>Coarse cluster:</strong> fewer triangles over the same region. The actual engine's virtual-geometry pipeline differs from this simplified illustration.</p></div>
</div>
<div class="controls" id="controls">
<fieldset class="set"><legend>Display</legend><button type="button" class="mode" data-mode="terrain" aria-pressed="false">Shaded</button><button type="button" class="mode" data-mode="clusters" aria-pressed="true">Clusters</button><button type="button" class="mode" data-mode="wireframe" aria-pressed="false">Wireframe</button></fieldset>
<fieldset class="set"><legend>Level of detail</legend><label for="lod">Tessellation</label><select id="lod"><option value="adaptive">Distance adaptive</option><option value="fine">Fine: 12 × 12</option><option value="medium">Medium: 6 × 6</option><option value="coarse">Coarse: 3 × 3</option></select></fieldset>
<fieldset class="set"><legend>Camera</legend><button id="left" type="button" aria-label="Orbit left">←</button><button id="right" type="button" aria-label="Orbit right">→</button><button id="up" type="button" aria-label="Orbit upwards">↑</button><button id="down" type="button" aria-label="Orbit downwards">↓</button><button id="closer" type="button" aria-label="Zoom in">+</button><button id="farther" type="button" aria-label="Zoom out">−</button></fieldset>
<fieldset class="set"><legend>Motion</legend><button id="motion" type="button" aria-pressed="false">Pause rotation</button><button id="reset" type="button">Reset camera</button></fieldset>
</div>
<p class="status" id="status" role="status" aria-live="polite">Static description: terrain is divided into 36 square clusters. Each cluster can use a 3 × 3, 6 × 6, or 12 × 12 grid.</p>
</section>
<p id="canvas-help" class="help">Drag to orbit, scroll to zoom, or use the camera buttons and arrow/+/− keys on the focused canvas. Tap the camera buttons on a touch screen. Automatic rotation can be paused at any time. Reduced-motion devices start paused.</p>
<noscript><p class="card">JavaScript is disabled. Geometry clusters organize smaller groups of triangles. Level of detail changes the number of triangles used to represent a surface. This page's 3D controls require JavaScript and WebGL.</p></noscript>
<section class="grid" aria-label="Concept explanations">
<article class="card"><p class="kicker">01 / Clusters</p><h2>Group geometry</h2><p>The landscape has 6 × 6 tiles, each colored independently in cluster mode. Real virtual geometry systems use clusters and bounds to organize processing and visibility decisions.</p></article>
<article class="card"><p class="kicker">02 / LOD</p><h2>Change detail with distance</h2><p>Fine grids use 288 triangles per tile; medium grids use 72 and coarse grids use 18. The illustrative adaptive mode chooses tessellation by camera distance. Shared boundary samples keep the simplified tiles aligned.</p></article>
<article class="card"><p class="kicker">03 / Evidence</p><h2>Separate illustration from measurement</h2><p>The triangle count is the actual generated browser mesh count, not FPS or a claim about Black-Mesh or Nanite. Read the engine's <a href="https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md">geometry benchmark evidence</a> for measured engine work.</p></article>
</section>
</main><footer><a href="./">Black Engine showcase</a> · <a href="editor.html">Level editor</a> · <a href="ci.html">Qualification status</a> · Open-source development preview</footer>
"""

SCRIPT = r"""
(() => {
"use strict";
const $=id=>document.getElementById(id);
const canvas=$("terrain"), scene=$("scene"), motion=$("motion"), lod=$("lod");
const reduced=matchMedia("(prefers-reduced-motion: reduce)");
let gl,program,vertexBuffer,lineBuffer,position,colorLoc,mvpLoc,fillCount=0,lineCount=0;
let mode="clusters",yaw=-.75,pitch=.65,radius=18,paused=reduced.matches;
let disposed=false,frame=0,lastTime=0,gridKey="",levels=[],renderedFrames=0,pointer=null;
const COUNT=6,SIDE=2.2,HALF=COUNT*SIDE/2,MAX_VERTICES=COUNT*COUNT*12*12*6;
const palette=[[.23,.54,.67],[.13,.53,.45],[.54,.59,.22],[.72,.45,.22],[.40,.38,.67],[.67,.31,.43],[.38,.67,.70],[.64,.58,.34]];
const clamp=(v,lo,hi)=>Math.max(lo,Math.min(hi,v));
function surface(x,z){
 const a=2.4*Math.exp(-((x+1.6)**2+(z-.7)**2)*.064);
 const b=1.6*Math.exp(-((x-2.8)**2+(z+2.8)**2)*.15);
 return -.95+a+b+.35*Math.sin(x*1.3+.3*z)+.27*Math.cos(z*1.7-.58*x)+.13*Math.sin(x*3.1)*Math.cos(z*2.7);
}
// Every tile edge uses the same three linear segments, independent of tile LOD.
function tileVertex(ix,iz,i,j,n){
 const x0=-HALF+ix*SIDE,z0=-HALF+iz*SIDE,x=x0+SIDE*i/n,z=z0+SIDE*j/n;
 let y=surface(x,z);
 if(i===0||i===n){
   const f=j/n*3,k=Math.min(2,Math.floor(f)),t=f-k;
   y=(1-t)*surface(x,z0+SIDE*k/3)+t*surface(x,z0+SIDE*(k+1)/3);
 }else if(j===0||j===n){
   const f=i/n*3,k=Math.min(2,Math.floor(f)),t=f-k;
   y=(1-t)*surface(x0+SIDE*k/3,z)+t*surface(x0+SIDE*(k+1)/3,z);
 }
 return [x,y,z];
}
const sub=(a,b)=>a.map((v,i)=>v-b[i]),dot=(a,b)=>a.reduce((s,v,i)=>s+v*b[i],0);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
function unit(v){const l=Math.hypot(...v)||1;return v.map(x=>x/l)}
function camera(){return [radius*Math.cos(pitch)*Math.sin(yaw),radius*Math.sin(pitch)+.6,radius*Math.cos(pitch)*Math.cos(yaw)]}
function chosenLevels(){
 const eye=camera(),all=[];
 for(let z=0;z<COUNT;z++)for(let x=0;x<COUNT;x++){
  const d=Math.hypot(eye[0]-(-HALF+(x+.5)*SIDE),eye[1]-.5,eye[2]-(-HALF+(z+.5)*SIDE));
  all.push(lod.value==="fine"?12:lod.value==="medium"?6:lod.value==="coarse"?3:d<15?12:d<20?6:3);
 }
 return all;
}
function makeMesh(){
 const verts=[],lines=[],chosen=chosenLevels(),key=mode+":"+chosen.join(",");
 if(key===gridKey)return;
 gridKey=key;levels=chosen;
 const light=unit([-.45,1,.6]),line=mode==="wireframe"?[.36,.91,.94]:[.06,.12,.17];
 function v(list,p,c){list.push(p[0],p[1],p[2],c[0],c[1],c[2])}
 function tri(a,b,c,base){
   const n=unit(cross(sub(b,a),sub(c,a)));
   const shade=.48+.52*Math.max(0,dot(n,light));
   const col=base.map(t=>t*shade);
   [a,b,c].forEach(p=>v(verts,p,col));
   if(mode==="wireframe"){[[a,b],[b,c],[c,a]].forEach(e=>e.forEach(p=>v(lines,p,line)))}
 }
 for(let z=0;z<COUNT;z++)for(let x=0;x<COUNT;x++){
   const n=chosen[z*COUNT+x],base=palette[(x+3*z)%palette.length];
   const p=(i,j)=>tileVertex(x,z,i,j,n);
   for(let j=0;j<n;j++)for(let i=0;i<n;i++){
     const a=p(i,j),b=p(i,j+1),c=p(i+1,j+1),d=p(i+1,j);
     const h=(a[1]+b[1]+c[1]+d[1])/4;
     const natural=h>1.3?[.47,.56,.52]:h>.1?[.25,.48,.37]:[.15,.36,.33];
     const paint=mode==="clusters"?base:natural;
     tri(a,b,c,paint);tri(a,c,d,paint);
   }
   if(mode==="clusters"){
     for(let i=0;i<n;i++){
       [[p(i,0),p(i+1,0)],[p(i,n),p(i+1,n)],[p(0,i),p(0,i+1)],[p(n,i),p(n,i+1)]].forEach(e=>e.forEach(q=>v(lines,q,line)));
     }
   }
 }
 fillCount=verts.length/6;lineCount=lines.length/6;
 if(fillCount>MAX_VERTICES||lineCount>MAX_VERTICES*2)throw new Error("Geometry bound exceeded");
 gl.bindBuffer(gl.ARRAY_BUFFER,vertexBuffer);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(verts),gl.STATIC_DRAW);
 gl.bindBuffer(gl.ARRAY_BUFFER,lineBuffer);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(lines),gl.STATIC_DRAW);
 $("view-title").textContent=mode==="clusters"?"Cluster view":mode==="wireframe"?"Wireframe view":"Shaded terrain";
 const counts=[12,6,3].map(n=>chosen.filter(v=>v===n).length);
 $("counts").textContent="36 tiles · "+(fillCount/3).toLocaleString("en-US")+" triangles";
 // This attributes a verifiable mesh count to the browser exhibit, not engine performance.
 canvas.dataset.triangles=String(fillCount/3);
 canvas.dataset.levels=counts.join(",");
}
const matMul=(a,b)=>{const r=new Float32Array(16);for(let c=0;c<4;c++)for(let i=0;i<4;i++)for(let k=0;k<4;k++)r[c*4+i]+=a[k*4+i]*b[c*4+k];return r};
function perspective(aspect){const f=1/Math.tan(.50),near=.1,far=100;return new Float32Array([f/aspect,0,0,0,0,f,0,0,0,0,(far+near)/(near-far),-1,0,0,(2*far*near)/(near-far),0])}
function view(eye){const z=unit(sub(eye,[0,.1,0])),x=unit(cross([0,1,0],z)),y=cross(z,x);return new Float32Array([x[0],y[0],z[0],0,x[1],y[1],z[1],0,x[2],y[2],z[2],0,-dot(x,eye),-dot(y,eye),-dot(z,eye),1])}
function shader(type,source){const sh=gl.createShader(type);if(!sh)throw new Error("shader allocation");gl.shaderSource(sh,source);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS)){gl.deleteShader(sh);throw new Error("shader compile")}return sh}
function setup(){
 gl=canvas.getContext("webgl",{antialias:true,alpha:false,powerPreference:"low-power"});
 if(!gl)throw new Error("WebGL not available");
 const vs=shader(gl.VERTEX_SHADER,"attribute vec3 aPosition;attribute vec3 aColor;uniform mat4 uMVP;varying vec3 vColor;void main(){vColor=aColor;gl_Position=uMVP*vec4(aPosition,1.0);}");
 const fs=shader(gl.FRAGMENT_SHADER,"precision mediump float;varying vec3 vColor;void main(){gl_FragColor=vec4(vColor,1.0);}");
 program=gl.createProgram();if(!program)throw new Error("program allocation");
 gl.attachShader(program,vs);gl.attachShader(program,fs);gl.linkProgram(program);
 gl.deleteShader(vs);gl.deleteShader(fs);
 if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw new Error("program link");
 vertexBuffer=gl.createBuffer();lineBuffer=gl.createBuffer();
 if(!vertexBuffer||!lineBuffer)throw new Error("buffer allocation");
 position=gl.getAttribLocation(program,"aPosition");colorLoc=gl.getAttribLocation(program,"aColor");mvpLoc=gl.getUniformLocation(program,"uMVP");
 if(position<0||colorLoc<0||mvpLoc===null)throw new Error("shader input");
 gl.useProgram(program);gl.enableVertexAttribArray(position);gl.enableVertexAttribArray(colorLoc);
 gl.enable(gl.DEPTH_TEST);gl.clearColor(.038,.082,.122,1);
}
function size(){
 const r=canvas.getBoundingClientRect(),d=Math.min(devicePixelRatio||1,1.5);
 const scale=Math.min(d,Math.sqrt(1500000/Math.max(1,r.width*r.height)));
 const w=Math.max(1,Math.floor(r.width*scale)),h=Math.max(1,Math.floor(r.height*scale));
 if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
 gl.viewport(0,0,w,h);
}
function bind(buffer){gl.bindBuffer(gl.ARRAY_BUFFER,buffer);gl.vertexAttribPointer(position,3,gl.FLOAT,false,24,0);gl.vertexAttribPointer(colorLoc,3,gl.FLOAT,false,24,12)}
function draw(){
 if(disposed||document.hidden)return;
 size();makeMesh();gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
 gl.uniformMatrix4fv(mvpLoc,false,matMul(perspective(canvas.width/canvas.height),view(camera())));
 gl.enable(gl.POLYGON_OFFSET_FILL);gl.polygonOffset(1,1);
 bind(vertexBuffer);gl.drawArrays(gl.TRIANGLES,0,fillCount);gl.disable(gl.POLYGON_OFFSET_FILL);
 if(lineCount){bind(lineBuffer);gl.drawArrays(gl.LINES,0,lineCount)}
 canvas.dataset.frames=String(++renderedFrames);
}
function tick(t){
 frame=0;if(disposed||document.hidden)return;
 try{
  if(!paused){yaw+=Math.min(.05,lastTime?Math.max(0,(t-lastTime)/1000):0)*.20}
  lastTime=t;draw();if(!paused)request();
 }catch(e){fallback("The browser could not draw the WebGL exhibit.")}
}
function request(){if(!frame&&!disposed&&!document.hidden)frame=requestAnimationFrame(tick)}
function announce(){
 const hist=[12,6,3].map(n=>levels.filter(v=>v===n).length);
 $("status").textContent="36 tiles: "+hist[0]+" fine, "+hist[1]+" medium, "+hist[2]+" coarse; "+(fillCount/3).toLocaleString("en-US")+" generated triangles. "+(paused?"Automatic rotation paused.":"Automatic rotation running.");
}
function setMotion(value){
 paused=value;motion.setAttribute("aria-pressed",String(paused));motion.textContent=paused?"Start rotation":"Pause rotation";
 lastTime=0;request();announce();
}
function changed(){if(disposed)return;try{makeMesh();request();announce()}catch(e){fallback("The terrain could not be updated.")}}
function adjust(dy,dp,dr){setMotion(true);yaw+=dy;pitch=clamp(pitch+dp,.2,1.25);radius=clamp(radius+dr,10.5,31);changed()}
function fallback(message){
 disposed=true;cancelAnimationFrame(frame);frame=0;
 if(gl&&!gl.isContextLost()){if(vertexBuffer)gl.deleteBuffer(vertexBuffer);if(lineBuffer)gl.deleteBuffer(lineBuffer);if(program)gl.deleteProgram(program)}
 scene.classList.add("unavailable");$("fallback-reason").textContent=message+" You can still read the geometry explanation.";
 $("controls").querySelectorAll("button,select").forEach(el=>{el.disabled=true});
 $("status").textContent="Static fallback active. WebGL controls disabled.";
}
canvas.addEventListener("webglcontextlost",event=>{event.preventDefault();fallback("The WebGL context was lost.")});
document.addEventListener("visibilitychange",()=>{lastTime=0;if(document.hidden){cancelAnimationFrame(frame);frame=0}else request()});
const onMotionChange=e=>{if(e.matches)setMotion(true)};
if(reduced.addEventListener)reduced.addEventListener("change",onMotionChange);
else if(reduced.addListener)reduced.addListener(onMotionChange);
try{
 setup();makeMesh();setMotion(paused);
 for(const button of document.querySelectorAll(".mode")){
  button.addEventListener("click",()=>{mode=button.dataset.mode;document.querySelectorAll(".mode").forEach(b=>b.setAttribute("aria-pressed",String(b===button)));changed()});
 }
 lod.addEventListener("change",changed);motion.addEventListener("click",()=>setMotion(!paused));
 $("reset").addEventListener("click",()=>{setMotion(true);yaw=-.75;pitch=.65;radius=18;changed()});
 [["left",-.18,0,0],["right",.18,0,0],["up",0,.1,0],["down",0,-.1,0],["closer",0,0,-1.7],["farther",0,0,1.7]].forEach(([id,a,b,c])=>$(id).addEventListener("click",()=>adjust(a,b,c)));
 const keys={ArrowLeft:[-.12,0,0],ArrowRight:[.12,0,0],ArrowUp:[0,.09,0],ArrowDown:[0,-.09,0],"+":[0,0,-1.4],"=":[0,0,-1.4],"-":[0,0,1.4]};
 canvas.addEventListener("keydown",event=>{const values=keys[event.key];if(values){event.preventDefault();adjust(...values)}});
 canvas.addEventListener("pointerdown",event=>{if(!event.isPrimary||event.button!==0)return;setMotion(true);pointer=[event.clientX,event.clientY,event.pointerId];canvas.focus({preventScroll:true});canvas.setPointerCapture(event.pointerId)});
 canvas.addEventListener("pointermove",event=>{if(!pointer||event.pointerId!==pointer[2])return;const dx=event.clientX-pointer[0],dy=event.clientY-pointer[1];pointer=[event.clientX,event.clientY,event.pointerId];yaw-=dx*.008;pitch=clamp(pitch+dy*.006,.2,1.25);changed()});
 const end=e=>{if(pointer&&pointer[2]===e.pointerId)pointer=null};
 canvas.addEventListener("pointerup",end);canvas.addEventListener("pointercancel",end);canvas.addEventListener("lostpointercapture",end);
 canvas.addEventListener("wheel",e=>{e.preventDefault();adjust(0,0,clamp(e.deltaY*.012,-2,2))},{passive:false});
 if(typeof ResizeObserver!=="undefined")new ResizeObserver(request).observe(canvas);else addEventListener("resize",request);
 request();
}catch(e){fallback("WebGL could not be initialized on this device.")}
})();
"""


def geometry_page() -> str:
    return ('<!doctype html><html lang="en"><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width, initial-scale=1">'
            + seo_head("geometry") + "<style>" + STYLE + "</style></head><body>"
            + BODY + "<script>" + SCRIPT + "</script></body></html>\n")


def write_geometry_demo(output_dir: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    (output_dir / "geometry.html").write_text(geometry_page(), encoding="utf-8")


class _PageCheck(HTMLParser):
    def __init__(self) -> None:
        super().__init__()
        self.ids: set[str] = set()
        self.scripts = 0

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        attributes = dict(attrs)
        ident = attributes.get("id")
        if ident:
            assert ident not in self.ids
            self.ids.add(ident)
        if tag == "script":
            assert "src" not in attributes
            self.scripts += 1


def self_test() -> None:
    page = geometry_page()
    parsed = _PageCheck()
    parsed.feed(page)
    assert {"terrain", "lod", "motion", "reset", "status", "fallback", "counts"} <= parsed.ids
    assert parsed.scripts == 2  # SEO JSON-LD plus inline runtime
    for marker in ('rel="canonical"', 'aria-live="polite"', 'prefers-reduced-motion',
                   'webglcontextlost', 'gl.drawArrays(gl.TRIANGLES', 'gl.drawArrays(gl.LINES',
                   "not the Black Engine renderer", "MAX_VERTICES", "1500000"):
        assert marker in page, marker
    with tempfile.TemporaryDirectory() as folder:
        output = Path(folder)
        write_geometry_demo(output)
        assert (output / "geometry.html").read_text(encoding="utf-8") == page
    assert len(page.encode("utf-8")) < 48_000
    print("Geometry exhibit self-test passed.")


if __name__ == "__main__":
    self_test()
