// Orthographic city view. Vertex positions, sites and district rings all share
// the desktop XZ plane, so changing the camera never changes a legal order.
function createCity(host, board, select, onFailure, inspect) {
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
    // Keep counters sharp even when the 3D buffer uses fewer pixels.
    const presets={
        low:{dpr:1.25,pixels:800000,shadow:768,sparks:10,idle:6},
        balanced:{dpr:2,pixels:1650000,shadow:1536,sparks:22,idle:10},
        high:{dpr:3,pixels:2900000,shadow:3072,sparks:42,idle:15}
    };
    const preference=(key,fallback)=>typeof prefs==='undefined'?fallback:prefs[key]??fallback;
    let vx=0,vz=0,lastDrag=0,coast=0,measured=0,sampleAt=0,frames=0;
    let duration=4940, glide=null, hold=0;
    let adaptive=false, saver=false, resolution=1, lastFrame=0, pressure=0;
    // Quintic easing has zero velocity and acceleration at both ends.
    function ease(u) {
        u=clamp(u,0,1);
        return u*u*u*(10+u*(6*u-15));
    }
    function advance(time) {
        if(coast){
            const delta=clamp(time-coast,0,50), decay=Math.exp(-delta/165);
            cx=clamp(cx+vx*165*(1-decay),left,right);
            cz=clamp(cz+vz*165*(1-decay),top,bottom);
            vx*=decay;vz*=decay;coast=Math.hypot(vx,vz)>.0004?time:0;
        }
        if(!glide)return;
        const u=still||reduced.matches?1:ease((time-glide.start)/glide.length);
        const [x,z,angle,factor]=glide.dest;
        cx=mix(glide.x,x,u);cz=mix(glide.z,z,u);
        yaw=mix(glide.angle,angle,u);
        zoom=glide.zoom*(factor/glide.zoom)**u;
        if(u>=1)glide=null;
    }
    function travel(x,z,angle,factor) {
        stopClash();
        const start=performance.now();
        coast=0;
        glide={start,x:cx,z:cz,angle:yaw,zoom,dest:[x,z,angle,factor],
            length:Math.min(1860,925+290*Math.abs(Math.log(factor/zoom))+155*Math.abs(angle-yaw))};
        advance(start);
        schedule();
    }
    let quality=presets.balanced,fps=60,nextFrame=0;
    let clash=null,began=0,frozen=0,visibleCamera;
    let sun,shadowMap,shadowBuffer,shadowSize=0,shadowKey='',maxTextureSize,fx;
    const flash=new Float32Array(8);
    const smooth=(a,b,t)=>{
        const f=clamp((t-a)/(b-a),0,1);
        return f*f*(3-2*f);
    };
    const mix=(a,b,t)=>a+(b-a)*t;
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
        reduced.removeEventListener('change',motionChange);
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
        // A height map in the sun's sheared XZ space. The camera can orbit
        // without regenerating static occluders. Hardware depth comparison
        // gives bilinear PCF, with a wider four-tap kernel on High.
        sun=program(`
            layout(location=0) in vec3 xyz;
            layout(location=2) in vec3 tags;
            uniform vec3 site;
            uniform int removeMask;
            void main(){
                vec3 p=xyz*(site.z/256.);
                vec2 uv=site.xy+p.xz+vec2(.52,-.38)*p.y;
                gl_Position=vec4(uv/120.,1.-p.y/32.,1.);
                if((int(tags.x)&removeMask)!=0)gl_Position=vec4(2.,2.,2.,1.);
            }`,`void main(){}`,['site','removeMask']);
        const lighting=`
            uniform highp sampler2DShadow depthMap;
            uniform float texel;
            uniform bool soft;
            uniform vec4 sources[2];
            uniform vec3 flare;
            float exposure(vec3 p,vec3 n){
                p+=n*(.66*240.*texel);
                vec3 st=vec3((p.xz+vec2(.52,-.38)*p.y)/240.+.5,1.-(p.y+.025)/64.);
                if(!soft)return texture(depthMap,st);
                vec3 d=vec3(.59*texel,.59*texel,0.);
                return .25*(texture(depthMap,st+d)+texture(depthMap,st-d)
                           +texture(depthMap,st+vec3(d.x,-d.y,0.))
                           +texture(depthMap,st+vec3(-d.x,d.y,0.)));
            }
            vec3 flashLight(vec3 p,vec3 n){
                float energy=0.;
                for(int j=0;j<2;j++){
                    if(sources[j].w<=0.)continue;
                    vec3 v=sources[j].xyz-p;
                    float d2=dot(v,v)+.01;
                    float facing=max(0.,dot(n,v)*inversesqrt(d2));
                    energy+=sources[j].w*(.25+.75*facing)/(1.+.21*d2);
                }
                return flare*energy;
            }
        `;
        const lights=['depthMap','texel','soft','sources[0]','flare'];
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
            uniform bool simple;
            ${lighting}
            out vec4 pixel;
            void main(){
                vec4 land=texture(board,world/240.+.5);
                vec2 p=world*.9;
                float swell=sin(p.x*.08+p.y*.23+time*.34);
                float a=sin(p.x*.29+p.y*.41+time*.7+swell);
                float b=sin(p.y*1.31+sin(p.x*.67+time)+time*1.7+swell);
                float c=simple?0.:sin(p.y*3.6+sin(p.x*1.37-time)+a*1.7+time*1.3);
                float glint=smoothstep(2.14,2.98,a+b+c);
                float light=.41+.09*swell+.08*a+.08*b+.06*c+.19*sin(.05*p.y+.034*p.x);
                vec3 water=mix(vec3(.025,.10,.16),vec3(.07,.29,.35),light);
                water+=vec3(.24,.41,.42)*glint*.48;
                if(!simple&&land.a<.98){
                    vec4 coast=texture(board,(world+vec2(.44*b,-2.7+.55*c))/240.+.5);
                    water=mix(water,coast.rgb,coast.a*(.16+.07*c));
                    water+=vec3(.32,.61,.65)*coast.a*smoothstep(.66,1.,b)*.42;
                }
                vec3 p3=vec3(world.x,0.,world.y);
                vec3 n=vec3(0.,1.,0.);
                vec3 base=mix(water,land.rgb,land.a);
                base*=mix(vec3(.48,.56,.66),vec3(1.),exposure(p3,n));
                pixel=vec4(base+flashLight(p3,n),1.);
            }`,['camera','time','simple',...lights]);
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
            uniform float fall;
            out vec3 n,world;
            out vec2 tex;
            flat out vec2 lot;
            void main(){
                mat2 turn=mat2(facing.y,-facing.x,facing.x,facing.y);
                world=xyz*(site.z/256.);
                n=normal;
                if(fall>0.){
                    mat2 down=mat2(cos(fall),-sin(fall),sin(fall),cos(fall));
                    world.yz=down*world.yz;
                    n.yz=down*n.yz;
                }
                world.xz=turn*world.xz+site.xy;
                n.xz=turn*n.xz;
                tex=uv/8192.;
                lot=tags.yz;
                if(shadow)world.xz+=vec2(.52,-.38)*world.y;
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
            uniform vec3 eye;
            ${lighting}
            out vec4 pixel;
            void main(){
                if(shadow){pixel=vec4(.018,.049,.089,.46);return;}
                vec3 normal=normalize(n);
                vec3 dir=normalize(vec3(-.52,1.,.38));
                float sun=max(0.,dot(normal,dir))*exposure(world,normal);
                vec3 stone=mix(vec3(.65,.62,.55),vec3(.96,.89,.73),fract(lot.x*.137));
                vec3 albedo=mix(stone,tint,.31);
                float sparkle=0.,specular=.036;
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
                    vec2 seam=abs(fract(world.xz*1.36+lot.x)-.5);
                    roof*=1.-.19*detail*smoothstep(.39,.5,max(seam.x,seam.y));
                    albedo=mix(roof,tint,.37);
                } else {
                    float x=dot(world.xz,vec2(normal.z,-normal.x));
                    vec2 bay=fract(vec2(x*2.6+lot.x*.57,world.y*2.3));
                    vec2 edge=smoothstep(vec2(.22,.16),vec2(.32,.26),abs(bay-.5));
                    float glass=(1.-max(edge.x,edge.y))*detail*.86;
                    float horizon=smoothstep(-.3,.55,reflect(-eye,normal).y+.1*world.y);
                    vec3 pane=mix(vec3(.04,.13,.22),vec3(.34,.56,.68),horizon);
                    albedo=mix(albedo,pane,glass);
                    specular+=glass*.45;
                    sparkle=glass*step(.86,fract(floor(x*2.6)*.37+floor(world.y*2.3)*.57));
                }
                float sky=clamp(.48+.52*normal.y,0.,1.);
                vec3 ambient=mix(vec3(.40,.32,.28),vec3(.48,.61,.79),sky);
                vec3 light=ambient+sun*vec3(.83,.72,.51);
                float ao=.66+.34*smoothstep(-.08,.94,world.y);
                float spec=pow(max(dot(normal,normalize(eye+dir)),0.),28.)*specular*sun;
                vec3 lit=albedo*light*ao+sparkle*vec3(.82,.60,.21)+vec3(spec);
                pixel=vec4(lit+flashLight(world,normal)*(.38+albedo),1.);
            }`,['camera','shadow','site','removeMask','tint','facility','detail','facing','eye','fall',...lights]);
        particleShader();
    }
    function setLighting(shader) {
        gl.uniform1i(shader.depthMap,1);
        gl.uniform1f(shader.texel,1/shadowSize);
        gl.uniform1i(shader.soft,quality===presets.high);
        gl.uniform4fv(shader['sources[0]'],flash);
        if(clash?.blocked)gl.uniform3f(shader.flare,.14,.88,1.);
        else gl.uniform3f(shader.flare,1.,.40,.09);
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
    const fighting=i=>clash&&clash.district.includes(i);
    // A failed launch leaves its original base standing until detonation.
    const siteType=i=>clash?.base&&i===clash.district[0]?clash.base:facility(i);
    const garrison=i=>!siteType(i)&&(fighting(i)||(zoom>=2.2&&game.cells[i].troops>0));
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

    // Derive the fly-in from the player's view. Never overwrite that view,
    // even if the animation is interrupted by a new order or touch gesture.
    function camera(t=0) {
        const follow=clash?ease(t/.67)*(1-ease((t-1.22)/.68)):0;
        const angle=yaw+follow*mix(-.024,.047,ease((t-.13)/1.59));
        const c=Math.cos(angle),s=Math.sin(angle);
        const tilt=mix(.85-.30*clamp((zoom-1)/3,0,1),.60,follow),rise=Math.sqrt(1-tilt*tilt);
        const sx=(right-left)*Math.abs(c)+(bottom-top)*Math.abs(s);
        const sz=(right-left)*Math.abs(s)+(bottom-top)*Math.abs(c);
        let scale=zoom*Math.min(width/(sx+9),height/(sz*.85+12));
        let x0=cx,z0=cz;
        if(follow) {
            const [[x,z],[a,b]]=clash.district.map(i=>keys[i]);
            const dx=Math.abs(c*(a-x)-s*(b-z)),dz=Math.abs(s*(a-x)+c*(b-z));
            const fit=Math.min(width/(dx+16),height/(tilt*dz+17));
            // Interpolate perspective in screen space so distant fights pan
            // into frame before magnification increases.
            const ratio=mix(.81,.90,ease((t-.52)/.78))*fit/scale;
            const progress=Math.abs(1-ratio)<.00001?follow:(1-ratio**(-follow))/(1-1/ratio);
            scale*=ratio**follow;
            x0=mix(cx,(x+a)/2,progress);
            z0=mix(cz,(z+b)/2,progress);
        }
        const ax=scale*2/width,ay=scale*2/height;
        const rx=c*x0-s*z0,rz=s*x0+c*z0;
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
            return [x0+c*u+s*v,z0-s*u+c*v];
        }
        return {screen,world,scale,tilt,follow,eye:[s*rise,tilt,c*rise]};
    }
    function draw(shader,parts,mask,x,z,size) {
        gl.uniform3f(shader.site,x,z,size);
        gl.uniform1i(shader.removeMask,mask);
        for(const part of parts) {
            gl.bindVertexArray(part.vao);
            gl.drawElements(gl.TRIANGLES,part.count,gl.UNSIGNED_SHORT,0);
        }
    }
    function sites(cam,shader) {
        const lit=shader===city;
        if(lit) {
            gl.uniform1i(city.shadow,0);
            gl.uniform1f(city.fall,0);
            gl.uniform2f(city.facing,0,1);
        }
        scene.forEach((group,i)=>{
            const [x,z]=keys[i],type=siteType(i);
            if(lit) {
                const [u,v]=cam.screen(x,z),r=cam.scale*group.extent;
                if(u< -r||u>width+r||v< -r||v>height+r)return;
                tint(color(i));
                gl.uniform1i(city.facility,0);
            }
            draw(shader,group.parts,type?1<<(type-1):garrison(i)?16:0,0,0,1);
            if(type) {
                const model=models[type-1];
                if(lit) {
                    const tex=material(type);
                    gl.uniform1i(city.facility,!!tex);
                    if(tex)gl.bindTexture(gl.TEXTURE_2D,tex);
                }
                draw(shader,model.parts,0,x,z,Math.min(1,.8*group.radius/model.radius));
            }
        });
    }
    function shadows(cam) {
        const size=Math.min(quality.shadow,maxTextureSize);
        const key=scene.map((_,i)=>siteType(i)||(garrison(i)?5:0)).join('');
        if(shadowSize===size&&key===shadowKey)return;
        gl.activeTexture(gl.TEXTURE1);
        if(!shadowMap) {
            shadowMap=gl.createTexture();
            shadowBuffer=gl.createFramebuffer();
            gl.bindTexture(gl.TEXTURE_2D,shadowMap);
            for(const [param,value] of [
                [gl.TEXTURE_MIN_FILTER,gl.LINEAR],[gl.TEXTURE_MAG_FILTER,gl.LINEAR],
                [gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE],[gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE],
                [gl.TEXTURE_COMPARE_MODE,gl.COMPARE_REF_TO_TEXTURE],[gl.TEXTURE_COMPARE_FUNC,gl.LEQUAL]
            ])gl.texParameteri(gl.TEXTURE_2D,param,value);
        }
        gl.bindFramebuffer(gl.FRAMEBUFFER,shadowBuffer);
        if(size!==shadowSize) {
            gl.texImage2D(gl.TEXTURE_2D,0,gl.DEPTH_COMPONENT16,size,size,0,
                          gl.DEPTH_COMPONENT,gl.UNSIGNED_SHORT,null);
            gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.DEPTH_ATTACHMENT,gl.TEXTURE_2D,shadowMap,0);
            gl.drawBuffers([gl.NONE]);
            gl.readBuffer(gl.NONE);
            if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)
                throw Error('Shadow map is incomplete');
            shadowSize=size;
        }
        gl.viewport(0,0,size,size);
        gl.clear(gl.DEPTH_BUFFER_BIT);
        gl.useProgram(sun.id);
        sites(cam,sun);
        gl.bindFramebuffer(gl.FRAMEBUFFER,null);
        gl.activeTexture(gl.TEXTURE0);
        shadowKey=key;
    }
    function tint(rgb) {
        gl.uniform3f(city.tint,(rgb>>16)/255,((rgb>>8)&255)/255,(rgb&255)/255);
    }
    function units(cam,t,shadow) {
        gl.uniform1i(city.shadow,shadow);
        gl.uniform1i(city.facility,0);
        scene.forEach((group,i)=>{
            if(!garrison(i))return;
            const [x,z]=keys[i], [u,v]=cam.screen(x,z);
            const radius=cam.scale*4;
            if(u< -radius||u>width+radius||v< -radius||v>height+radius)return;
            const side=clash?.district.indexOf(i)??-1;
            const engaged=side>=0&&t<1.48;
            const target=engaged?clash.district[1-side]:i===from?to:i===to?from:-1;
            const angle=keys[target]?Math.atan2(keys[target][0]-x,keys[target][1]-z):i*.717;
            const sn=Math.sin(angle),cs=Math.cos(angle),scale=Math.min(1,.8*group.radius/2.5);
            gl.uniform2f(city.facing,sn,cs);
            tint(engaged?clash.colors[side]:color(i));
            const troops=engaged?clash.strength[side]:game.cells[i].troops;
            const armor=troops>=5;
            const losses=engaged?clash.lost[side]:0;
            const hit=engaged?t-impact(side):0;
            const firing=engaged&&!clash.missile&&(!side||!clash.blocked);
            const recoil=firing&&t>=launch(side) ? .24*(1-smooth(0,.14,t-launch(side))) : 0;
            if(armor) {
                gl.uniform1f(city.fall,0);
                const wreck=troops-losses<5?smooth(.02,.48,hit):0;
                if(wreck<1)draw(city,tank,0,x-sn*recoil,z-cs*recoil,scale*1.52*(1-wreck));
            }
            const count=Math.min(armor?troops-5:troops,4);
            for(let j=0;j<count;j++){
                const lost=j>=count-losses;
                const fall=lost?smooth(.025,.35,hit):0;
                if(lost&&hit>.48)continue;
                gl.uniform1f(city.fall,1.45*fall);
                const offset=scale*(count===1&&!armor?0:(j%2?1:-1)*(armor?1.42:.62));
                const advance=firing ? .58*smooth(.16,.6,t)*(1-smooth(1,1.46,t))-.45*recoil : 0;
                const depth=scale*((count<=2?0:j<2?.55:-.65)+advance);
                draw(city,infantry,0,x+cs*offset+sn*depth,z-sn*offset+cs*depth,scale*1.35);
            }
        });
    }
    function conditions(cam,time,animate){
        const weather=preference('weather',0);
        const tick=animate?time/1000:0;
        if(weather){
            const sky=hud.createLinearGradient(0,0,0,height);
            const sun=.5+.5*Math.sin(tick*.021);
            sky.addColorStop(0,weather===2?'#25335977':weather===3?'#c4e1e78c':'rgba(255,181,99,'+(.23*sun)+')');
            sky.addColorStop(1,weather===2?'#0b26334f':weather===3?'#7198a520':'rgba(14,34,69,'+(.2*(1-sun))+')');
            hud.fillStyle=sky;hud.fillRect(0,0,width,height);
            if(weather===2&&animate){
                hud.strokeStyle='#d4edf66e';hud.lineWidth=.8;hud.beginPath();
                for(let j=0;j<90;j++){
                    const u=(j*134.7+tick*45)%width,v=(j*61.7+tick*(233+j))%height;
                    hud.moveTo(u,v);hud.lineTo(u+2,v+10);
                }
                hud.stroke();
                if(tick%17>16.71&&!saver){
                    hud.fillStyle='rgba(214,244,255,'+(.22*Math.sin((17-tick%17)*10))+')';
                    hud.fillRect(0,0,width,height);
                }
            }
        }
        for(let i=0;i<keys.length;++i){
            const cell=game.cells[i];
            if(!cell.damage)continue;
            const [x,z]=keys[i],r=clamp(cam.scale*.62,1,15);
            for(let j=0;j<Math.min(4,cell.damage);j++){
                const [u,v]=cam.screen(x+Math.cos(i+j*3)*3.5,z+Math.sin(i+j*3)*3.5);
                hud.fillStyle='#140f0ade';hud.strokeStyle='#a18364a8';
                hud.beginPath();hud.ellipse(u,v,r,r*cam.tilt,0,0,Math.PI*2);hud.fill();hud.stroke();
                if(!j&&cell.wrecks){
                    hud.fillStyle='#ee8135';hud.fillRect(u-r*.5,v-r,r,r*(1+.28*Math.sin(tick*8+i)));
                    for(let q=0;q<4;++q){
                        const f=(tick*.3+q/4+i*.11)%1;
                        hud.fillStyle='rgba(40,46,53,'+.62*(1-f)+')';
                        hud.beginPath();hud.arc(u+r*f*1.6,v-r*(1+f*5),r*(.7+f),0,Math.PI*2);hud.fill();
                    }
                }
            }
        }
        if(preference('metrics',false)){
            if(++frames&&time-sampleAt>800){measured=Math.round(1000*frames/(time-sampleAt));frames=0;sampleAt=time;}
            hud.save();hud.fillStyle='#061520df';hud.fillRect(8,8,225,26);
            hud.fillStyle='#a9efd3';hud.textAlign='left';hud.font='bold 12px monospace';
            hud.fillText(measured+' FPS / '+fps+' · '+Math.round(resolution*100)+'% · '+(window.thermalLabel||'No sensor'),15,21);
            hud.restore();
        }
    }
    function badges(cam,time,animate) {
        hud.setTransform(dpr,0,0,dpr,0,0);
        hud.clearRect(0,0,width,height);
        conditions(cam,time,animate);
        hud.textAlign='center';
        hud.textBaseline='middle';
        const size=clamp(cam.scale*4.5,8,15);
        hud.save();
        marks=keys.map(([x,z],i)=>{
            const [u,v]=cam.screen(x,z),type=siteType(i),p=owner(i);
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
            hud.globalAlpha=1-cam.follow*(fighting(i)?.15:.70);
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
            hud.fillText(game.cells[i].hidden?'?':game.cells[i].troops||'·',u,v+.3,1.7*r);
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
        hud.restore();
    }
    // Billboards have world positions, so a street or rooftop occludes the
    // fire behind it. Smoke and luminous particles use separate blend modes.
    const sprites=new Float32Array(256*11);
    let spriteCount=0,spriteBuffer,spriteArray;
    function particleShader() {
        fx=program(`
            layout(location=0) in vec3 center;
            layout(location=1) in vec3 trail;
            layout(location=2) in float radius;
            layout(location=3) in vec4 rgba;
            uniform mat4 camera;
            uniform vec2 unit;
            out vec2 uv;
            out vec4 color;
            void main(){
                uv=vec2(gl_VertexID%2,gl_VertexID/2)*2.-1.;
                vec4 p=camera*vec4(center,1.);
                vec2 along=(camera*vec4(trail,0.)).xy/unit;
                vec2 axis=length(along)>.001?normalize(along):vec2(1.,0.);
                vec2 side=vec2(-axis.y,axis.x);
                p.xy+=unit*((along+axis*radius)*uv.x+side*radius*uv.y);
                gl_Position=p;
                color=rgba;
            }`,`
            in vec2 uv;
            in vec4 color;
            out vec4 pixel;
            void main(){
                float r=dot(uv,uv);
                float mask=max(0.,1.-r);
                pixel=vec4(color.rgb,color.a*mask*mask);
            }`,['camera','unit']);
        spriteArray=gl.createVertexArray();
        gl.bindVertexArray(spriteArray);
        spriteBuffer=gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER,spriteBuffer);
        gl.bufferData(gl.ARRAY_BUFFER,sprites.byteLength,gl.DYNAMIC_DRAW);
        for(const [i,n,offset] of [[0,3,0],[1,3,3],[2,1,6],[3,4,7]]) {
            gl.vertexAttribPointer(i,n,gl.FLOAT,false,44,offset*4);
            gl.enableVertexAttribArray(i);
            gl.vertexAttribDivisor(i,1);
        }
        gl.bindVertexArray(null);
    }
    function sprite(x,y,z,radius,r,g,b,a,dx=0,dy=0,dz=0) {
        if(a<=0)return;
        sprites.set([x,y,z,dx,dy,dz,radius,r,g,b,a],spriteCount++*11);
    }
    function emit(count,first=0,additive=false) {
        if(!count)return;
        gl.blendFunc(gl.SRC_ALPHA,additive?gl.ONE:gl.ONE_MINUS_SRC_ALPHA);
        gl.bindBuffer(gl.ARRAY_BUFFER,spriteBuffer);
        gl.bufferSubData(gl.ARRAY_BUFFER,0,sprites,first*11,count*11);
        gl.drawArraysInstanced(gl.TRIANGLE_STRIP,0,4,count);
    }
    const launch=i=>.51+i*.10;
    const impact=i=>i ? .90 : 1.00;
    function heightAt(i) {
        const type=siteType(i);
        if(!type)return .78;
        const model=models[type-1];
        return Math.min(1,.8*scene[i].radius/model.radius)*model.height*.60;
    }
    // Only a committed loss, intercepted round or failed launch gets a burst.
    // Missile malfunctions can destroy a base even with no troop loss.
    const hit=i=>clash.lost[i]||(i===1?clash.blocked:clash.misfire);
    function flashes(t) {
        flash.fill(0);
        if(!clash)return;
        for(let i=0;i<2;++i) {
            const d=t-impact(i);
            if(!hit(i)||d<0||d>.65)continue;
            const id=clash.district[i], [x,z]=keys[id];
            const power=clash.critical?1.55:1.04;
            const heat=.75*(1-smooth(.03,.29,d))+.25*(1-smooth(.03,.65,d));
            flash.set([x,heightAt(id)+.9+2.1*d,z,power*heat],4*i);
        }
    }
    function projectile(side,t) {
        if(side&&(clash.blocked||clash.missile))return;
        const target=clash.misfire?0:1-side;
        const air=clash.orbital&&!side;
        const start=clash.missile ? .38 : launch(side);
        const f=(t-start)/(impact(target)-start);
        if(f<0||f>=1)return;
        const src=clash.district[side],dest=clash.district[target];
        const [x,z]=keys[dest], [a,b]=air?keys[dest]:keys[src];
        const fromHeight=air?24:heightAt(src), toHeight=heightAt(dest);
        const arc=clash.missile?7:air?0:2.3;
        const tone=air?[.25,.86,1.8]:side?[.44,1.1,1.5]:[1.7,.77,.22];
        const y=u=>mix(fromHeight,toHeight,u)+arc*4*u*(1-u);
        const trail=air ? .8 : clash.missile ? .17 : .13;
        const tail=Math.max(0,f-trail),mid=(f+tail)/2;
        sprite(mix(a,x,mid),y(mid),mix(b,z,mid),air ? .48 : .20,...tone,1,
               (x-a)*(f-tail)/2,(y(f)-y(tail))/2,(z-b)*(f-tail)/2);
        sprite(mix(a,x,f),y(f),mix(b,z,f),clash.missile||air?1.22:.58,...tone,1.4);
        if(!air)sprite(a,fromHeight,b,1.75,...tone,1-smooth(.05,.44,f));
    }
    function particles(cam,t) {
        spriteCount=0;
        for(let i=0;i<2;++i) {
            const d=t-impact(i);
            if(!hit(i)||d<0||d>.77||clash.blocked)continue;
            const id=clash.district[i], [x,z]=keys[id],y=heightAt(id);
            for(let j=0;j<quality.sparks/2;++j) {
                const a=j*2.4,w=.4+(1.6+1.75*(j%5)/4)*d;
                const lift=(2+4*(j%7)/6)*d;
                const ember=1-smooth(.07,.32,d);
                sprite(x+Math.cos(a)*w+d,y+.4+lift,z+Math.sin(a)*w,
                       .8+1.86*d,.16+.74*ember,.18+.14*ember,.21-.19*ember,
                       .83*(1-smooth(.26,.76,d)));
            }
        }
        const smoke=spriteCount;
        projectile(0,t);
        projectile(1,t);
        for(let i=0;i<2;++i) {
            const d=t-impact(i);
            if(!hit(i)||d<0||d>.65)continue;
            const id=clash.district[i], [x,z]=keys[id],y=heightAt(id);
            const power=clash.critical?1.4:1;
            const tone=clash.blocked?[.22,.9,1.55]:[1.45,.61,.13];
            const fire=1-smooth(.02,.34,d);
            sprite(x,y+.75+2*d,z,4.35*power,...tone,.38*fire);
            sprite(x,y+.5+2*d,z,1.70*power,1.42,1.07,.40,.80*fire);
            if(quality!==presets.low&&d<.36){
                const r=power*(.32+8*d);
                for(let k=0;k<18;k++){
                    const a=k*2*Math.PI/18;
                    sprite(x+Math.cos(a)*r,y+.16,z+Math.sin(a)*r,.55,...tone,.32*(1-d/.36));
                }
            }
            for(let j=0;j<quality.sparks;++j) {
                const a=j*2.39996,life=.32+.29*(j%11)/10;
                if(d>life)continue;
                const speed=power*(6+9*(j%7)/6),vx=Math.cos(a)*speed,vz=Math.sin(a)*speed;
                const vy=3+8*(j%13)/12;
                const heat=1-smooth(.08,life,d);
                const h=y+(vy-13*d)*d;
                if(h<=0)continue;
                sprite(x+vx*d,h,z+vz*d,.1+.12*(j%3),...tone,heat,
                       vx*.035,(vy-26*d)*.035,vz*.035);
                // Extra sparks change density but keep the fireball's energy stable.
                if(j%3===0)sprite(x+vx*d*.47,y+vy*d*.62,z+vz*d*.47,.97,...tone,
                                  fire*Math.min(.58,11/quality.sparks));
            }
        }
        if(!spriteCount)return;
        gl.useProgram(fx.id);
        gl.uniformMatrix4fv(fx.camera,false,matrix);
        gl.uniform2f(fx.unit,2*cam.scale/width,2*cam.scale/height);
        gl.bindVertexArray(spriteArray);
        gl.depthMask(false);
        gl.enable(gl.BLEND);
        emit(smoke);
        emit(spriteCount-smoke,smoke,true);
        gl.disable(gl.BLEND);
        gl.depthMask(true);
    }
    function battleLabels(cam,t) {
        hud.save();
        for(let i=0;i<2;++i) {
            const d=t-impact(i);
            if(!hit(i)||d<0||d>.70)continue;
            const id=clash.district[i], [x,z]=keys[id], [u,v]=cam.screen(x,z,heightAt(id));
            const radius=clamp(cam.scale,8,24)*(1.45+2.72*smooth(0,.43,d));
            hud.lineWidth=2;
            hud.strokeStyle=clash.blocked?'#9cffff':'#ffbd59';
            hud.globalAlpha=1-smooth(.05,.45,d);
            hud.beginPath();
            hud.ellipse(u,v,radius,radius*(clash.blocked?1:cam.tilt),0,0,2*Math.PI);
            hud.stroke();
            const label=clash.blocked?'Shield':clash.misfire?'Misfire':'−'+clash.lost[i];
            const top=Math.max(16,v-27-42*d);
            hud.globalAlpha=1-smooth(.39,.69,d);
            hud.lineWidth=4;
            hud.strokeStyle='#111923';
            hud.fillStyle=clash.blocked?'#ccffff':'#fff2bf';
            hud.font='bold 18px system-ui,sans-serif';
            hud.strokeText(label,u,top);
            hud.fillText(label,u,top);
        }
        hud.restore();
    }
    function render(time) {
        frame=0;
        if(dead||!ready||!width||!height||!game||document.hidden||paused)return;
        try {
            const animate=!still&&!reduced.matches;
            if(animate&&time<nextFrame-.6) {schedule();return;}
            const step=1000/fps;
            nextFrame=animate?(nextFrame>time-step?nextFrame:time)+step:0;
            // Sample only continuous motion. Ignore idle gaps, paused frames and background tabs.
            if(adaptive&&lastFrame&&(clash||glide)){
                const delta=time-lastFrame;
                pressure=clamp(pressure+(delta>1.32*step?2:delta<=1.1*step?-1:0),-60,20);
                if(pressure>=20||pressure<=-60){
                    const next=clamp(resolution+(pressure>0?-.1:.05),.6,1);
                    if(next!==resolution){resolution=next;resize();}
                    pressure=0;
                }
            }
            lastFrame=clash||glide?time:0;
            advance(time);
            const t=clash?Math.max(0,(time-began)*1.9/duration):0;
            if(!animate||t>=1.9)clash=null;
            if(clash?.base&&t>=impact(0))clash.base=0;
            if(dirty)paintGround();
            const cam=visibleCamera=camera(t);
            gl.enable(gl.DEPTH_TEST);
            shadows(cam);
            flashes(t);
            gl.viewport(0,0,view.width,view.height);
            gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
            gl.useProgram(sea.id);
            setLighting(sea);
            gl.uniformMatrix4fv(sea.camera,false,matrix);
            gl.uniform1f(sea.time,animate?time*.001:0);
            gl.uniform1i(sea.simple,quality===presets.low);
            gl.bindTexture(gl.TEXTURE_2D,land);
            gl.bindVertexArray(null);
            gl.drawArrays(gl.TRIANGLES,0,3);
            gl.useProgram(city.id);
            setLighting(city);
            gl.uniform3fv(city.eye,cam.eye);
            gl.uniform1f(city.detail,quality===presets.low?0:clamp((cam.scale*dpr-3)/8,.18,1));
            gl.uniformMatrix4fv(city.camera,false,matrix);
            // Moving units cast cheap planar shadows without invalidating
            // the city's static depth map. Overlapping silhouettes blend once.
            gl.enable(gl.BLEND);
            gl.blendFunc(gl.SRC_ALPHA,gl.ONE_MINUS_SRC_ALPHA);
            units(cam,t,true);
            gl.disable(gl.BLEND);
            sites(cam,city);
            units(cam,t,false);
            if(clash)particles(cam,t);
            badges(cam,time,animate);
            if(clash)battleLabels(cam,t);
            dirty=false;
            if(clash||glide||coast||pointers.size)schedule();
            else if(animate)wake=setTimeout(schedule,saver?500:1000/quality.idle);
        } catch(error) {fail(error);}
    }
    function schedule() {
        clearTimeout(wake);
        if(!dead&&!frame&&!document.hidden&&!paused)frame=requestAnimationFrame(render);
    }
    function motionChange() {
        if(still||reduced.matches){coast=0;stopClash();}
        schedule();
    }
    function setReduced(value) {
        still=!!value;
        motionChange();
    }
    function setPaused(value) {
        if(paused===!!value)return;
        paused=!!value;
        if(paused) {
            frozen=performance.now();
            clearTimeout(wake);
            cancelAnimationFrame(frame);
            frame=0;
            pointers.clear();coast=0;
            tap=null;
        } else {
            lastFrame=0;
            if(glide)glide.start+=performance.now()-frozen;
            if(clash)began+=performance.now()-frozen;
            schedule();
        }
    }
    function setGraphics(name,rate,automatic=false,save=false,slow=false) {
        adaptive=automatic;saver=save;
        lastFrame=pressure=0;resolution=1;
        if(saver){name='low';rate=30;}
        const next=slow?6650:4940;
        if(clash){
            const now=paused?frozen:performance.now();
            began=now-(now-began)*next/duration;
        }
        duration=next;
        quality=Object.hasOwn(presets,name)?presets[name]:presets.balanced;
        fps=[30,60,120].includes(Number(rate))?Number(rate):60;
        nextFrame=0;
        resize();
    }
    function resize() {
        const rect=labels.getBoundingClientRect();
        width=rect.width;
        height=rect.height;
        if(!width||!height)return;
        const ratio=window.devicePixelRatio||1;
        const budget=(cap,pixels)=>Math.min(cap,ratio,Math.sqrt(pixels/(width*height)));
        dpr=budget(2.5,1700000);
        const sceneRatio=budget(quality.dpr,quality.pixels)*resolution;
        for(const [el,r] of [[view,sceneRatio],[labels,dpr]]) {
            const w=Math.round(width*r),h=Math.round(height*r);
            if(el.width!==w)el.width=w;
            if(el.height!==h)el.height=h;
        }
        schedule();
    }
    function pick(x,y) {
        let best=Infinity,hit=-1;
        for(const mark of marks) {
            const d=Math.hypot(mark.u-x,mark.v-y);
            if(d<=Math.max(20,mark.r+6)&&d<best) {best=d;hit=mark.i;}
        }
        if(hit>=0)return hit;
        const [a,b]=(visibleCamera||camera()).world(x,y);
        ground.save();
        ground.resetTransform();
        const index=paths.findIndex(path=>ground.isPointInPath(path,a,b,'evenodd'));
        ground.restore();
        return index;
    }
    function change(factor) {
        let [x,z,angle,level]=glide?.dest||[cx,cz,yaw,zoom];
        if(!factor) return travel(middleX,middleZ,Math.round(yaw/(2*Math.PI))*2*Math.PI,1);
        if(factor>1&&level===1&&keys[to]) [x,z]=keys[to];
        travel(x,z,angle,clamp(level*factor,1,8));
    }
    function rotate(degrees) {
        const [x,z,angle,level]=glide?.dest||[cx,cz,yaw,zoom];
        travel(x,z,angle+degrees*radians,level);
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
        glide=null;coast=vx=vz=0;lastDrag=e.timeStamp;
        const p=point(e);
        // Capture the district under the finger before restoring the view.
        if(clash) {
            p.hit=pick(p.x,p.y);
            stopClash();
        }
        pointers.set(e.pointerId,p);
        tap=pointers.size===1?p:null;
        clearTimeout(hold);
        if(tap&&inspect)hold=setTimeout(()=>{
            if(tap!==p||!ready||dead||paused)return;
            tap=null;
            inspect(p.hit??pick(p.x,p.y));
        },480);
    };
    labels.onpointermove=e=>{
        if(!pointers.has(e.pointerId))return;
        const p=point(e);
        if(tap&&Math.hypot(tap.x-p.x,tap.y-p.y)<6)return;
        tap=null;
        const before=gesture(), [x,z]=camera().world(before.x,before.y);
        pointers.set(e.pointerId,p);
        const after=gesture();
        const gain=clamp(preference('sensitivity',65)/100,.3,1);
        zoom=clamp(zoom*(after.distance/before.distance)**gain,1,8);
        if(pointers.size===2){
            const delta=after.angle-before.angle;
            yaw+=Math.atan2(Math.sin(delta),Math.cos(delta))*gain;
        }
        const [a,b]=camera().world(after.x,after.y);
        const elapsed=clamp(e.timeStamp-lastDrag,5,80);
        const dx=(x-a)*gain,dz=(z-b)*gain;
        vx=mix(vx,clamp(dx/elapsed,-.10,.10),.35);
        vz=mix(vz,clamp(dz/elapsed,-.10,.10),.35);
        lastDrag=e.timeStamp;
        cx=clamp(cx+dx,left,right);
        cz=clamp(cz+dz,top,bottom);
        schedule();
    };
    labels.onpointerup=e=>{
        pointers.delete(e.pointerId);
        if(!pointers.size&&!tap&&!paused&&!reduced.matches&&!still&&preference('momentum',true)
           &&e.timeStamp-lastDrag<75&&Math.hypot(vx,vz)>.004){
            coast=performance.now();schedule();
        }
        if(tap&&ready&&!paused)select(tap.hit??pick(tap.x,tap.y));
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
            load(board.art||board.city.replaceAll(' ','')),load('facilities')
        ]);
        if(dead)return;
        if(districts.length!==keys.length||facilities.length!==4)throw Error('Invalid city model');
        shaders();
        maxTextureSize=gl.getParameter(gl.MAX_TEXTURE_SIZE);
        surface.width=surface.height=Math.min(2048,maxTextureSize);
        land=texture(null,gl.CLAMP_TO_EDGE);
        scene=districts.map(([radius,parts],i)=>{
            const [x,z]=keys[i];
            // Include spires and large facilities at the edge of the viewport.
            const extent=Math.max(32,...board.districts[i].contours.flat().map(
                ([u,v])=>Math.hypot(x-u,z-v)+16));
            const extra=window.hdCities?.[board.city]?.[i];
            return {radius,extent,parts:(extra?[...parts,extra]:parts).map(mesh)};
        });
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
        reduced.addEventListener('change',motionChange);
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
    function stopClash() {
        if(!clash)return;
        clash=null;
        schedule();
    }
    function clashRemaining() {
        return clash?Math.max(0,duration-((paused?frozen:performance.now())-began)):0;
    }
    function playClash(action,before=game) {
        stopClash();
        if(!action||!game||dead||still||reduced.matches||pointers.size||action.district.some(i=>game.cells[i]?.hidden)||
           !keys[action.district[0]]||!keys[action.district[1]])return 0;
        const units=action.district.map(i=>before.cells[i]);
        const src=action.district[0];
        const base=action.missile&&!facility(src)?units[0].facility:0;
        glide=null;
        clash={...action,base,
            colors:units.map(c=>before.players[c.owner]?.color??0x54717a),
            strength:units.map(c=>c.troops),
            misfire:action.missile&&(action.lost[0]||base)};
        began=paused?frozen:performance.now();
        schedule();
        return duration;
    }
    return {change,rotate,paint,destroy,setReduced,setPaused,setGraphics,playClash,stopClash,clashRemaining};
}
