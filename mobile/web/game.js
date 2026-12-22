'use strict';
const screenEl=document.querySelector('#screen'), sheet=document.querySelector('#sheet');
let engine,catalog,game,board,map,journal,timer,fast=false,source=-1,focus=-1,choice,amount;
const options={home:-1,bonus:0,stars:0,fog:false,city:maps.findIndex(b=>b.city==='London'),mission:-1,card:5,difficulty:1,
    seats:3,humans:1,halls:3,style:-1,manual:false,connected:false,diplomacy:false,neutrals:0,limit:0};
const difficulty=['Easy','Normal','Hard','Expert'];
const names=['Deploy','Trade stars','Rehire','Roll','Arm power','Transfer','End phase','Place hall',
    'Take funds','Outlaw','Build','Launch missile','Airlift','Redistribute','Claim','Add neutral','Offer truce','Place commander'];
const facilities=['','Military base','Broadcast tower','Missile base'];
const cues={0:'UI_Map_SelectDeploy',3:'Battle_Tank_Fire',6:'UI_Button_EndPhase',7:'Toast_TownHall',11:'Battle_Tank_Fire'};
const sounds=new Map();
function sound(order) {
    const cue=cues[order];
    if(prefs.mute||!prefs.effectsLevel||!effects[cue]||document.hidden||interrupted) return;
    if(nativeMixer){
        nativeMixer.postMessage({cue,volume:prefs.effectsLevel});
        return;
    }
    if(!sounds.has(cue)) sounds.set(cue,new Audio('data:audio/wav;base64,'+effects[cue]));
    const player=sounds.get(cue);
    player.volume=prefs.effectsLevel/100;
    player.currentTime=0;
    // Autoplay restrictions can silence a computer turn. Gameplay stays independent.
    player.play().catch(()=>{});
}
const isPair=c=>[3,5,11,12,13].includes(c.order);
const isGlobal=c=>c.to<0||[9,16].includes(c.order);
const active=()=>game.players[game.current];
const cardId=p=>p.card??(p.faction+(p.alternate?5:0));
const hex=p=>'#'+p.color.toString(16).padStart(6,'0');
const district=i=>board.districts[i]?.name||'';
const btn=(action,label,cls='',val='')=>`<button data-do="${action}" data-val="${val}" class="${cls}">${label}</button>`;
const option=(label,key,values,start=0)=>`<label>${label}<select data-key="${key}">${values.map((v,i)=>{
    const [value,text]=Array.isArray(v)?v:[i+start,v];
    return `<option value="${value}" ${options[key]===value?'selected':''}>${text}</option>`;
}).join('')}</select></label>`;
function call(name,...args) {
    const result=JSON.parse(engine.ccall('rc_'+name,'string',args.map(v=>typeof v),args));
    if(result.error) throw Error(result.error);
    return result;
}
function modal(title,html) {
    clearTimeout(timer);
    sheet.innerHTML=`<header><h2>${title}</h2>${btn('close','Close','quiet')}</header><section>${html}</section>`;
    if(!sheet.open) sheet.showModal();
    sheet.querySelector('section').scrollTop=0;
    setupMusic=!!sheet.querySelector('.pick,[data-key=seats],.dossier');
    map?.setPaused?.(true);
    syncPortrait();
    updateFeed();
    score.update();
}
function close() {
    if(!game&&table)disconnectTable();
    previewTrack='';setupMusic=false;
    sheet.close();
    if(!game&&portrait&&sheet.contains(portrait.host)) portraitPreview(document.querySelector('#home .portrait'),options.card);
    schedule();
}
function fail(err) {
    modal('Game paused','<p id="issue"></p>');
    document.querySelector('#issue').textContent=err.message;
}
function read(key) {
    if(window.riskSaves) return window.riskSaves[key]??null;
    try {return localStorage.getItem('risk.v1.'+key);} catch {return null;}
}
let medals=/^\d{1,19}$/.test(read('medals'))?BigInt(read('medals')):0n, storageFailed=false;
const medalCount=()=>medals.toString(2).split('1').length-1;
function goals(n,bits) {
    const m=catalog.missions[n];
    return `<p>${m.summary}</p>`+m.goals.map((g,i)=>`<p class="goal ${bits&(1<<i)?'earned':''}">
        ${bits&(1<<i)?'★':'☆'} ${g}</p>`).join('');
}
function home(withSound=false) {
    disconnectTable();
    clearTimeout(timer);
    if(!document.querySelector('#home')) menuTake++;
    map?.destroy?.();map=null;
    setupMusic=false;
    stopPortrait();
    finishReaction();
    game=null;
    sheet.close();
    const o=options, m=catalog.missions[o.mission], city=maps[m?m.board:o.city];
    const card=catalog.cards[o.card], prev=saved(slot(o.mission))||saved(slot(o.mission)+'.bak');
    const art=city.art?`url(pic${city.art}.png)`:'repeating-linear-gradient(45deg,#12323c 0 1px,transparent 1px 16px)';
    screenEl.innerHTML=`<div id="home"><div class="brand"><strong>RISK<span> / </span>URBAN ASSAULT</strong><div>${btn('mediaPanel','Settings','quiet music')}${btn('help','Help','quiet')}</div></div>
      <div id="setup"><div class="tabs">${btn('match','Local match',m?'':'on')}${btn('campaign',`Campaign · ${medalCount()} ★`,m?'on':'')}${btn('operations','Play more','extra')}</div>
      <div class="city" style="--scene:${art}">
        <div><small>${m?'MISSION '+String(o.mission+1).padStart(2,'0'):city.districts.length+' DISTRICTS'}</small><h1>${city.city}</h1></div>
        ${btn('cities',m?'Missions ›':'Cities ›','glass')}
      </div>
      ${m?btn('goals',m.title+' · Goals ›','wide quiet'):''}
      <div class="caption">COMMANDER ${hasPerformance(o.card)?'<button class="quiet replay" data-do="replayPortrait" '+(prefs.reduced?'hidden':'')+'>Replay animation</button>':''}</div>
      ${btn('cards',`<div class="portrait"><img src="${portraitStill(o.card)}" alt=""></div><div><small style="color:${hex(card)}">${card.name}</small>
        <h2>${card.leader} ${service(o.card)}</h2><b>${card.ability}</b></div><span>›</span>`,'leader')}
      <p class="help">${card.help}</p>
      <div class="config">${option('Difficulty','difficulty',difficulty)}
        ${m?`<div>${m.seats} factions · ${m.halls} halls</div>`:
        btn('settings',`<small>Match setup</small>${o.seats} factions · ${o.halls?o.halls+' halls':'Conquest'} ›`,'quiet')}</div>
      </div>
      <footer>${prev&&!prev.finished?btn('resume',`Resume ${maps[prev.board]?.city} · Round ${prev.round}`,'resume'):''}
      ${btn('start',m?'Start mission':o.humans?'Start match':'Watch match','primary')}</footer></div>`;
    portraitPreview(document.querySelector('#home .portrait'),o.card,withSound===true);
    schedule();
}
function settings() {
    const o=options;
    const toggle=(label,key)=>`<label>${label}<input type="checkbox" data-key="${key}" ${o[key]?'checked':''}></label>`;
    modal('Match setup',option('Factions','seats',[2,3,4,5],2)+
        option('Local players','humans',['Watch AI','Solo','2 players','3 players','4 players','5 players'].slice(0,o.seats+1))+
        option('Victory','halls',[[0,'Conquest'],[2,'2 halls'],[3,'3 halls'],[4,'4 halls'],[5,'5 halls']])+
        option('AI personality','style',['Mixed','Defensive','Balanced','Aggressive','Opportunistic','Strategic'],-1)+
        option('Final round','limit',[[0,'Off'],[10,10],[15,15],[20,20]])+
        (o.seats===2?option('Neutral factions','neutrals',[0,1,2,3]):toggle('Manual placement','manual'))+
        toggle('Negotiations','diplomacy')+toggle('Connected fortification','connected')+
        toggle('Fog of war','fog')+
        (!o.manual?option('Starting district','home',[[-1,'Random'],...maps[o.city].districts.map((d,i)=>[i,d.name])])+
            option('Extra troops per commander','bonus',[0,2,4,6,8,10,12].map(n=>[n,'+'+n])):'')+
        option('Starting stars','stars',[0,2,4,6,8,10].map(n=>[n,n]))+
        btn('done','Done','primary wide'));
}
function cities() {
    if(options.mission<0) modal('Choose a city',maps.map((b,i)=>
        btn('city',`<b>${b.city}</b> ${b.districts.length} districts`,'row',i)).join(''));
    else modal('Campaign',catalog.missions.map((m,i)=>medalCount()>=m.threshold?
        btn('mission',`<b>${maps[m.board].city} · ${m.title}</b> ${m.goals.filter((_,j)=>chapterMedals(i)&(1<<j)).length} / 5 ★`,'row',i):
        `<p class="row">${m.title} · Requires ${m.threshold} medals</p>`).join(''));
}
function cards() {
    const m=catalog.missions[options.mission];
    modal('Choose commander','<div class="roster">'+(m?m.factions:[10,11,12,13,14,5,6,7,8,9,0,1,2,3,4]).map(i=>{
        const c=catalog.cards[i];
        return btn('card',`<img src="card${i}.png" alt=""><div><b>${c.leader} ${service(i)}</b>
            <small>${c.name} · ${c.ability}</small>${c.help}</div>`,'pick',i);
    }).join('')+'</div>');
}
function start(resume,preset=null,key=slot(options.mission)) {
    const o=options;
    fast=false;
    if(resume) {
        recover(key);
    } else {
        const flags=+o.connected+2*o.manual+4*o.diplomacy+8*!o.halls+16*!o.humans;
        const args=preset||[o.city,Math.floor(Math.random()*2147483647),o.seats,o.humans||1,o.card,
            o.difficulty,o.halls||3,o.mission,flags,o.neutrals,o.limit,o.style];
        const custom=!preset&&o.mission<0;
        game=call('begin',...args,custom&&!o.manual?o.home:-1,custom&&!o.manual?o.bonus:0,
            custom?o.stars:0,custom&&o.fog?1:0);
        currentSlot=key;
        guided=key==='training';
        journal=call('portable').text;
        save();
    }
    finishReaction();
    sheet.close();
    setupMusic=false;
    stopPortrait();
    board=maps[game.board];
    showBoard();
    if(guided&&!resume) iris();
    else if(!resume) showFilms(openingFilms(game,board),null,board.city+' · IRIS');
}
function showBoard(){
    screenEl.innerHTML=`<div id="play">
        <header>${btn('menu','☰','menu')}<div><small id="round"></small><b>${board.city}</b></div>
        <div id="phase"></div></header>
        <div id="map"><aside></aside></div>
        <div id="console"><div id="phaseFeed"></div><div id="panel"></div></div></div>`;
    mountBoard(prefs.three);
    resetFocus();
    render();
}
function resetFocus() {source=focus=-1;choice=null;}
function play(cmd) {
    map?.stopClash?.();
    const before=game, old=game.current;
    const args=[cmd.order,cmd.from,cmd.to,cmd.amount];
    if(table) return sendTable(args);
    game=call('play',...args);
    journal=game.portable?call('portable').text:journal+' '+args.join(' ');
    radioEvent(before,cmd);
    save();
    if(before.players[old].human) feedback(cmd.order===3?2:1);
    const films=eventFilms(before,cmd,game,board);
    if(!films.length||!prefs.movies||prefs.reduced||fast) {
        if(!fast||game.players[old].human) sound(cmd.order);
    }
    resetFocus();
    if(cmd.order===3 && old===game.current && !game.spectator && active().human) {
        const repeat=game.legal.find(c=>c.order===3&&c.from===cmd.from&&c.to===cmd.to);
        if(repeat) choose(repeat,cmd.amount);
    }
    render();
    showFilms(films,()=>{
        react(before,cmd);
        if(!fast&&!prefs.reduced&&game.clash) {
            map.playClash?.(game.clash,before);
            schedule();
        }
        if(game.winner<0 && old!==game.current && active().human && game.players.filter(p=>p.human).length>1)
            modal('Pass the device',`<h2>${active().leader}</h2><p>${active().name} · Round ${game.round}</p>${btn('close','Ready','primary wide')}`);
    },board.city+' · '+(game.winner>=0?'Result':cmd.order===7?'Town hall':'Battle'));
}
function schedule() {
    clearTimeout(timer);
    map?.setPaused?.(sheet.open||cinema.open||document.hidden);
    score.update();
    syncPortrait();
    updateFeed();
    if(table||!game||game.winner>=0||active().human||sheet.open||cinema.open||document.hidden) return;
    timer=setTimeout(()=>{
        try {play(call('hint'));} catch(e) {fail(e);}
    },fast?65:Math.max(620,map?.clashRemaining?.()||0));
}
document.addEventListener('visibilitychange',schedule);
function choose(c,n=c.maximum) {
    choice=c;
    amount=n===c.except?c.amount:n;
    source=isPair(c)?c.from:-1;
    focus=isGlobal(c)?-1:c.to;
}
function tap(i) {
    if((table&&game.current!==1)||!active().human||game.winner>=0) return;
    if(i>=0)feedback(0);
    const pair=game.legal.find(c=>isPair(c)&&c.from===source&&c.to===i);
    resetFocus();
    if(pair) choose(pair);
    else if(i>=0) {
        focus=i;
        const single=game.legal.find(c=>!isGlobal(c)&&!isPair(c)&&c.to===i);
        if(single) choose(single);
        else if(game.legal.some(c=>isPair(c)&&c.from===i)) source=i;
    }
    render();
}
function hint() {
    const h=call('hint');
    const c=game.legal.find(c=>c.order===h.order&&c.from===h.from&&c.to===h.to&&
        h.amount>=c.amount&&h.amount<=c.maximum&&h.amount!==c.except);
    if(!c) throw Error('No matching order.');
    choose(c,h.amount);
    render();
}
function orderName(c) {
    if(c.order===6) return ['Attack phase','Fortify','End turn'][game.phase]||'Continue';
    if(c.order===10) return facilities[c.amount]+' · '+catalog.facilityCosts[c.amount]+' ★';
    if(c.order===16) return `Truce · ${c.from} round${c.from===1?'':'s'}`;
    if(c.order===4) return active().ability;
    return names[c.order];
}
function destination(c) {
    if(c.order===9||c.order===16) return game.players[c.to].name;
    return (isPair(c)?district(c.from)+' → ':'')+district(c.to);
}
function orders() {
    const sections=new Map();
    game.legal.forEach((c,i)=>{
        const name=orderName(c);
        if(!sections.has(name)) sections.set(name,[]);
        sections.get(name).push(btn('choose',destination(c)||name,'row',i));
    });
    modal('Available orders',Array.from(sections,([title,rows])=>rows.length>1?
        `<details><summary>${title} · ${rows.length}</summary>${rows.join('')}</details>`:
        `<small>${title}</small>${rows[0]}`).join(''));
}

