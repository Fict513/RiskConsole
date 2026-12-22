'use strict';
const weekNumber=()=>Math.floor((Date.now()/86400000+3)/7);
const operationNames=['','Control more than half the districts','Hold two halls and five stars','Hold two halls and eight districts'];
let radioVoice,lastRadio=-Infinity;
function radio(card,event) {
    if(!prefs.radio||prefs.mute||!prefs.dialogue||document.hidden||interrupted||cinema.open)return;
    if(prefs.radio===2&&game&&!game.players.some(p=>p.human&&cardId(p)===card))return;
    if(event==='battle'&&(fast||performance.now()-lastRadio<6500))return;
    lastRadio=performance.now();
    radioVoice?.pause();
    const voice=radioVoice=new Audio('radio_'+card+'_'+event+'.wav');
    voice.volume=prefs.dialogue/100;
    voice.play().catch(()=>{});
}
document.addEventListener('visibilitychange',()=>{if(document.hidden)radioVoice?.pause();});
function service(card){
    const count=prefs.wins?.[card]||0;
    return count?'<span class="rank grade'+(count>=15?3:count>=5?2:1)+'">★ '+count+'</span>':'';
}
function radioEvent(before,cmd) {
    if(game.winner>=0){
        const side=game.players[game.winner];
        if(side.human&&!game.spectator&&(!table||game.winner===1)){
            const card=cardId(side);
            prefs.wins??={};prefs.wins[card]=(prefs.wins[card]||0)+1;
            storeOptions();
            radio(card,'win');
        } else if(!game.spectator)radio(cardId(game.players[table?1:game.hero]),'loss');
    }else if([3,11].includes(cmd.order)&&!game.cells[cmd.to].hidden)
        radio(cardId(before.players[before.current]),'battle');
}
function installMatch(next,key) {
    const initial=!game||game.board!==next.board;
    game=next;journal=call('portable').text;currentSlot=key;guided=false;
    if(!table)save();
    if(initial){
        stopPortrait();finishReaction();sheet.close();setupMusic=false;
        map?.destroy?.();board=maps[game.board];fast=false;
        showBoard();
    } else {sheet.close();resetFocus();render();}
}
function mobileLab() {
    const pad=Array.from(navigator.getGamepads?.()||[]).find(Boolean);
    const toggle=(k,title)=>'<label>'+title+'<input type="checkbox" data-pref="'+k+'" '+(prefs[k]?'checked':'')+'></label>';
    modal('Mobile settings',
        btn('galaxy','Galaxy S25 · High / Adaptive / 120 FPS','row mint')+
        '<p>120 FPS is a target. WebView, display and power limits apply.</p>'+
        toggle('metrics','Show frame rate and thermal state')+
        '<label>Weather<select data-pref="weather">'+['Clear','Daylight cycle','Rainstorm','Sea fog'].map((s,i)=>
            '<option value="'+i+'" '+(prefs.weather===i?'selected':'')+'>'+s+'</option>').join('')+'</select></label>'+
        '<label>Gesture sensitivity<input data-pref="sensitivity" type="range" min="30" max="100" value="'+prefs.sensitivity+'"></label>'+
        toggle('momentum','Gentle coast after drag')+
        '<h3>HD skyline pack</h3><p id="hdNote">'+(window.hdCities?'Installed · applied when a city opens':'Optional · import the .rchd file once to add roof details offline.')+'</p>'+
        '<input type="file" id="hdFile" accept="*/*">'+(window.hdCities?btn('removeHd','Remove HD pack','row'):'')+
        '<h3>Bluetooth gamepad</h3><p>'+(pad?safeLabel(pad.id):'Pair with the phone and press a button.')+
        '</p><p>D-pad or stick moves focus. A selects, B returns, Start opens the menu. Use bumpers to zoom and X for orders.</p>'+
        '<h3>Service record</h3><p>Win 1, 5 or 15 games with a commander to earn bronze, silver or gold.</p>'+
        catalog.cards.map((c,i)=>service(i)?'<p>'+c.leader+' '+service(i)+'</p>':'').join('')+btn('mediaPanel','Back to presentation','wide'));
    document.getElementById('hdFile').onchange=importPack;
}
function packStore(mode,value) {
    return new Promise((resolve,reject)=>{
        const open=indexedDB.open('risk-expedition',1);
        open.onupgradeneeded=()=>open.result.createObjectStore('packs');
        open.onerror=()=>reject(open.error);
        open.onsuccess=()=>{
            const db=open.result, tx=db.transaction('packs',mode==='load'?'readonly':'readwrite');
            const store=tx.objectStore('packs');
            const result=mode==='load'?store.get('skyline'):mode==='remove'?store.delete('skyline'):store.put(value,'skyline');
            tx.oncomplete=()=>{db.close();resolve(result.result);};
            tx.onabort=()=>{db.close();reject(tx.error);};
        };
    });
}
async function importPack(event){
    const file=event.target.files[0];
    if(!file)return;
    try{
        if(file.size>24000000)throw Error();
        const data=JSON.parse(await file.text());
        if(data.version!==1)throw Error();
        for(const map of maps){
            const details=data.cities[map.city];
            if(details.length!==map.districts.length)throw Error();
            for(const [v,i] of details){
                if(typeof v!=='string'||typeof i!=='string')throw Error();
                const n=atob(v).length/16,indices=atob(i);
                if(!Number.isInteger(n)||n<1||n>65535||indices.length%6)throw Error();
                for(let j=0;j<indices.length;j+=2)
                    if(indices.charCodeAt(j)+256*indices.charCodeAt(j+1)>=n)throw Error();
            }
        }
        await packStore('save',data.cities);
        window.hdCities=data.cities;
        mobileLab();
    }catch{document.querySelector('#hdNote').textContent='Could not install. Check the v0.5 pack and free space.';}
}
if(window.indexedDB)packStore('load').then(pack=>window.hdCities=pack).catch(()=>{});

