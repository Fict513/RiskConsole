// Run python mobile/city.py, then node mobile/test-city.cjs with Playwright.
// This harness only touches build/mobile/citytest, never the staged app/save.
const {chromium} = require('playwright');
const {pathToFileURL}=require('node:url');
const fs=require('node:fs');
const path=require('node:path');
const assert=require('node:assert/strict');
const root=path.resolve(__dirname,'..');
const temp=path.join(root,'build/mobile/citytest');
const fixture=path.join(temp,'test.html');
const boards=fs.readFileSync(path.join(root,'build/boards/boards.json'),'utf8');
fs.copyFileSync(path.join(__dirname,'web/city.js'),path.join(temp,'city.js'));
fs.writeFileSync(path.join(temp,'maps.js'),'const maps='+boards+';');
fs.writeFileSync(fixture,'<!doctype html><meta charset="utf-8"><style>body{margin:0;background:#091820;color:white}#map{position:relative;height:100vh}aside{position:absolute;bottom:8px}</style><div id="map"><aside>Controls</aside></div><script src="maps.js"></script><script src="city.js"></script>');

(async()=>{
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM_PATH,
        args:['--use-angle=swiftshader','--enable-unsafe-swiftshader']});
    try {
        const page=await browser.newPage({viewport:{width:420,height:484},deviceScaleFactor:2,reducedMotion:'reduce'});
        const errors=[];
        page.on('pageerror',e=>errors.push(e.message));
        page.on('console',e=>{if(e.type()==='error')errors.push(e.text());});
        await page.goto(pathToFileURL(fixture).href);
        const total=await page.evaluate(()=>maps.length);
        for(let i=0;i<total;++i) {
            const city=await page.evaluate(i=>{
                const board=maps[i],host=document.getElementById('map');
                const players=[0x518dd6,0xc25c65,0xc49442,0x529678,0x9976bb].map((color,j)=>({color,commander:3+4*j}));
                const cells=board.districts.map((_,j)=>({owner:j%5,troops:j===0?1:2+j%9,facility:j<3?j+1:0,hall:j===3,shield:j===9}));
                window.fixtureGame={players,cells};
                window.picks=[];
                window.failure='';
                window.ready=false;
                // Observe actual label draws to exercise picking after rotation.
                window.coords=[];
                const orig=CanvasRenderingContext2D.prototype.fillText;
                CanvasRenderingContext2D.prototype.fillText=function(label,x,y,...rest) {
                    if(label===1) {window.ready=true;window.coords.push([x,y]);}
                    return orig.call(this,label,x,y,...rest);
                };
                window.mapView=createCity(host,board,id=>picks.push(id),error=>window.failure=String(error));
                mapView.paint({players,cells},2,4,new Set([2,5,9]));
                return board.art||board.city.replaceAll(' ','');
            },i);
            await page.waitForFunction(()=>ready||failure,null,{timeout:10000});
            assert.equal(await page.evaluate(()=>failure),'');
            await page.waitForTimeout(280);
            const [x,y]=await page.evaluate(()=>coords[0]);
            await page.mouse.click(x,y);
            assert.deepEqual(await page.evaluate(()=>picks),[0]);
            await page.screenshot({path:path.join(temp,city+'.png')});
            if(city==='London') {
                await page.evaluate(()=>{mapView.change(3);mapView.rotate(22);});
                await page.waitForTimeout(180);
                await page.screenshot({path:path.join(temp,'London-close.png')});
                await page.evaluate(()=>{
                    mapView.setPaused(true);
                    window.coords=[];
                    mapView.change(0);
                    mapView.rotate(28);
                });
                await page.waitForTimeout(120);
                assert.equal(await page.evaluate(()=>coords.length),0);
                await page.evaluate(()=>{mapView.setReduced(true);mapView.setPaused(false);});
                await page.waitForFunction(()=>coords.length>0);
                const [u,v]=await page.evaluate(()=>coords[0]);
                await page.mouse.click(u,v);
                assert.deepEqual(await page.evaluate(()=>picks),[0,0]);
                await page.mouse.move(u,v);
                await page.mouse.down();
                await page.mouse.move(u+15,v+24);
                await page.mouse.up();
                assert.deepEqual(await page.evaluate(()=>picks),[0,0]);
                await checkBattle(page);
            }
            const result=await page.evaluate(()=>{
                const err=document.querySelector('canvas').getContext('webgl2').getError();
                mapView.destroy();
                return [err,document.querySelectorAll('canvas').length,!!document.querySelector('aside'),failure];
            });
            assert.deepEqual(result,[0,0,true,'']);
            console.log(city,'OK');
            await page.emulateMedia({reducedMotion:'reduce'});
            await page.reload();
        }
        await page.evaluate(()=>{
            const get=HTMLCanvasElement.prototype.getContext;
            HTMLCanvasElement.prototype.getContext=function(type,...args) {
                return type==='webgl2'?null:get.call(this,type,...args);
            };
            window.fallback=false;
            createCity(document.getElementById('map'),maps[0],()=>{},()=>window.fallback=true);
        });
        assert.ok(await page.evaluate(()=>fallback&&!document.querySelector('canvas')));
        assert.deepEqual(errors,[]);
        console.log('WebGL fallback OK');
    } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});