function actionPanel() {
    if(table&&game.current!==1&&game.winner<0)return '<p>LAN · Waiting for the Windows player</p>';
    const c=choice;
    const end=game.legal.find(c=>c.order===6);
    let text='',detail='',control='',primary='';
    if(focus>=0) {
        const cell=game.cells[focus], region=board.regions[board.districts[focus].region];
        text=district(focus);
        detail=[region.name,game.players[cell.owner]?.name,facilities[cell.facility],cell.hall?'Hall':''].filter(Boolean).join(' · ');
    }
    if(c) {
        text=destination(c)||orderName(c);
        primary=btn('confirm',orderName(c),'primary');
        if(c.maximum>c.amount) {
            control=btn('less','−','step')+`<select id="amount" aria-label="Quantity">${Array.from({length:c.maximum-c.amount+1},(_,i)=>{
                const n=c.amount+i;
                return n===c.except?'':`<option ${n===amount?'selected':''} value="${n}">${n}${[1,16].includes(c.order)?' ★':c.order===3?' dice':''}</option>`;
            }).join('')}</select>`+btn('more','+','step');
        } else if(c.amount>0&&c.order!==10) control=`<b>×${amount}</b>`;
        if(c.order===3) {
            const f=call('forecast',c.from,c.to,amount,0,0);
            detail=`Next roll · ${Math.round(100*f.hit)}% hit · ${Math.round(100*f.capture)}% capture`;
        }
        if(c.order===1) detail=`Receive ${catalog.starTrades[amount]} troops`;
        if(c.order===2) detail='Rehire for 2 stars';
        if(c.order===4) detail=active().help;
        if(c.order===16) detail=orderName(c);
        if(c.order===13) detail=`Leave ${amount} in ${district(c.to)}`;
    } else if(source>=0) detail='Choose a highlighted destination';
    if(!text) {
        text=game.pendingRegion>=0?'Choose a town hall site':[
            game.draft?'Select a district to reinforce':'Ready to attack',
            'Choose an attacking district','Move troops or end turn','Select a council order','',
            'Claim a free district','Deploy your troops','Reinforce a neutral faction','Position your commander'
        ][game.phase];
    }
    return `<div class="focus"><b>${text}</b><small>${detail}</small></div>
        ${control?'<div class="quantity">'+control+'</div>':''}
        <div class="actions">${btn('orders','Orders')}${choice||focus>=0?btn('clear','Clear'):btn('hint','Hint','mint')}
        ${primary||(end?btn('end',orderName(end),'primary'):'')}</div>`;
}
function render() {
    const p=active(),finished=game.winner>=0;
    document.querySelector('#round').textContent='ROUND '+game.round+(game.finalRound?' / '+game.finalRound:'');
    document.querySelector('#phase').textContent=game.pendingRegion>=0?'Town hall':
        game.phaseName+(game.draft>0&&[0,6,7].includes(game.phase)?' · '+game.draft+' left':'');
    const targets=new Set();
    if(p.human&&(!table||game.current===1)) for(const c of game.legal) {
        if(isGlobal(c)) continue;
        if(!isPair(c)) targets.add(c.to);
        else if(source<0) targets.add(c.from);
        else if(source===c.from) targets.add(c.to);
    }
    map.paint(game,source,focus,targets);
    const winners=game.players.filter((_,i)=>i===game.winner||(game.cardWinners&(1<<i)));
    document.querySelector('#panel').innerHTML=`
        ${btn('stats',`<img src="card${cardId(p)}.png" alt=""><div><b>${p.leader}</b>
            <small>${p.human?'Player '+(game.current+1):'Computer'} · ${p.name}</small></div>
            <span>${p.stars} ★ &nbsp; ${p.halls} ⚑</span>`,'status')}
        <div class="feedback" role="status">${storageFailed?'Autosave unavailable. ':''}${game.message}</div>
        ${guided&&!finished&&p.human?btn('iris','IRIS · '+guidance(),'guide'):''}
        ${finished?`<div class="focus">${winners.map(p=>p.name).join(' & ')} won</div>
            <div class="actions">${btn('stats','Results')}${btn('home','Main menu','primary')}</div>`:
        p.human?actionPanel():`<div class="focus">Computer turn</div>
            <div class="actions">${btn('menu','Pause')}${btn('speed',fast?'Normal speed':'Fast forward','mint')}</div>`}`;
    schedule();
}
function stats() {
    modal('Match report',`<p>${game.operation?operationNames[game.operation]:game.conquest?'Control every district':`Hold ${game.hallsToWin} town halls`} · Round ${game.round}</p>`+
        game.players.map((p,i)=>`<article><b style="color:${hex(p)}">${p.name}</b>
        ${game.mayor===i?' · Mayor':''}${game.outlaw===i?' · Outlaw':''}
        <p>${p.owned} districts · ${p.troops<0?"?":p.troops} troops · ${p.stars} ★ · ${p.halls} ⚑</p>
        ${p.neutral?'':`<small>${p.leader} · ${p.ability}</small>${p.help}`}</article>`).join('')+
        game.treaties.map(t=>`<p>${game.players[t.from].name} → ${game.players[t.to].name} · ${t.stars} ★ until round ${t.ends}</p>`).join('')+
        (game.mission<0?'':goals(game.mission,game.medals)));
}
function menu() {
    modal('Paused',btn('close','Continue','primary wide')+btn('stats','Match report','row')+
        (table?btn('home','Disconnect LAN','row'):btn('saves','Save & restore','row')+(game.portable?btn('transfer','Transfer a save','row'):''))+btn('badges','Achievements','row')+
        (game.winner<0&&active().human?btn('iris','Ask IRIS','row'):'')+
        btn('help','How to play','row')+btn('speed',fast?'Normal AI speed':'Fast AI turns','row')+
        btn('mediaPanel','Presentation & soundtrack','row')+
        (game.mission>=0?btn('goals','Mission goals','row'):'')+
        (storageFailed?'<p>Autosave unavailable. Leaving will lose this game.</p>':'<p>Saved on this device after every order.</p>')+
        btn('home','Main menu','row'));
}
function help() {
    modal('How to play',`<p>Control every district in a borough to place a town hall. Hold the target number of halls or eliminate your rivals to win. In Conquest, take every district.</p>
    <h3>Draft</h3><p>Tap a highlighted district, choose a troop count and tap Deploy. Trade stars or build facilities through Orders. Advance when your reserves run out.</p>
    <h3>Attack</h3><p>Tap your stack and a highlighted enemy. Set the dice limit and roll. Ties favor the defender. After capturing, use Orders to change the split.</p>
    <h3>Fortify</h3><p>Move troops once, leaving at least one behind, then end your turn. The mayor chooses a council action.</p>
    <h3>Map</h3><p>Hold a district to inspect it. Pinch to zoom, drag to pan, and twist two fingers to rotate the city. Tap 2D for the flat map. Numbers show troops. ★ marks commanders, ⚑ halls and ◆ shields. M, B and R mark military bases, broadcast towers and missile bases.</p>
    <p>Hint previews a suggested order. Orders lists all legal actions by name. Tap the commander for standings and abilities.</p>`);
}
function stepAmount(delta){
    const select=document.querySelector('#amount');
    const next=select.options[select.selectedIndex+delta];
    if(next){amount=Number(next.value);render();}
}
const actions={
    less(){stepAmount(-1);}, more(){stepAmount(1);},
    close,help,menu,cards,cities,settings,home,orders,hint,stats,
    done:home,match(){options.mission=-1;home();},campaign(){actions.mission(0);},
    city(i){options.home=-1;options.city=i;home();},card(i){options.card=i;home(true);radio(i,'select');},
    mission(i){
        options.mission=i;
        const allowed=catalog.missions[i].factions;
        if(!allowed.includes(options.card)) options.card=allowed[0];
        home();
    },
    goals(){const n=game?game.mission:options.mission;modal('Mission goals',goals(n,chapterMedals(n)));},
    resume(){start(true);},
    start(){
        if(saved(slot(options.mission))&&!saved(slot(options.mission)).finished) modal('Replace saved match?',`<p>Starting over replaces the current ${options.mission<0?'local match':'mission checkpoint'}.</p>`+
            btn('replace','Replace and start','primary wide'));
        else start(false);
    },
    replace(){start(false);},
    speed(){fast=!fast;if(fast)map.stopClash?.();sheet.close();render();},
    choose(i){choose(game.legal[i]);sheet.close();render();},
    clear(){resetFocus();render();},
    confirm(){play({...choice,amount});},
    end(){play(game.legal.find(c=>c.order===6));},
    in(){map.change(1.45);},out(){map.change(1/1.45);},fit(){map.change(0);}
};
let lastOrderTime=-Infinity,lastButton;
document.addEventListener('click',e=>{
    const b=e.target.closest('button[data-do]');
    if(!b) return;
    // A double tap must not trigger a fresh roll or end the next phase.
    if(['confirm','end'].includes(b.dataset.do)){
        const command=b.dataset.do==='confirm'?choice?.order:'end';
        if(e.isTrusted&&lastButton===command&&e.timeStamp-lastOrderTime<300)return;
        lastButton=command;
        lastOrderTime=e.timeStamp;
    } else lastOrderTime=-Infinity;
    try {actions[b.dataset.do](Number(b.dataset.val));} catch(err) {fail(err);}
});
document.addEventListener('change',e=>{
    const el=e.target;
    if(el.id==='amount'){amount=Number(el.value);render();return;}
    const key=el.dataset.key;
    if(!key) return;
    options[key]=el.type==='checkbox'?el.checked:Number(el.value);
    if(key==='manual')settings();
    if(key==='seats'){
        options.humans=Math.min(options.humans,options.seats);
        if(options.seats===2) options.manual=false;
        else options.neutrals=0;
        settings();
    }
});
sheet.oncancel=e=>{e.preventDefault();close();};
window.gameBack=()=>{
    if(cinema.open) endCinema();
    else if(sheet.open) close();
    else if(game) menu();
    else return false;
    return true;
};
function init() {createRisk().then(module=>{
    engine=module;
    catalog=call('catalog');
    home();
}).catch(err=>{screenEl.textContent='Could not load the game. '+err.message;});}