// Windows owns both the dice and the journal. Guest proposals are never
// applied speculatively. Reconnects fetch the entire validated current turn.
let table=null;
function disconnectTable(){
    if(table) clearTimeout(table.timer);
    table=null;
}
function sendTable(args){
    if(!table||table.pending||game?.current!==1||game.winner>=0)return;
    table.pending=args;
    pollTable();
}
function pollTable(){
    const t=table;
    if(!t||t.busy)return;
    clearTimeout(t.timer);
    if(document.hidden){t.timer=setTimeout(pollTable,1300);return;}
    const message=[t.code,game?.tick??-1,...(t.pending||[])].join(' ');
    t.busy=true;
    t.timer=setTimeout(()=>window.lanReply('ERROR Timeout'),5500);
    if(window.RiskLAN)window.RiskLAN.exchange(t.ip,message);
    else if(window.webkit?.messageHandlers?.table)window.webkit.messageHandlers.table.postMessage({ip:t.ip,message});
    else window.lanReply('ERROR');
}
window.lanReply=line=>{
    const t=table;
    if(!t||!t.busy)return;
    line=line.trim();
    t.busy=false;clearTimeout(t.timer);
    // A newly opened socket may close before the first snapshot. Retry the
    // same turn only. If the host accepted it, its tick has already advanced.
    if(!line||line.startsWith('ERROR')){
        if(++t.failures<=2){
            t.timer=setTimeout(pollTable,450*t.failures);
            return;
        }
    }else t.failures=0;
    try {
        if(line.startsWith('RC17 ')){
            const old=game, next=call('restore',line);
            if(next.players.length!==2||!next.players.every(p=>p.human))throw Error('This is not a two-player table.');
            installMatch(next,'restored');
            if(old&&game.tick>old.tick)radioEvent(old,{order:-1});
            t.pending=null;t.retries=0;
            if(game.winner>=0)return;
        }else if(line!=='WAIT')throw Error(line==='DENIED'?'Check the LAN pairing code.':'Connection lost. Check the host address and Wi-Fi. '+(/^ERROR [a-z]+$/i.test(line)?line.substring(6):''));
        else if(t.pending&&++t.retries>4){t.pending=null;t.retries=0;game.message='Host busy. Try your order again.';render();}
        t.timer=setTimeout(pollTable,t.pending?500:1200);
    }catch(e){disconnectTable();if(game)home();fail(e);}
};
Object.assign(actions,{
    mobileLab,
    galaxy(){
        Object.assign(prefs,{quality:'high',adaptive:true,battery:false,fps:120,three:true});
        window.RiskLAN?.refreshRate(120);
        storeOptions();graphics();mediaPanel();
    },
    async removeHd(){await packStore('remove');window.hdCities=null;mobileLab();},
    transfer(){
        modal('Transfer a save',game?
            '<p>Copy this code. On Windows use Expedition → Resume from clipboard.</p><textarea readonly id="saveCode"></textarea>'+btn('copyCode','Select and copy','primary wide'):
            '<p>On Windows choose Expedition → Copy mobile transfer code. Paste the complete code here. Imported games use the restored slot.</p>'+
            '<textarea id="saveCode" placeholder="RC17 …"></textarea>'+btn('importCode','Validate & resume','primary wide'));
        if(game)document.querySelector('#saveCode').value=journal;
    },
    copyCode(){
        const field=document.querySelector('#saveCode');field.focus();field.select();
        if(!document.execCommand('copy'))navigator.clipboard?.writeText(field.value).catch(()=>{});
    },
    importCode(){
        const value=document.querySelector('#saveCode').value.trim();
        if(!value.startsWith('RC17 ')||value.length>800000)throw Error('Use a valid RC17 save code.');
        installMatch(call('restore',value),'restored');
    },
    weekly(){
        const n=weekNumber(),old=saved('weekly');
        modal('Weekly operation','<h3>'+maps[n%maps.length].city+'</h3><p>'+operationNames[1+n%3]+
            '. At round 15, districts then troops decide the result. A new operation opens Monday UTC.</p>'+
            (old&&!old.finished?btn('loadAuto','Resume '+describeRecord(old),'row',4):'')+
            btn('startWeekly',old&&!old.finished?'Replace weekly save and start':'Start operation','primary wide'));
    },
    startWeekly(){installMatch(call('week',weekNumber()),'weekly');},
    lan(){
        modal('Join LAN table','<p>On Windows choose Expedition → Host LAN table. Use a trusted private network. The match and code are sent unencrypted.</p>'+
            '<label>Host IPv4<input id="hostIp" placeholder="192.168.1.10"></label><label>Code<input id="hostCode" maxlength="6" inputmode="numeric"></label>'+
            btn('join','Connect as player 2','primary wide'));
    },
    join(){
        const ip=document.getElementById('hostIp').value.trim(),code=document.getElementById('hostCode').value.trim();
        if(!/^\d{6}$/.test(code)||!/^\d{1,3}(\.\d{1,3}){3}$/.test(ip)||ip.split('.').some(n=>+n>255)||
            !/^(10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.)/.test(ip))throw Error('Enter the private IPv4 address and six digits shown by Windows.');
        disconnectTable();table={ip,code,retries:0,failures:0};
        modal('Connecting','<p>Waiting for the Windows host…</p>');pollTable();
    }
});

