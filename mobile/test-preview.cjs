'use strict';
const {chromium}=require('playwright');
const {pathToFileURL}=require('node:url');
const {resolve}=require('node:path');
const assert=require('node:assert/strict');
async function run(){
    process.chdir(resolve(__dirname,'../build/mobile'));
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM,args:['--enable-unsafe-swiftshader']});
    const page=await browser.newPage({viewport:{width:1024,height:768},hasTouch:true,isMobile:true});
    page.setDefaultTimeout(6500);
    const errors=[];
    page.on('pageerror',err=>errors.push(err.message));
    const tap=name=>page.locator('[data-do="'+name+'"]:visible').first().tap();
    try{
        await page.goto(pathToFileURL(resolve('www/index.html')).href);
        await tap('mediaPanel');
        for(const [quality,fps] of [['low',30],['balanced',60],['high',120]]){
            await page.selectOption('[data-pref=quality]',quality);
            await page.selectOption('[data-pref=fps]',String(fps));
            const saved=await page.evaluate(()=>JSON.parse(read('media')));
            assert.deepEqual([saved.quality,saved.fps],[quality,fps]);
        }
        await page.reload();
        await page.waitForSelector('#home');
        assert.deepEqual(await page.evaluate(()=>[prefs.quality,prefs.fps]),['high',120]);
        for(const i of [0,1,2,3,4,6,7,8,9,10,11,12,13,14]){
            await tap('cards');
            if(!i)await page.screenshot({path:'tablet-roster.png'});
            await page.locator('[data-do=card][data-val="'+i+'"]').tap();
            await page.waitForSelector('.portrait canvas[data-pose=selection]');
            await tap('replayPortrait');
            const canvas=page.locator('.dossier canvas');
            await page.waitForSelector('.dossier canvas[data-pose=selection]');
            const first=await canvas.screenshot();
            await page.waitForSelector('.dossier canvas[data-pose=idle]');
            const second=await canvas.screenshot({path:'ink-'+i+'.png'});
            assert.notDeepEqual(first,second);
            await page.waitForTimeout(350);
            assert.notDeepEqual(second,await canvas.screenshot());
            assert.equal(await page.locator('canvas').count(),1);
            await tap('close');
        }
        await tap('mediaPanel');
        await page.check('[data-pref=reduced]');
        await tap('close');
        assert.equal(await page.locator('.portrait canvas').count(),0);
        await page.screenshot({path:'tablet-home.png'});
        await tap('start');
        await page.waitForSelector('#map canvas');
        await tap('hint');
        const quantity=await page.locator('#amount').inputValue();
        await tap('less');await tap('more');
        assert.equal(await page.locator('#amount').inputValue(),quantity);
        await page.screenshot({path:'tablet-deploy.png'});
        const history=await page.evaluate(()=>game.history);
        await tap('menu');await tap('mediaPanel');
        await page.selectOption('[data-pref=quality]','low');
        await page.selectOption('[data-pref=fps]','30');
        await tap('close');
        assert.equal(await page.evaluate(()=>game.history),history);
        assert.deepEqual(errors,[]);
        console.log('PASS 14 animated ink portraits, replay, idle, reduced motion, preset and FPS persistence, tablet steppers and state');
    }finally{await browser.close();}
}
run().catch(err=>{console.error(err);process.exitCode=1;});
