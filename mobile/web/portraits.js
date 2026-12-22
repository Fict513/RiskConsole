'use strict';
// Landmarks in each 396px ink panel. The final values tune turn, nod and
// shoulder lift independently. Anika has a filmed performance instead.
const rigs=[
    [190,121,138,81,217,75,  .18, .12, 6],
    [208,133,132,118,204,94, -.23,-.09, 5],
    [206,133,212,117,278,132,-.15, .16, 8],
    [194,121,181,81,281,98,  .20, .10, 4],
    [211,130,231,87,281,88, -.17,-.15, 7],
    null,
    [206,133,210,98,289,122,-.21, .11, 7],
    [203,131,186,97,273,106, .19,-.11, 6],
    [215,133,211,135,287,145,-.12, .18, 5],
    [210,130,217,93,286,122, .22, .08, 8],
    [219,201,158,199,281,197, .105,.06,4],
    [218,202,158,185,278,181,-.094,-.06,5],
    [216,205,153,202,277,200, .082,.06,4],
    [208,196,151,174,277,173,-.091,.05,5],
    [218,197,154,190,277,186, .107,-.07,4]
];
const hasPerformance=id=>!!(library.portraits[id]||rigs[id]);
const ink=new Image();
ink.src=inkURL;
const expeditionInk=new Image();
// The public commander gallery uses this renderer with only the original atlas.
if(typeof expeditionURL==='string')expeditionInk.src=expeditionURL;
function inkPerformance(host,id,mood='') {
    const canvas=document.createElement('canvas');
    canvas.width=canvas.height=396;
    const gl=canvas.getContext('webgl2',{alpha:false,antialias:false,depth:false});
    if(!gl)return null;
    const program=gl.createProgram();
    function shader(type,src){
        const s=gl.createShader(type);
        gl.shaderSource(s,'#version 300 es\nprecision highp float;\n'+src);
        gl.compileShader(s);
        if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(s));
        gl.attachShader(program,s);gl.deleteShader(s);
    }
    const [cx,cy,lx,ly,rx,ry,yaw,pitch,lift]=rigs[id];
    // A relief mesh rotates about the base of the neck. Weighted joints
    // keep the background pinned and let the collar follow the shoulders.
    shader(gl.VERTEX_SHADER,`
        uniform vec2 center;
        uniform vec4 pose;
        out vec2 uv;
        out float light;
        void main(){
            int i=gl_VertexID/6, j=gl_VertexID%6;
            vec2 p=(vec2(i%60,i/60)+vec2(j==1||j==2||j==4?1.:0.,j==0||j==1||j==3?0.:1.))*6.6;
            uv=p;
            vec2 r=(p-center)/vec2(133.,144.);
            float head=1.-smoothstep(.66,1.12,length(r));
            float torso=smoothstep(198.,330.,p.y);
            float z=102.*sqrt(max(0.,1.-dot(r,r)))+23.*exp(-12.*dot(r,r));
            vec3 a=vec3(p-center-vec2(0,90),z);
            vec2 sc=sin(pose.xy), cc=cos(pose.xy);
            a.xz=mat2(cc.x,-sc.x,sc.x,cc.x)*a.xz;
            a.yz=mat2(cc.y,-sc.y,sc.y,cc.y)*a.yz;
            a.xy*=900./(900.+z-a.z);
            p=mix(p,a.xy+center+vec2(0,90),head);
            p.y-=pose.z*(.38*head+torso*(1.-.2*r.x));
            p.x+=pose.w*torso;
            light=head*(.10*r.x-.08*r.y+pose.x*.34);
            gl_Position=vec4((p/198.-1.)*vec2(1,-1)*1.045,0,1);
        }`);
    shader(gl.FRAGMENT_SHADER,`
        uniform sampler2D art;
        uniform vec2 origin;
        uniform vec4 eyes;
        uniform vec3 phase;
        uniform int slot;
        in vec2 uv;
        in float light;
        out vec4 color;
        void main(){
            vec2 q=uv;
            vec2 e=distance(q,eyes.xy)<distance(q,eyes.zw)?eyes.xy:eyes.zw;
            vec2 d=q-e;
            float lid=phase.x*(1.-smoothstep(10.,21.,abs(d.x)))*(1.-smoothstep(4.,11.,abs(d.y)));
            if(slot==3&&e.x==eyes.z)lid=0.;
            q.y-=lid*8.;
            vec2 texel=clamp(q,vec2(1),vec2(394));
            if(slot>=10)texel*=300./396.;
            vec3 c=texture(art,(origin+texel)/vec2(textureSize(art,0))).rgb;
            float lash=1.-smoothstep(.7,2.,abs(d.y-2.+.008*d.x*d.x));
            c=mix(c,vec3(.07,.039,.027),lid*lash);
            float gleam=max(0.,1.-abs(uv.x+.35*uv.y-phase.y*700.+80.)/45.);
            c*=1.+light+gleam*.26;
            if(slot==3||slot==4||slot==9){
                vec2 hub=slot==3?eyes.zw:slot==4?vec2(114.,115.):vec2(105.,140.);
                c+=vec3(.22,.70,.85)*exp(-distance(uv,hub)*.08)*phase.z;
            }
            color=vec4(c,1);
        }`);
    gl.linkProgram(program);
    if(!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    const loc=k=>gl.getUniformLocation(program,k);
    gl.uniform2f(loc('center'),cx,cy);
    if(id>=10)gl.uniform2f(loc('origin'),4+307*(id-10),216);
    else gl.uniform2f(loc('origin'),Math.round(id%5*396.6),id>=5?397:0);
    gl.uniform4f(loc('eyes'),lx,ly,rx,ry);
    gl.uniform1i(loc('slot'),id);
    const pose=loc('pose'),phase=loc('phase');
    const texture=gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D,texture);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
    let t=0,last=0,frame=0,ready=false,ended=false,paused=false;
    function tick(now){
        if(ended||paused)return;
        frame=requestAnimationFrame(tick);
        if(last&&now-last<40)return;
        if(last)t+=Math.min(.1,(now-last)/1000);
        last=now;
        const u=Math.min(1,t/1.65), turn=Math.cos(u*Math.PI/2)**2;
        const dip=Math.sin(u*Math.PI)**3, cycle=t*(1.41+id*.043);
        const breath=Math.sin(cycle), blink=Math.min(Math.abs(t-.78),Math.abs((t+id*.13)%(3.5+id*.08)-2.8));
        const response=mood==='win'?-1:mood==='defeat'?1.1:mood==='loss'?.6:0;
        const nod=response*Math.sin(u*Math.PI*.82);
        gl.uniform4f(pose,(mood==='loss'?-1:1)*yaw*turn+.016*Math.sin(cycle*.43),pitch*dip+.012*breath+.21*nod,10*nod+lift*(dip+.39*breath),2*Math.sin(cycle*.5));
        gl.uniform3f(phase,Math.max(0,1-blink/.11),u,.64+.36*breath);
        gl.drawArrays(gl.TRIANGLES,0,60*60*6);
        if(!canvas.isConnected)host.append(canvas);
        canvas.dataset.pose=u<1?'selection':'idle';
    }
    function pause(value){
        paused=value;
        cancelAnimationFrame(frame);last=0;
        if(!paused&&ready&&!ended)frame=requestAnimationFrame(tick);
    }
    function destroy(){
        ended=true;cancelAnimationFrame(frame);
        gl.deleteTexture(texture);gl.deleteProgram(program);
        gl.getExtension('WEBGL_lose_context')?.loseContext();
        canvas.remove();
    }
    canvas.addEventListener('webglcontextlost',()=>{if(!ended)destroy();});
    const image=id>=10?expeditionInk:ink;
    image.decode().then(()=>{
        if(ended)return;
        gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,image);
        ready=true;pause(paused);
    }).catch(destroy);
    host.classList.add('ink');
    return {host,pause,destroy};
}
