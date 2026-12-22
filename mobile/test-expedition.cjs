'use strict';
const {chromium}=require('playwright');
const {pathToFileURL}=require('node:url');
const {resolve}=require('node:path');
const assert=require('node:assert/strict');
async function run(){
    process.chdir(resolve(__dirname,'../build/mobile'));
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM,args:['--enable-unsafe-swiftshader']});
    try{
        const page=await browser.newPage({viewport:{width:393,height:852},hasTouch:true,isMobile:true});
        const errors=[];
        page.on('pageerror',err=>errors.push(err.message));
        page.setDefaultTimeout(12000);
        await page.addInitScript(()=>{
            if(!localStorage.getItem('risk.v1.media'))localStorage.setItem('risk.v1.media',JSON.stringify({music:0,mute:true,movies:false}));
            localStorage.setItem('risk.v1.medals',String((1n<<59n)|1n));
        });
        const click=name=>page.locator('[data-do="'+name+'"]:visible').first().click();
        await page.goto(pathToFileURL(resolve('www/index.html')).href);
        await click('mediaPanel');await click('mobileLab');
        await page.setInputFiles('#hdFile',resolve('RiskConsole-0.5-HD.rchd'));
        await page.waitForFunction(()=>!!window.hdCities?.Oslo);
        await page.check('[data-pref=metrics]');
        await page.selectOption('[data-pref=weather]','2');
        await click('galaxy');await click('close');
        await page.reload();await page.waitForFunction(()=>window.hdCities&&document.getElementById('home'));
        assert.deepEqual(await page.evaluate(()=>[prefs.fps,prefs.metrics,prefs.weather,chapterMedals(11),chapterMedals(0)]),
                         [120,true,2,16,1]);
        await click('cities');await page.click('[data-do=city][data-val="6"]');
        await click('cards');await page.click('[data-do=card][data-val="10"]');
        await click('settings');await page.selectOption('[data-key=home]','3');
        await page.selectOption('[data-key=stars]','6');await page.check('[data-key=fog]');
        await click('done');await click('start');
        await page.waitForSelector('#map canvas');
        await page.waitForTimeout(900);
        assert.deepEqual(await page.evaluate(()=>[board.city,active().card,active().commander,active().stars,
            game.cells.some(c=>c.hidden),!!map.rotate]),['Oslo',10,3,6,true,true]);
        await page.screenshot({path:'oslo-hd.png'});
        const first=await page.evaluate(()=>journal);
        await page.evaluate(()=>padStep({axes:[0,0],buttons:Array.from({length:16},(_,i)=>({pressed:i===9}))}));
        await click('transfer');
        assert.equal(await page.inputValue('#saveCode'),first);
        await click('close');await click('menu');await click('home');
        await click('operations');await click('transfer');await page.fill('#saveCode',first);
        await click('importCode');
        assert.equal(await page.evaluate(()=>journal),first);
        await click('menu');await click('home');await click('operations');await click('weekly');await click('startWeekly');
        assert.ok(await page.evaluate(()=>game.operation&&game.finalRound===15&&currentSlot==='weekly'));
        await page.evaluate(()=>{
            home();
            const last=catalog.missions.length-1;
            const game=call('begin',-1,91800,3,1,0,1,3,last,0,0,0,-1,-1,0,0,0);
            installMatch(game,slot(last));
            home();
        });
        await click('operations');await click('saves');
        const labels=await page.locator('#sheet article b').allTextContents();
        assert.ok(labels.includes('Weekly operation'));
        assert.ok(labels.includes('FIRST TRAIN'));
        await page.locator('#sheet article').filter({hasText:'FIRST TRAIN'}).locator('[data-do="loadAuto"]').click();
        assert.deepEqual(await page.evaluate(()=>[game.mission,currentSlot]),[11,'campaign11']);
        const retry=await page.evaluate(()=>{
            home();
            const windows=call('begin',6,9772,2,2,10,1,3,-1,0,0,0,-1,-1,0,0,0);
            const line=call('portable').text;
            const messages=[];
            window.RiskLAN={exchange(ip,message){
                messages.push(message);
                window.lanReply(messages.length===1?'':line);
            }};
            table={ip:'10.0.2.2',code:'123456',failures:0,retries:0};
            pollTable();
            clearTimeout(table.timer);
            pollTable();
            const result=[messages.length,messages[0]===messages[1],game?.history===windows.history];
            disconnectTable();
            return result;
        });
        assert.deepEqual(retry,[2,true,true]);
        assert.deepEqual(errors,[]);
        console.log('PASS HD import, S25 settings, medal 60, fog, home, gamepad pause, clipboard journal, weekly and final campaign saves, LAN retry');
    }finally{await browser.close();}
}
run().catch(err=>{console.error(err);process.exitCode=1;});