let pressed=[],padAxis=0;
function padStep(pad){
    const root=cinema.open?cinema:sheet.open?sheet:screenEl;
    const items=[...root.querySelectorAll('button,select,input')].filter(b=>!b.disabled&&b.offsetWidth&&b.offsetHeight);
    const on=items.indexOf(document.activeElement);
    const buttons=pad.buttons.map(b=>b.pressed);
    const edge=i=>buttons[i]&&!pressed[i];
    let axis=pad.axes[1]||pad.axes[0]||0;
    if(Math.abs(pad.axes[0])>Math.abs(axis))axis=pad.axes[0];
    const dir=Math.abs(axis)>.55?Math.sign(axis):0;
    const move=edge(12)||edge(14)?-1:edge(13)||edge(15)?1:dir!==padAxis?dir:0;
    if(move&&items.length){
        const current=items[on];
        if(current?.tagName==='SELECT'&&(edge(14)||edge(15))){
            current.selectedIndex=Math.max(0,Math.min(current.length-1,current.selectedIndex+move));
            current.dispatchEvent(new Event('change',{bubbles:true}));
        }else items[on<0?0:(on+move+items.length)%items.length].focus();
    }else if(edge(0)){if(on>=0)items[on].click();else items[0]?.focus();}
    else if(edge(1)||edge(9))window.gameBack();
    else if(game&&root===screenEl){
        if(edge(2)&&active().human)orders();
        if(edge(4)||edge(5))map.change(edge(4)?1/1.3:1.3);
    }
    pressed=buttons;padAxis=dir;
}
setInterval(()=>{
    if(document.hidden||!catalog)return;
    const pad=Array.from(navigator.getGamepads?.()||[]).find(Boolean);
    if(pad)padStep(pad);else pressed=[];
},70);
