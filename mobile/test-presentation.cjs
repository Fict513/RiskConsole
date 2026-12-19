'use strict';
// Use a Chromium build that includes H.264 and AAC. Never connect to a user profile.
const {chromium}=require('playwright');
const {pathToFileURL}=require('node:url');
const {resolve}=require('node:path');
const assert=require('node:assert/strict');

async function run() {
    process.chdir(resolve(__dirname,'../build/mobile'));
    const browser=await chromium.launch({executablePath:process.env.CHROMIUM,args:['--enable-unsafe-swiftshader']});
    const page=await browser.newPage({viewport:{width:390,height:844},hasTouch:true,isMobile:true});
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    const tap=name=>page.locator(`[data-do="${name}"]:visible`).first().tap();
    const shot=name=>page.screenshot({path:'mobile-'+name+'.png'});
    const wait=fn=>page.waitForFunction(fn,null,{timeout:10000});
    try {
        page.setDefaultTimeout(6000);
        await page.addInitScript(()=>{Math.random=()=>.03125;});
        await page.goto(pathToFileURL(resolve('www/index.html')).href);
        assert.ok(await page.evaluate(()=>document.createElement('video').canPlayType('video/mp4; codecs="avc1.42E01E"')),
            'Use a browser with H.264 support');
        await wait(()=>portrait?.selection.currentTime>.1);
        await tap('replayPortrait');
        await wait(()=>portrait?.selection.currentTime>.4&&!portrait.selection.muted);
        await shot('portrait');
        await page.evaluate(()=>{portrait.selection.currentTime=5.82;});
        await wait(()=>portrait?.idle.currentTime>.3);
        await page.evaluate(()=>{portrait.idle.currentTime=9.85;});
        await wait(()=>portrait.idle.currentTime<1);
        await tap('close');
        await tap('mediaPanel');
        await tap('tracks');
        const ids=await page.evaluate(()=>Object.keys(library.frames));
        assert.equal(ids.length,10);
        for(const id of ids) {
            await page.locator(`button[data-do=track][data-val="${id}"]`).tap();
            await page.waitForFunction(id=>score.track()?.dataset.track===id&&score.track().currentTime>.08,id);
        }
        await tap('close');
        await tap('campaign');
        await tap('start');
        await wait(()=>movie?.currentTime>.5);
        assert.equal(await page.evaluate(()=>cinema.dataset.clip),'welcome_London');
        await page.evaluate(()=>{movie.currentTime=6.5;});
        await wait(()=>movie.currentTime>6.6&&!!cinema.querySelector('p').textContent);
        await tap('pauseFilm');
        await shot('intro');
        const time=await page.evaluate(()=>movie.currentTime);
        await page.waitForTimeout(300);
        assert.equal(await page.evaluate(()=>movie.currentTime),time);
        await tap('pauseFilm');
        await page.evaluate(()=>{movie.currentTime=movie.duration-.2;});
        await wait(()=>cinema.dataset.clip==='objective_3'&&movie.currentTime>.1);
        await tap('skip');
        await wait(()=>!!map.rotate&&feed?.currentTime>.12);
        assert.equal(await page.evaluate(()=>game.tick),0);
        await shot('city');
        await tap('rotate');await tap('in');await tap('in');await tap('in');
        await page.waitForTimeout(400);
        await shot('closeup');
        await tap('viewMode');
        await page.locator('#map svg').waitFor();
        await tap('viewMode');
        await page.locator('#map canvas').first().waitFor();
        await tap('hint');
        await tap('confirm');
        assert.equal(await page.evaluate(()=>game.tick),1);
        // Finish draft and play a real roll, then sample the overlay during impact.
        await page.evaluate(()=>{
            if(game.draft) play({...game.legal.find(c=>c.order===0),amount:game.draft});
            play(game.legal.find(c=>c.order===6));
            const roll=game.legal.find(c=>c.order===3);
            choose(roll,3);
            render();
            map.change(1.45);
        });
        await tap('confirm');
        await page.waitForTimeout(650);
        await shot('battle');
        assert.ok(await page.evaluate(()=>game.clash.district.every(index=>index>=0)));
        const tick=await page.evaluate(()=>game.tick);
        await page.waitForTimeout(950);
        assert.equal(await page.evaluate(()=>game.tick),tick);
        const sequences=await page.evaluate(()=>{
            const hero=game.current, victim=game.cells.findIndex(c=>c.owner!==hero);
            const next=JSON.parse(JSON.stringify(game)),order={order:3,to:victim};
            const defender=next.players[next.cells[victim].owner];
            next.cells[victim].owner=hero;
            next.pendingRegion=1;
            const clips=()=>eventFilms(game,order,next,board);
            const region=clips();
            defender.owned=0;
            const elimination=clips();
            const hall=eventFilms(game,{order:7},next,board);
            next.winner=hero;
            next.humanWon=true;
            next.players[hero].halls=3;
            const win=clips();
            next.humanWon=false;
            const loss=clips();
            return [region,elimination,hall,win,loss].map(seq=>seq.filter(n=>library.films[n]));
        });
        assert.deepEqual(sequences.map(s=>s.length),[3,3,1,5,3]);
        await tap('menu');await tap('mediaPanel');
        await page.locator('input[data-pref=reduced]').check();
        await tap('close');
        assert.equal(await page.evaluate(()=>feed),null);
        assert.deepEqual(errors,[]);
        console.log('PASS portrait selection/idle/replay, 10 streamed tracks, intro/briefing, skip, 3D/2D, orders and film triggers');
    } finally {await browser.close();}
}
run().catch(error=>{console.error(error);process.exitCode=1;});