// Drive the production renderer with synthetic display timestamps. These
// assertions check cap selection and scene output, not physical device FPS.
async function checkBattle(page) {
    const action={district:[4,5],lost:[1,2],critical:true};
    assert.equal(await page.evaluate(a=>mapView.playClash(a),action),0);
    await page.evaluate(()=>mapView.setPaused(true));
    await page.emulateMedia({reducedMotion:'no-preference'});
    const presets=await page.evaluate(action=>{
        let now=performance.now(),callback=null;
        performance.now=()=>now;
        window.requestAnimationFrame=fn=>{callback=fn;return 1;};
        window.cancelAnimationFrame=()=>{callback=null;};
        const [view,hud]=document.querySelectorAll('canvas');
        const gl=view.getContext('webgl2');
        let camera,shadow=0,frames=0,sprites=0,shadowPasses=0;
        const watch=(name,observe)=>{
            const draw=gl[name].bind(gl);
            gl[name]=(...args)=>{observe(...args);return draw(...args);};
        };
        watch('uniformMatrix4fv',(id,transpose,data)=>camera=[...data]);
        watch('drawArrays',()=>++frames);
        watch('bindFramebuffer',(type,buffer)=>{if(buffer)++shadowPasses;});
        watch('drawArraysInstanced',(mode,first,count,n)=>sprites+=n);
        watch('texImage2D',(target,lod,format,size)=>{
            if(format===gl.DEPTH_COMPONENT16)shadow=size;
        });
        const drawText=CanvasRenderingContext2D.prototype.fillText;
        let labels=[];
        CanvasRenderingContext2D.prototype.fillText=function(text,...args) {
            labels.push(text);
            return drawText.call(this,text,...args);
        };
        window.tick=dt=>{
            sprites=0;
            labels=[];
            now+=dt;
            const render=callback;
            callback=null;
            render?.(now);
            return {frames,camera,sprites,labels,shadowPasses,remaining:Math.round(mapView.clashRemaining()),error:gl.getError()};
        };
        mapView.setReduced(false);
        mapView.setPaused(false);
        const result=[];
        for(const [name,rate] of [['low',30],['balanced',60],['high',120]]) {
            mapView.setGraphics(name,rate);
            frames=0;
            mapView.playClash(action);
            for(let j=0;j<5;++j)tick(j?1000/120:0);
            const {sprites,error}=tick(2600);
            result.push({frames,width:view.width,hud:hud.width,shadow,sprites,error});
            mapView.stopClash();
            tick(100);
        }
        return result;
    },action);
    assert.deepEqual(presets.map(p=>p.frames),[3,4,6]);
    assert.deepEqual(presets.map(p=>p.width),[525,840,840]);
    assert.deepEqual(presets.map(p=>p.shadow),[768,1536,3072]);
    assert.ok(presets.every(p=>p.hud===840&&p.sprites&&p.error===0));
    assert.ok(presets[0].sprites<presets[1].sprites&&presets[1].sprites<presets[2].sprites);
    const before=await page.evaluate(a=>{
        mapView.change(0);
        mapView.rotate(23);
        const half=tick(300);
        const before=tick(900);
        if(JSON.stringify(half.camera)===JSON.stringify(before.camera))throw Error('instant rotation');
        const previous=structuredClone(fixtureGame);
        a.district.forEach((id,j)=>previous.cells[id].troops+=a.lost[j]);
        const first=mapView.playClash(a,previous);
        return {...before,first};
    },action);
    assert.equal(before.first,4940);
    const sample=dt=>page.evaluate(dt=>tick(dt*2.6),dt);
    const firing=await sample(700);
    assert.notDeepEqual(firing.camera,before.camera);
    assert.ok(firing.sprites>0);
    await page.screenshot({path:path.join(temp,'London-volley.png')});
    const impact=await sample(465);
    assert.ok(impact.labels.includes('−2')&&impact.labels.includes('−1'));
    assert.ok(impact.sprites>firing.sprites);
    assert.equal(impact.shadowPasses,firing.shadowPasses);
    assert.equal(impact.error,0);
    await page.screenshot({path:path.join(temp,'London-impact.png')});
    await sample(240);
    await page.screenshot({path:path.join(temp,'London-smoke.png')});
    const paused=await page.evaluate(()=>{
        mapView.setPaused(true);
        const paused=tick(600);
        mapView.setPaused(false);
        return paused;
    });
    assert.equal(paused.frames,impact.frames+1);
    assert.equal(paused.remaining,impact.remaining-624);
    const after=await sample(830);
    assert.deepEqual(after.camera,before.camera);
    assert.equal(after.remaining,0);
    assert.equal(after.sprites,0);
    for(const [flags,label] of [[{blocked:true},'Shield'],[{missile:true},'Misfire'],[{orbital:true},'−2']]) {
        const result=await page.evaluate(a=>{mapView.playClash(a);return tick(2730);},
            {...action,lost:flags.blocked?[0,0]:flags.missile?[1,0]:[0,2],...flags});
        assert.ok(result.labels.includes(label));
        assert.ok(result.sprites>0);
        assert.equal(result.error,0);
    }
    const misfire=await page.evaluate(()=>{
        const before=structuredClone(fixtureGame),after=structuredClone(fixtureGame);
        before.cells[2].troops=after.cells[2].troops=1;
        after.cells[2].facility=0;
        const snapshot=JSON.stringify([before,after]);
        mapView.paint(after,2,4,new Set());
        mapView.playClash({district:[2,4],lost:[0,0],missile:true},before);
        const launch=tick(2080),impact=tick(676);
        const unchanged=JSON.stringify([before,after])===snapshot;
        mapView.paint(fixtureGame,2,4,new Set());
        return {launch,impact,unchanged};
    });
    assert.ok(misfire.unchanged);
    assert.ok(misfire.launch.labels.includes('R'));
    assert.ok(!misfire.impact.labels.includes('R')&&misfire.impact.labels.includes('Misfire'));
    const reset=await page.evaluate(()=>{mapView.setReduced(true);return tick(100);});
    assert.deepEqual(reset.camera,before.camera);
    assert.equal(reset.remaining,0);
    const point=await page.evaluate(a=>{
        mapView.setReduced(false);
        mapView.playClash({...a,district:[0,1]});
        coords=[];
        tick(1440);
        return coords[0];
    },action);
    await page.mouse.click(...point);
    assert.deepEqual(await page.evaluate(()=>picks),[0,0,0]);
    assert.equal((await sample(100)).remaining,0);
    console.log('Preset resolution, frame caps, particles, battle camera, pause and picking OK');
}
