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
                return board.art||'PortMeridian';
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
            }
            const result=await page.evaluate(()=>{
                const err=document.querySelector('canvas').getContext('webgl2').getError();
                mapView.destroy();
                return [err,document.querySelectorAll('canvas').length,!!document.querySelector('aside'),failure];
            });
            assert.deepEqual(result,[0,0,true,'']);
            console.log(city,'OK');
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
