// Orthographic city view. Vertex positions, sites and district rings all share
// the desktop XZ plane, so changing the camera never changes a legal order.
function createCity(host, board, select, onFailure) {
    const clamp = (x,min,max)=>Math.max(min,Math.min(max,x));
    const radians = Math.PI/180;
    const materials=['MilitaryBase','BroadcastTower','MissileBase','TownHall'];
    const keys=board.districts.map(d=>d.center);
    const paths=board.districts.map(d=>{
        const path=new Path2D();
        for(const loop of d.contours) {
            path.moveTo(...loop[0]);
            for(let i=1;i<loop.length;++i) path.lineTo(...loop[i]);
            path.closePath();
        }
        return path;
    });
    const points=board.districts.flatMap(d=>d.contours.flat());
    const bounds=axis=>{
        const coords=points.map(p=>p[axis]);
        return [Math.min(...coords),Math.max(...coords)];
    };
    const [left,right]=bounds(0), [top,bottom]=bounds(1);
    const middleX=(left+right)/2, middleZ=(top+bottom)/2;
    const canvas=()=>document.createElement('canvas');
    const view=canvas(), labels=canvas(), surface=canvas();
    for(const el of [view,labels]) {
        el.style.cssText='position:absolute;inset:0;width:100%;height:calc(100% - 48px);touch-action:none';
        host.appendChild(el);
    }
    labels.setAttribute('role','img');
    labels.setAttribute('aria-label',board.city+' 3D districts');
    const hud=labels.getContext('2d'), ground=surface.getContext('2d');
    const pointers=new Map(), gl=view.getContext('webgl2',{alpha:false,antialias:true});
    const reduced=matchMedia('(prefers-reduced-motion: reduce)');
    let width=0,height=0,dpr=1,cx=middleX,cz=middleZ,yaw=0,zoom=1;
    let game,from=-1,to=-1,targets=new Set(),marks=[],tap;
    let scene,models,infantry,tank,land,sea,city,observer,dead=false,ready=false;
    let clash=null, began=0;
    let frame=0,wake=0,dirty=true,still=false,paused=false;
    const textures=new Map(),scripts=new Set();
    const matrix=new Float32Array(16);

    function destroy() {
        if(dead)return;
        dead=true;
        cancelAnimationFrame(frame);
        clearTimeout(wake);
        observer?.disconnect();
        window.removeEventListener('resize',resize);
        document.removeEventListener('visibilitychange',schedule);
        reduced.removeEventListener('change',schedule);
        for(const script of scripts)script.remove();
        scripts.clear();
        view.remove();
        labels.remove();
        surface.width=surface.height=1;
        gl?.getExtension('WEBGL_lose_context')?.loseContext();
    }
    function fail(error) {
        if(dead)return;
        destroy();
        onFailure(error);
    }
    // Script payloads use no global names and are released after GPU upload.
    function load(key) {
        return new Promise((resolve,reject)=>{
            const script=document.createElement('script');
            script.src='city_'+key+'.js';
            script.onload=script.onerror=()=>{
                scripts.delete(script);
                script.remove();
                if(!script.payload)reject(new Error('Missing city asset '+key));
                else resolve(script.payload);
                script.payload=null;
            };
            scripts.add(script);
            document.head.appendChild(script);
        });
    }
    function program(vs,fs,names) {
        const id=gl.createProgram();
        for(const [type,source] of [[gl.VERTEX_SHADER,vs],[gl.FRAGMENT_SHADER,fs]]) {
            const shader=gl.createShader(type);
            gl.shaderSource(shader,'#version 300 es\nprecision highp float;\n'+source);
            gl.compileShader(shader);
            if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader));
            gl.attachShader(id,shader);
            gl.deleteShader(shader);
        }
        gl.linkProgram(id);
        if(!gl.getProgramParameter(id,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(id));
        const result={id};
        for(const key of names)result[key]=gl.getUniformLocation(id,key);
        return result;
    }
    function shaders() {
        sea=program(`
            uniform mat4 camera;
            out vec2 world;
            void main(){
                world=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.)*1200.;
                gl_Position=camera*vec4(world.x,0.,world.y,1.);
                gl_Position.z=.9;
            }`,`
            in vec2 world;
            uniform sampler2D board;
            uniform float time;
            out vec4 pixel;
            void main(){
                vec4 land=texture(board,world/240.+.5);
                vec2 p=world*.9;
                float swell=sin(p.x*.08+p.y*.23+time*.34);
                float a=sin(p.x*.29+p.y*.41+time*.7+swell);
                float b=sin(p.y*1.31+sin(p.x*.67+time)+time*1.7+swell);
                float c=sin(p.y*3.6+sin(p.x*1.37-time)+a*1.7+time*1.3);
                float glint=smoothstep(2.14,2.98,a+b+c);
                float light=.41+.09*swell+.08*a+.08*b+.06*c+.19*sin(.05*p.y+.034*p.x);
                vec3 water=mix(vec3(.025,.10,.16),vec3(.07,.29,.35),light);
                water+=vec3(.24,.41,.42)*glint*.48;
                pixel=vec4(mix(water,land.rgb,land.a),1.);
            }`,['camera','time']);
        city=program(`
            layout(location=0) in vec3 xyz;
            layout(location=1) in vec3 normal;
            layout(location=2) in vec3 tags;
            layout(location=3) in vec2 uv;
            uniform mat4 camera;
            uniform vec3 site;
            uniform vec2 facing;
            uniform int removeMask;
            uniform bool shadow;
            out vec3 n,world;
            out vec2 tex;
            flat out vec2 lot;
            void main(){
                mat2 turn=mat2(facing.y,-facing.x,facing.x,facing.y);
                world=xyz*(site.z/256.);
                world.xz=turn*world.xz+site.xy;
                n=normal;n.xz=turn*normal.xz;
                tex=uv/8192.;
                lot=tags.yz;
                if(shadow)world.xz+=vec2(.60,-.44)*world.y;
                gl_Position=camera*vec4(world.x,shadow?0.:world.y,world.z,1.);
                if(shadow)gl_Position.z=.6;
                if((int(tags.x)&removeMask)!=0)gl_Position=vec4(2.,2.,2.,1.);
            }`,`
            in vec3 n,world;
            in vec2 tex;
            flat in vec2 lot;
            uniform sampler2D paint;
            uniform bool shadow,facility;
            uniform vec3 tint;
            uniform float detail;
            out vec4 pixel;
            void main(){
                if(shadow){pixel=vec4(.018,.049,.089,.46);return;}
                vec3 normal=normalize(n);
                float sun=max(0.,dot(normal,normalize(vec3(-.60,1.,.44))));
                vec3 stone=mix(vec3(.65,.62,.55),vec3(.96,.89,.73),fract(lot.x*.137));
                vec3 albedo=mix(stone,tint,.31);
                float sparkle=0.;
                if(lot.y>=4.){
                    albedo=(lot.x/255.)*(lot.y==5.?min(tint*1.4,vec3(1.)):vec3(.92,.98,1.));
                } else if(facility){
                    albedo=texture(paint,tex).rgb;
                    albedo=mix(albedo,tint,.12);
                } else if(lot.y==3.){
                    albedo=mix(vec3(.10,.32,.24),vec3(.53,.67,.29),fract(lot.x*.34));
                } else if(normal.y>.64||lot.y==2.){
                    float shade=fract(lot.x*.413);
                    vec3 roof=mix(vec3(.24,.34,.43),vec3(.78,.76,.68),shade);
                    if(shade<.18)roof=vec3(.73,.39,.27);
                    if(lot.y<.5)roof=mix(stone,vec3(.26,.53,.50),.52);
                    albedo=mix(roof,tint,.37);
                } else {
                    float x=dot(world.xz,vec2(normal.z,-normal.x));
                    vec2 bay=fract(vec2(x*2.6+lot.x*.57,world.y*2.3));
                    vec2 edge=smoothstep(vec2(.22,.16),vec2(.32,.26),abs(bay-.5));
                    float glass=(1.-max(edge.x,edge.y))*detail*.86;
                    albedo=mix(albedo,vec3(.09,.21,.30),glass);
                    sparkle=glass*step(.86,fract(floor(x*2.6)*.37+floor(world.y*2.3)*.57));
                }
                vec3 light=vec3(.48,.55,.66)+sun*vec3(.77,.69,.53);
                float ao=.72+.28*smoothstep(-.1,.68,world.y);
                pixel=vec4(albedo*light*ao+sparkle*vec3(.82,.60,.21),1.);
            }`,['camera','shadow','site','removeMask','tint','facility','detail','facing']);
    }
    function texture(image,wrap) {
        const tex=gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D,tex);
        gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);
        gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,wrap);
        gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,wrap);
        if(image)upload(image);
        return tex;
    }
    function upload(image) {
        gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,image);
        gl.generateMipmap(gl.TEXTURE_2D);
    }
    function material(type) {
        if(!textures.has(type)) {
            textures.set(type,null);
            load(materials[type-1]).then(src=>{
                if(dead)return;
                const image=new Image();
                image.onload=()=>{
                    if(dead)return;
                    textures.set(type,texture(image,gl.REPEAT));
                    schedule();
                };
                image.onerror=()=>fail(new Error('Invalid facility texture'));
                image.src=src;
            }).catch(fail);
        }
        return textures.get(type);
    }
    function mesh([vertices,indices]) {
        const vao=gl.createVertexArray();
        gl.bindVertexArray(vao);
        function buffer(target,text) {
            const bytes=atob(text),data=new Uint8Array(bytes.length);
            for(let i=0;i<bytes.length;++i)data[i]=bytes.charCodeAt(i);
            gl.bindBuffer(target,gl.createBuffer());
            gl.bufferData(target,data,gl.STATIC_DRAW);
            return data.length;
        }
        buffer(gl.ARRAY_BUFFER,vertices);
        const count=buffer(gl.ELEMENT_ARRAY_BUFFER,indices)/2;
        // VERTEX in mobile/city.py. Units are 1/256 world and 1/8192 UV.
        gl.vertexAttribPointer(0,3,gl.SHORT,false,16,0);
        gl.vertexAttribPointer(1,3,gl.BYTE,true,16,6);
        gl.vertexAttribPointer(2,3,gl.UNSIGNED_BYTE,false,16,9);
        gl.vertexAttribPointer(3,2,gl.SHORT,false,16,12);
        for(let j=0;j<4;++j)gl.enableVertexAttribArray(j);
        return {count,vao};
    }

    const owner=i=>game.players[game.cells[i].owner];
    const color=i=>owner(i)?.color??0x54717a;
    const hex=i=>'#'+color(i).toString(16).padStart(6,'0');
    const active=i=>i===from || i===to;
    const rim=i=>active(i)?'#ffdc79':targets.has(i)?'#a0ffeb':hex(i);
    const facility=i=>game.cells[i].hall?4:game.cells[i].facility;
    const garrison=i=>zoom>=2.2&&!facility(i)&&game.cells[i].troops>0;
    // Paint at map resolution only when control, highlights or sites change.
    // Transparent shelf bands let the moving water show through the shore.
    function paintGround() {
        const k=surface.width/240;
        ground.setTransform(k,0,0,k,k*120,k*120);
        ground.clearRect(-120,-120,240,240);
        ground.lineJoin='round';
        for(const [weight,stroke] of [[3.3,'#55d5d328'],[1.8,'#77eeee54'],[.82,'#e3eecee0']]) {
            ground.lineWidth=weight;
            ground.strokeStyle=stroke;
            for(const path of paths)ground.stroke(path);
        }
        ground.lineWidth=.55;
        ground.strokeStyle='#f3deb1';
        ground.setLineDash([1.2,.6]);
        for(const route of board.trade_routes) {
            ground.beginPath();
            ground.moveTo(...route.start);
            ground.lineTo(...route.end);
            ground.stroke();
        }
        ground.setLineDash([]);
        paths.forEach((path,i)=>{
            ground.fillStyle=hex(i);
            ground.fill(path,'evenodd');
            ground.fillStyle=active(i)?'#ffdb7870':targets.has(i)?'#baffe529':'#172c3d4d';
            ground.fill(path,'evenodd');
            ground.strokeStyle='#102833';
            ground.lineWidth=.4;
            ground.stroke(path);
        });
        paths.forEach((path,i)=>{
            if(active(i)||targets.has(i)) {
                ground.strokeStyle=rim(i);
                ground.lineWidth=active(i)?.91:.49;
                ground.stroke(path);
            }
        });
        gl.bindTexture(gl.TEXTURE_2D,land);
        upload(surface);
    }

    function camera() {
        const c=Math.cos(yaw),s=Math.sin(yaw);
        const tilt=.85-.30*clamp((zoom-1)/3,0,1),rise=Math.sqrt(1-tilt*tilt);
        const sx=(right-left)*Math.abs(c)+(bottom-top)*Math.abs(s);
        const sz=(right-left)*Math.abs(s)+(bottom-top)*Math.abs(c);
        const scale=zoom*Math.min(width/(sx+9),height/(sz*.85+12));
        const ax=scale*2/width,ay=scale*2/height;
        const rx=c*cx-s*cz,rz=s*cx+c*cz;
        matrix.set([
            ax*c,-ay*s*tilt,-s*rise/320,0,
            0,ay*rise,-tilt/320,0,
            -ax*s,-ay*c*tilt,-c*rise/320,0,
            -ax*rx,ay*rz*tilt,rz*rise/320,1
        ]);
        function screen(x,z,y=0) {
            return [width/2+scale*(c*x-s*z-rx),
                    height/2+scale*(tilt*(s*x+c*z-rz)-y*rise)];
        }
        function world(x,y) {
            const u=(x-width/2)/scale,v=(y-height/2)/(scale*tilt);
            return [cx+c*u+s*v,cz-s*u+c*v];
        }
        return {screen,world,scale};
    }
    function buildings(cam,shadow) {
        gl.uniform1i(city.shadow,shadow);
        function draw(parts,mask,x,z,size,type) {
            gl.uniform3f(city.site,x,z,size);
            gl.uniform1i(city.removeMask,mask);
            const tex=type?material(type):null;
            gl.uniform1i(city.facility,tex?1:0);
            if(tex)gl.bindTexture(gl.TEXTURE_2D,tex);
            for(const part of parts) {
                gl.bindVertexArray(part.vao);
                gl.drawElements(gl.TRIANGLES,part.count,gl.UNSIGNED_SHORT,0);
            }
        }
        gl.uniform1f(city.detail,clamp((cam.scale*dpr-3)/8,.18,1));
        scene.forEach((group,i)=>{
            const type=facility(i),tint=color(i);
            gl.uniform3f(city.tint,(tint>>16)/255,((tint>>8)&255)/255,(tint&255)/255);
            gl.uniform2f(city.facing,0,1);
            draw(group.parts,type?1<<(type-1):garrison(i)?16:0,0,0,1,0);
            if(type) {
                const model=models[type-1];
                draw(model.parts,0,...keys[i],Math.min(1,.8*group.radius/model.radius),type);
            } else if(garrison(i)) {
                const [x,z]=keys[i], [u,v]=cam.screen(x,z);
                const radius=cam.scale*4;
                if(u< -radius||u>width+radius||v< -radius||v>height+radius)return;
                const target=clash?.district.includes(i)?clash.district.find(j=>j!==i):
                    i===from?to:i===to?from:-1;
                const angle=keys[target]?Math.atan2(keys[target][0]-x,keys[target][1]-z):i*.717;
                const sn=Math.sin(angle),cs=Math.cos(angle),scale=Math.min(1,.8*group.radius/2.5);
                gl.uniform2f(city.facing,sn,cs);
                const troops=game.cells[i].troops, armor=troops>=5;
                if(armor)draw(tank,0,x,z,scale*1.52,0);
                const count=Math.min(armor?troops-5:troops,4);
                for(let j=0;j<count;j++){
                    const offset=scale*(count===1&&!armor?0:(j%2?1:-1)*(armor?1.42:.62));
                    const depth=scale*(count<=2?0:j<2?.55:-.65);
                    draw(infantry,0,x+cs*offset+sn*depth,z-sn*offset+cs*depth,scale*1.35,0);
                }
            }
        });
    }
    function badges(cam) {
        hud.setTransform(dpr,0,0,dpr,0,0);
        hud.clearRect(0,0,width,height);
        hud.textAlign='center';
        hud.textBaseline='middle';
        const size=clamp(cam.scale*4.5,8,15);
        marks=keys.map(([x,z],i)=>{
            const [u,v]=cam.screen(x,z),type=facility(i),p=owner(i);
            const model=models[type-1];
            // Keep the marker just in front of a facility when zoomed in.
            const offset=type?Math.min(.8*scene[i].radius,model.radius)*cam.scale*.55:
                garrison(i)?Math.min(2.1,scene[i].radius*.75)*cam.scale*.65+size:0;
            return {i,u,v:v+offset,r:Math.max(size,game.cells[i].troops>=100?12:0),
                    badge:(p?.commander===i?'★':'')+['','M','B','R','⚑'][type]+(game.cells[i].shield?'◆':'')};
        }).sort((a,b)=>Number(active(a.i))-Number(active(b.i))||a.v-b.v);
        // Manhattan's narrow districts can be closer together than a regular
        // counter diameter. Preserve centres and shrink only adjacent counters.
        for(const m of marks) {
            for(const other of marks)if(m!==other) {
                const room=.46*Math.hypot(m.u-other.u,m.v-other.v);
                m.r=Math.min(m.r,Math.max(7.4,room));
            }
        }
        for(const {i,u,v,r,badge} of marks) {
            if(u< -30||v< -30||u>width+30||v>height+36)continue;
            const selected=active(i);
            hud.beginPath();
            hud.arc(u,v,r,0,2*Math.PI);
            hud.fillStyle=selected?'#fed670':'#081c2cee';
            hud.fill();
            hud.strokeStyle='#09151e';
            hud.lineWidth=3.3;
            hud.stroke();
            hud.strokeStyle=rim(i);
            hud.lineWidth=selected?2.4:1.85;
            hud.stroke();
            hud.font='bold '+Math.max(11,r*1.13)+'px system-ui,sans-serif';
            hud.fillStyle=selected?'#0a2331':'#fff';
            hud.fillText(game.cells[i].troops||'·',u,v+.3,1.7*r);
            if(badge) {
                hud.lineJoin='round';
                hud.strokeStyle='#061926';
                hud.lineWidth=3;
                hud.fillStyle='#ffe08a';
                hud.font='bold '+Math.max(11,r)+'px system-ui,sans-serif';
                const free=dy=>marks.every(m=>m.i===i||Math.hypot(m.u-u,m.v-v-dy)>m.r+5);
                const dy=free(-r-4)||!free(r+4)?-r-4:r+4;
                hud.strokeText(badge,u,v+dy);
                hud.fillText(badge,u,v+dy);
            }
        }
    }
    // Playback only. Use the committed casualties, including shield blocks and
    // missile misfires, without reading from the simulation's random stream.
    function battle(cam,time) {
        if(!clash)return;
        const elapsed=(time-began)/1000;
        if(elapsed>1.32){clash=null;return;}
        const points=clash.district.map(i=>cam.screen(...keys[i],1));
        hud.save();
        hud.lineCap='round';
        for(let side=0;side<2;side++) {
            if(side===1&&(clash.blocked||clash.missile||clash.orbital)) continue;
            const dest=clash.missile&&clash.lost[0]?0:1-side;
            const [x,y]=points[dest];
            const [sx,sy]=clash.orbital?[x,-20]:points[side];
            const t=elapsed-.14*side;
            if(t>=0&&t<.52) {
                const arc=clash.missile?64:14;
                const path=f=>[sx+(x-sx)*f,sy+(y-sy)*f-arc*4*f*(1-f)];
                hud.strokeStyle=side?'#d5ffff':'#ffe293';
                hud.lineWidth=clash.orbital?5:2;
                hud.beginPath();hud.moveTo(...path(Math.max(0,t/.52-.14)));
                hud.lineTo(...path(t/.52));hud.stroke();
            }
            if(t<.52||(!clash.blocked&&!clash.lost[dest]))continue;
            const progress=Math.min(1,(t-.52)/.62);
            const r=10+progress*(clash.critical?45:30);
            hud.globalAlpha=1-progress;
            hud.lineWidth=3;
            hud.strokeStyle=clash.blocked?'#7cfbf2':'#ffb451';
            hud.beginPath();hud.arc(x,y,r,0,2*Math.PI);hud.stroke();
            hud.fillStyle=clash.blocked?'#ccffff':'#fff2bf';
            hud.font='bold 18px system-ui,sans-serif';
            hud.fillText(clash.blocked?'Shield':'−'+clash.lost[dest],x,y-r-7);
            hud.globalAlpha=1;
        }
        hud.restore();
    }
    function render(time) {
        frame=0;
        if(dead||!ready||!width||!height||!game||document.hidden||paused)return;
        try {
            const animate=!still&&!reduced.matches;
            if(dirty)paintGround();
            const cam=camera();
            gl.viewport(0,0,view.width,view.height);
            gl.enable(gl.DEPTH_TEST);
            gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
            gl.useProgram(sea.id);
            gl.uniformMatrix4fv(sea.camera,false,matrix);
            gl.uniform1f(sea.time,animate?time*.001:0);
            gl.bindTexture(gl.TEXTURE_2D,land);
            gl.bindVertexArray(null);
            gl.drawArrays(gl.TRIANGLES,0,3);
            gl.useProgram(city.id);
            gl.uniformMatrix4fv(city.camera,false,matrix);
            // Constant shadow depth means overlapping casters darken only once.
            gl.enable(gl.BLEND);
            gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);
            buildings(cam,true);
            gl.disable(gl.BLEND);
            buildings(cam,false);
            badges(cam);
            if(animate)battle(cam,time);
            dirty=false;
            if(animate)wake=setTimeout(schedule,clash?24:100);
        } catch(error) {fail(error);}
    }
    function schedule() {
        clearTimeout(wake);
        if(!dead&&!frame&&!document.hidden&&!paused)frame=requestAnimationFrame(render);
    }
    function setReduced(value) {
        still=!!value;
        if(still)clash=null;
        schedule();
    }
    function setPaused(value) {
        paused=!!value;
        if(paused) {
            clearTimeout(wake);
            cancelAnimationFrame(frame);
            frame=0;
            pointers.clear();
            tap=null;
        } else schedule();
    }
    function resize() {
        const rect=labels.getBoundingClientRect();
        width=rect.width;
        height=rect.height;
        if(!width||!height)return;
        dpr=Math.min(2.5,window.devicePixelRatio||1,Math.sqrt(1700000/(width*height)));
        for(const el of [view,labels]) {
            el.width=Math.round(width*dpr);
            el.height=Math.round(height*dpr);
        }
        schedule();
    }
    function pick(x,y) {
        let best=Infinity,hit=-1;
        for(const mark of marks) {
            const d=Math.hypot(mark.u-x,mark.v-y);
            if(d<=mark.r+5&&d<best) {best=d;hit=mark.i;}
        }
        if(hit>=0)return hit;
        const [a,b]=camera().world(x,y);
        ground.save();
        ground.resetTransform();
        const index=paths.findIndex(path=>ground.isPointInPath(path,a,b,'evenodd'));
        ground.restore();
        return index;
    }
    function change(factor) {
        if(!factor) {
            zoom=1; yaw=0; cx=middleX; cz=middleZ;
        } else {
            if(factor>1&&zoom===1&&keys[to]) [cx,cz]=keys[to];
            zoom=clamp(zoom*factor,1,8);
        }
        schedule();
    }
    function rotate(degrees) {
        yaw+=degrees*radians;
        schedule();
    }
    function gesture() {
        const [a,b=a]=pointers.values();
        const dx=b.x-a.x,dy=b.y-a.y;
        return {x:(a.x+b.x)/2,y:(a.y+b.y)/2,distance:Math.max(12,Math.hypot(dx,dy)),angle:Math.atan2(dy,dx)};
    }
    function point(e) {
        const r=labels.getBoundingClientRect();
        return {x:e.clientX-r.left,y:e.clientY-r.top};
    }
    labels.onpointerdown=e=>{
        labels.setPointerCapture(e.pointerId);
        const p=point(e);
        pointers.set(e.pointerId,p);
        tap=pointers.size===1?p:null;
    };
    labels.onpointermove=e=>{
        if(!pointers.has(e.pointerId))return;
        const p=point(e);
        if(tap&&Math.hypot(tap.x-p.x,tap.y-p.y)<6)return;
        tap=null;
        const before=gesture(), [x,z]=camera().world(before.x,before.y);
        pointers.set(e.pointerId,p);
        const after=gesture();
        zoom=clamp(zoom*after.distance/before.distance,1,8);
        if(pointers.size===2)yaw+=after.angle-before.angle;
        const [a,b]=camera().world(after.x,after.y);
        cx=clamp(cx+x-a,left,right);
        cz=clamp(cz+z-b,top,bottom);
        schedule();
    };
    labels.onpointerup=e=>{
        pointers.delete(e.pointerId);
        if(tap&&ready&&!paused)select(pick(tap.x,tap.y));
        tap=null;
    };
    labels.onpointercancel=labels.onlostpointercapture=e=>{
        if(pointers.delete(e.pointerId))tap=null;
    };
    async function initialize() {
        if(!gl||!ground||!hud)throw Error('This device does not support WebGL 2.');
        view.onwebglcontextlost=()=>fail(Error('3D context lost.'));
        resize();
        hud.fillStyle='#e3eee9';
        hud.textAlign='center';
        hud.font='bold 16px system-ui,sans-serif';
        hud.setTransform(dpr,0,0,dpr,0,0);
        hud.fillText('Loading '+board.city+'…',width/2,height/2);
        const [districts,[facilities,soldier,vehicle]]=await Promise.all([
            load(board.experimental?'PortMeridian':board.art),load('facilities')
        ]);
        if(dead)return;
        if(districts.length!==keys.length||facilities.length!==4)throw Error('Invalid city model');
        shaders();
        surface.width=surface.height=Math.min(2048,gl.getParameter(gl.MAX_TEXTURE_SIZE));
        land=texture(null,gl.CLAMP_TO_EDGE);
        scene=districts.map(([radius,parts])=>({radius,parts:parts.map(mesh)}));
        models=facilities.map(([radius,height,parts])=>({radius,height,parts:parts.map(mesh)}));
        infantry=[mesh(soldier)];
        tank=[mesh(vehicle)];
        if(gl.getError()!==gl.NO_ERROR)throw Error('City upload failed');
        ready=true;
        if(typeof ResizeObserver!=='undefined') {
            observer=new ResizeObserver(resize);
            observer.observe(labels);
        }
        window.addEventListener('resize',resize);
        document.addEventListener('visibilitychange',schedule);
        reduced.addEventListener('change',schedule);
        resize();
    }
    initialize().catch(fail);
    let previous='';
    function paint(state,source,focus,choices) {
        game=state;from=source;to=focus;targets=choices;
        const key=[from,to,...game.cells.map(c=>c.owner),...targets].join();
        if(previous!==key)dirty=true;
        previous=key;
        schedule();
    }
    function playClash(action) {
        if(!action||action.district[0]<0||still||reduced.matches)return;
        clash=action;began=performance.now();schedule();
    }
    return {change,rotate,paint,destroy,setReduced,setPaused,playClash};
}
