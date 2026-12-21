'use strict';
const {chromium}=require('playwright');
const assert=require('node:assert/strict');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
async function run(){
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM});
    try{
        const page=await browser.newPage({viewport:{width:390,height:844},hasTouch:true,isMobile:true});
        page.setDefaultTimeout(6000);
        const errors=[];
        page.on('pageerror',e=>errors.push(e.message));
        const tap=(name,val)=>page.locator('[data-do="'+name+'"]'+(val===undefined?'':'[data-val="'+val+'"]')+':visible').first().tap();
        await page.addInitScript(()=>{
            localStorage.setItem('risk.v1.media',JSON.stringify({three:false,music:0,mute:true,reduced:true}));
        });
        await page.goto(pathToFileURL(resolve(__dirname,'../build/mobile/www/index.html')).href);
        await tap('operations');await tap('preset',4);await tap('suggest');
        const before=await page.evaluate(()=>game.history);
        await tap('confirm');
        const after=await page.evaluate(()=>game.history);
        assert.notEqual(after,before);
        await tap('menu');await tap('saves');await tap('nameSave',1);
        await page.fill('#saveName','Bridge <b>test</b>');
        await tap('storeNamed');
        assert.ok((await page.locator('#sheet').innerText()).includes('Bridge <b>test</b>'));
        await tap('loadNamed',1);
        assert.deepEqual(await page.evaluate(()=>[currentSlot,game.history,game.tick]),['restored',after,1]);
        const counter=await page.locator('g[data-id="1"] circle').boundingBox();
        await page.mouse.move(counter.x+counter.width/2,counter.y+counter.height/2);
        await page.mouse.down();await page.waitForTimeout(600);await page.mouse.up();
        assert.match(await page.locator('#sheet').innerText(),/Connected districts/);
        const neighbor=await page.evaluate(()=>district(board.districts[1].links[0].to));
        assert.ok((await page.locator('#sheet').innerText()).toLowerCase().includes(neighbor.toLowerCase()));
        assert.equal(await page.evaluate(()=>game.tick),1);
        await tap('close');await tap('menu');await tap('home');
        await page.evaluate(()=>localStorage.setItem('risk.v1.training','{broken'));
        await tap('operations');await tap('saves');await tap('loadBackup',2);
        assert.equal(await page.evaluate(()=>game.history),before);
        await tap('menu');await tap('home');await tap('operations');await tap('preset',3);
        assert.equal(await page.evaluate(()=>game.seed),await page.evaluate(()=>today()));
        assert.equal(await page.evaluate(()=>game.finalRound),15);
        await page.evaluate(()=>{
            // Inject only a UI snapshot to exercise the two highest journal bits.
            game.earnedMedals=2**34+2**31;game.achievements=513;save();
            localStorage.setItem('risk.v1.daily',JSON.stringify({...saved('daily'),history:'wrong'}));
            persist({'daily.bak':snapshot()});
        });
        await page.reload();await tap('operations');await tap('loadAuto',1);
        assert.deepEqual(await page.evaluate(()=>[chapterMedals(6),achievements,game.message]),[18,513,'Recovered the previous checkpoint.']);
        await tap('menu');await tap('badges');
        assert.equal(await page.locator('#sheet article.earned').count(),2);
        await tap('close');await tap('menu');await tap('home');
        for(let i=0;i<3;i++){
            await tap('operations');await tap('preset',i);
            if(i)await tap('replacePreset');
            assert.equal(await page.evaluate(()=>game.seats),[2,5,4][i]);
            await tap('menu');await tap('home');
        }
        await tap('mediaPanel');
        await page.check('[data-pref=battery]');
        await page.uncheck('[data-pref=haptics]');
        await page.check('[data-pref=slow]');
        await page.fill('[data-pref=dialogue]','25');
        await page.fill('[data-pref=effectsLevel]','60');
        assert.deepEqual(await page.evaluate(()=>[savingPower(),prefs.slow,prefs.haptics,prefs.dialogue,prefs.effectsLevel]),
            [true,true,false,25,60]);
        assert.deepEqual(errors,[]);
        console.log('PASS presets, IRIS, snapshots, hold, recovery, high medals, achievements, power and sound settings');
    }finally{await browser.close();}
}
run().catch(err=>{console.error(err);process.exitCode=1;});
