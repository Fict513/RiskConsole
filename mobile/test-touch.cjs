'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
async function test() {
    const out=resolve(__dirname,'../build/mobile');
    process.chdir(out);
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM});
    const errors=[];
    try {
        for(const [width,height] of [[390,844],[844,390],[320,568],[768,1024]]) {
            const page=await browser.newPage({viewport:{width,height},hasTouch:true,isMobile:true});
            // Exercise the native journal transport as well as plain Web Storage.
            if(width===768) await page.addInitScript(()=>{
                window.riskSaves=JSON.parse(sessionStorage.getItem('native')||'{}');
                window.webkit={messageHandlers:{save:{postMessage(update) {
                    sessionStorage.setItem('native',JSON.stringify({...window.riskSaves,...update}));
                }}}};
            });
            await page.addInitScript(()=>{
                Math.random=()=>0.03125;
                const media=JSON.stringify({three:false,reduced:true,music:0,mute:true});
                if(window.riskSaves) window.riskSaves.media=media;
                localStorage.setItem('risk.v1.media',media);
            });
            page.setDefaultTimeout(4000);
            page.on('pageerror',err=>errors.push(err.message));
            page.on('requestfailed',r=>errors.push(r.url()));
            const button=name=>page.locator(`[data-do="${name}"]`);
            const tap=name=>button(name).first().tap();
            const capture=name=>page.screenshot({path:`${name}-${width}.png`});
            await page.goto(pathToFileURL(resolve('www/index.html')).href);
            await page.locator('#home').waitFor();
            await capture('launch');
            await tap('cards');
            await page.locator('[data-do=card][data-val="7"]').tap();
            await tap('settings');
            await page.locator('[data-key=humans]').selectOption('3');
            await tap('done');
            await tap('start');
            await page.locator('#map svg').waitFor();
            await capture('board');
            await tap('in'); await tap('fit');
            const target=await page.evaluate(()=>game.legal.find(c=>c.order===0).to);
            await page.locator(`g[data-id="${target}"] circle`).tap();
            await button('confirm').waitFor();
            await tap('confirm');
            assert.equal(await page.evaluate(()=>game.draft),0);
            await tap('end');
            const pair=await page.evaluate(()=>game.legal.find(c=>c.order===3));
            for(const cell of [pair.from,pair.to]) await page.locator(`g[data-id="${cell}"] circle`).tap();
            await button('confirm').waitFor();
            await capture('attack');
            await tap('confirm');
            assert.equal(await page.evaluate(()=>game.tick),3);
            const history=await page.evaluate(()=>game.history);
            await page.reload();
            await tap('resume');
            assert.equal(await page.evaluate(()=>game.history),history);
            await tap('orders');
            await tap('close');
            await tap('menu');
            await tap('home');
            await tap('campaign');
            await tap('start');
            await tap('hint');
            await tap('confirm');
            assert.equal(await page.evaluate(()=>game.mission),0);
            await tap('menu');await tap('home');await tap('match');
            await tap('resume');
            assert.equal(await page.evaluate(()=>game.history),history);
            await tap('menu');
            await tap('home');
            await tap('settings');
            await page.locator('[data-key=humans]').selectOption('0');
            await tap('done');
            await tap('start');await tap('replace');
            await tap('speed');
            await page.waitForFunction(()=>game.tick>=3);
            await tap('menu');
            const paused=await page.evaluate(()=>game.tick);
            await page.waitForTimeout(250);
            assert.equal(await page.evaluate(()=>game.tick),paused);
            assert.ok(await page.evaluate(()=>document.querySelector('#map').clientHeight>145));
            await page.close();
            console.log('PASS touch',width,height);
        }
        assert.deepEqual(errors,[]);
    } finally {await browser.close();}
}
test().catch(err=>{console.error(err);process.exitCode=1;});
