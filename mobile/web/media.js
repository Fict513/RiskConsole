'use strict';
// The presentation observes committed match snapshots. It never advances the engine.
function mediaOptions() {
    const settings={three:true, movies:true, feeds:true, reduced:matchMedia('(prefers-reduced-motion: reduce)').matches,
        quality:'balanced',fps:60,captions:true, music:55, mute:false,effectsLevel:85,dialogue:100,
        weather:1,radio:1,sensitivity:65,momentum:true,metrics:false,battery:false,haptics:true,adaptive:true,slow:false};
    try { Object.assign(settings,JSON.parse(read('media'))); } catch {}
    return settings;
}
const prefs=mediaOptions();
window.RiskLAN?.refreshRate(prefs.fps);
let interrupted=false;
const savingPower=()=>prefs.battery||!!window.systemSaver;
function graphics(){
    map?.setGraphics?.(prefs.quality,prefs.fps,prefs.adaptive,savingPower(),prefs.slow);
}
window.powerState=enabled=>{
    window.systemSaver=enabled;
    graphics();updateFeed();syncPortrait();
};
window.audioState=paused=>{
    interrupted=paused;
    if(paused)radioVoice?.pause();
    if(paused)for(const player of sounds.values())player.pause();
    score.update();syncMovie();
};
window.addEventListener('pageshow',()=>{score.update();syncMovie();});
const portraitStill=id=>id===5?'vale-ink.png':`card${id}.png`;
const cinema=document.querySelector('#cinema');
let menuTake=-1, previewTrack='', setupMusic=false, feed=null, portrait=null;
function storeOptions() {
    const media=JSON.stringify(prefs);
    try {
        if(window.riskSaves) {
            window.webkit.messageHandlers.save.postMessage({media});
            window.riskSaves.media=media;
        } else localStorage.setItem('risk.v1.media',media);
    } catch {}
}

// Two streaming decks. Equal-length phase takes share the playhead on a transition.
const score=(()=>{
    const decks=[new Audio(),new Audio()];
    const native=window.webkit?.messageHandlers?.music;
    let selected=null, cue='', frame=0, last=0, envelope=1, unlocked=false;
    function tick(now) {
        const dt=Math.min(.12,(now-last)/1000);
        last=now;
        frame=0;
        const duck=cinema.open;
        const target=duck?.27:1;
        envelope+=(target-envelope)*(1-Math.exp(-dt/(duck?.072:.48)));
        for(const audio of decks) {
            if(!audio.dataset.track) continue;
            const dir=audio===selected?1:-1;
            audio.fade=Math.max(0,Math.min(1,audio.fade+dir*dt/.78));
            audio.volume=Math.min(1,.42*prefs.music/100*envelope*Math.sin(audio.fade*Math.PI/2));
            if(!audio.fade&&audio!==selected) {
                audio.pause();
                audio.removeAttribute('src');
                audio.load();
                delete audio.dataset.track;
            } else if(audio.fade<1||dir<0) animate();
        }
        if(Math.abs(envelope-target)>.001) animate();
    }
    function animate() {
        if(!frame) frame=requestAnimationFrame(tick);
    }
    function update() {
        if(!unlocked) return;
        if((document.hidden||interrupted||!prefs.music)&&!native) {
            for(const audio of decks) audio.pause();
            return;
        }
        let state=setupMusic?'PlayerSetup':'MainMenu', variant=Math.max(0,menuTake);
        if(game) {
            variant=game.round-1;
            if(game.winner>=0) state=game.spectator||game.humanWon?'PhaseVictory':'PhaseDefeat';
            else if(cinema.dataset.clip?.startsWith('welcome_')) state='Intro_Domination';
            else if(game.phase>=5) state='PhaseSetup';
            else state='Phase'+['Draft','Attack','Fortify','Council'][game.phase];
        }
        let choices=library.score[state], id=choices[variant%choices.length];
        if(fast&&game&&game.winner<0&&!active().human&&selected&&cue.startsWith('Phase')) {
            id=native?selected:selected.dataset.track;
            state=cue;
        }
        if(previewTrack) {id=previewTrack;state='Preview';}
        if(native) {
            const sync=cue.startsWith('Phase')&&state.startsWith('Phase')&&
                !['PhaseVictory','PhaseDefeat'].includes(state)&&library.frames[id]===library.frames[selected];
            native.postMessage({id,sync,volume:document.hidden||interrupted?0:prefs.music,duck:cinema.open});
            selected=id;
            cue=state;
            return;
        }
        const old=selected;
        if(old?.dataset.track!==id) {
            selected=decks.find(a=>a!==old);
            if(selected.dataset.track!==id) {
                const next=selected;
                const sync=old&&cue.startsWith('Phase')&&state.startsWith('Phase')&&
                    !['PhaseVictory','PhaseDefeat'].includes(state)&&library.frames[id]===library.frames[old.dataset.track];
                next.fade=0;
                next.volume=0;
                next.loop=true;
                next.dataset.track=id;
                next.onloadedmetadata=()=>{
                    if(sync&&next===selected&&old.currentTime>0) next.currentTime=old.currentTime%next.duration;
                };
                next.src=`score_${id}.m4a`;
            }
        }
        cue=state;
        if(selected.paused) selected.play().catch(()=>{});
        animate();
    }
    document.addEventListener('click',()=>{unlocked=true;update();},true);
    return {update,track:()=>selected};
})();

function discard(video) {
    if(!video) return;
    video.releaseAudio?.();
    video.onended=video.onerror=video.onplaying=video.ontimeupdate=null;
    video.pause();
    video.removeAttribute('src');
    video.load();
    video.remove();
}
function videoFor(src,muted=true) {
    const v=document.createElement('video');
    v.playsInline=true;
    v.disablePictureInPicture=true;
    v.muted=muted;
    v.preload='auto';
    v.src=src;
    return v;
}
function stopPortrait() {
    if(!portrait) return;
    const {selection,idle,destroy}=portrait;
    destroy?.();
    portrait=null;
    discard(selection);discard(idle);
}
function portraitPreview(host,id,autoplaySound=false) {
    stopPortrait();
    if(!host||prefs.reduced||!hasPerformance(id)) return;
    if(!library.portraits[id]){
        try {portrait=inkPerformance(host,id);} catch {portrait=null;}
        syncPortrait();
        return;
    }
    const selection=videoFor(`portrait_${id}_selection.mp4`,prefs.mute||!autoplaySound);
    if(autoplaySound&&!prefs.mute)mixVideo(selection,'portrait_'+id+'_selection',true);
    const idle=videoFor(`portrait_${id}_idle.mp4`);
    const state=portrait={host,selection,idle,active:selection};
    host.append(selection,idle);
    const failed=()=>{if(portrait===state) stopPortrait();};
    idle.loop=true;
    selection.onerror=idle.onerror=failed;
    selection.onplaying=()=>selection.classList.add('playing');
    idle.onplaying=()=>{
        idle.classList.add('playing');
        discard(selection);
    };
    selection.onended=()=>{
        state.active=idle;
        if(!document.hidden) idle.play().catch(failed);
    };
    if(!document.hidden) selection.play().catch(failed);
}
function syncPortrait() {
    if(!portrait) return;
    if(!portrait.host.isConnected){stopPortrait();return;}
    const hidden=document.hidden||(savingPower()&&!sheet.open&&!game)||cinema.open||(sheet.open&&!sheet.contains(portrait.host));
    if(portrait.pause) {portrait.pause(hidden);return;}
    if(hidden) portrait.active.pause();
    else if(portrait.active.paused) portrait.active.play().catch(()=>{});
}
const letter=p=>'DEBCA'[p.faction];
function updateFeed() {
    const area=document.querySelector('#phaseFeed');
    const show=area&&game&&game.winner<0&&game.phase<=2&&active().human&&
        prefs.feeds&&!savingPower()&&!prefs.reduced&&!fast&&!cinema.open;
    const name=show?`${game.phaseName}_${letter(active())}`:'';
    if(feed?.dataset.clip!==name) {
        discard(feed);feed=null;
        if(!library.films[name]) return;
        const v=feed=videoFor(`film_${name}.mp4`);
        v.loop=true;
        v.dataset.clip=name;
        v.onerror=()=>{discard(v);if(feed===v)feed=null;};
        area.append(v);
    }
    if(!feed) return;
    if(document.hidden||sheet.open) feed.pause();
    else if(feed.paused) feed.play().catch(()=>{});
}
function openingFilms(g,city) {
    if(!city.art) return [];
    const clips=['welcome_'+city.art];
    if(g.mission>=0) clips.push('objective_'+g.hallsToWin);
    return clips;
}
function eventFilms(before,cmd,after,city) {
    const place=city.art, player=before.players[before.current];
    if(after.winner>=0) {
        if(after.cardWinners&(after.cardWinners-1)) return [];
        const take='0'+(1+(after.round-1)%3);
        const won=after.humanWon||after.spectator;
        const winner=after.players[after.winner];
        const clips=[];
        if(!won) clips.push('defeat_'+take);
        else if(after.humanWon&&!after.conquest&&winner.halls>=after.hallsToWin) clips.push('victory_'+take);
        if(place) {
            const suffix=`_${place}_${letter(won?winner:after.players[after.hero])}`;
            for(const key of won?['win1','win2','win3','ending']:['ground','drone']) clips.push(key+suffix);
        }
        return clips;
    }
    if(cmd.order===7&&player.human) return ['hall'];
    if(cmd.order!==3||!place||after.cells[cmd.to].owner!==before.current) return [];
    const defender=after.players[before.cells[cmd.to].owner];
    if(!defender||defender.neutral||(!player.human&&!defender.human)) return [];
    const suffix=`_${place}_${letter(defender)}`;
    if(!defender.owned) return ['zoom_'+place,'ground'+suffix,'drone'+suffix];
    if(after.pendingRegion>=0) return ['zoom_'+place,`attack_${place}_${letter(player)}`,'defend'+suffix];
    return [];
}
// WKWebView reserves media element volume for the user. Let AVPlayer mix
// bundled files there, and keep the WebView's video as the master clock.
const nativeMixer=window.webkit?.messageHandlers?.mixer;
function mixVideo(video,stem,hasEffects,speech=false){
    video.volume=prefs.effectsLevel/100;
    if(!prefs.effectsLevel||nativeMixer)video.muted=true;
    const voice=speech&&!nativeMixer?new Audio('voice_'+stem.slice(5)+'.m4a'):null;
    if(voice)voice.volume=prefs.dialogue/100;
    let live=false;
    function sync(){
        const playing=live&&!video.paused&&!document.hidden&&!interrupted;
        if(nativeMixer){
            nativeMixer.postMessage({stem,time:video.currentTime,playing,
                effects:hasEffects?prefs.effectsLevel:0,voice:speech?prefs.dialogue:0});
        } else if(voice){
            if(!playing||video.currentTime>=voice.duration){voice.pause();return;}
            if(Math.abs(video.currentTime-voice.currentTime)>.13)voice.currentTime=video.currentTime;
            if(voice.paused)voice.play().catch(()=>{});
        }
    }
    const start=()=>{live=true;sync();},stop=()=>{live=false;sync();};
    video.addEventListener('playing',start);
    video.addEventListener('timeupdate',sync);
    const events=['pause','waiting','seeking','ended'];
    for(const event of events)video.addEventListener(event,stop);
    video.releaseAudio=()=>{
        video.removeEventListener('playing',start);
        video.removeEventListener('timeupdate',sync);
        for(const event of events)video.removeEventListener(event,stop);
        stop();
        if(voice){voice.removeAttribute('src');voice.load();}
        video.releaseAudio=null;
    };
}
let movie=null, sequence=[], afterMovie=null, manuallyPaused=false;
function endCinema() {
    discard(movie);movie=null;sequence=[];
    cinema.close();
    delete cinema.dataset.clip;
    const done=afterMovie;
    afterMovie=null;
    done?.();
    schedule();
}
function nextMovie() {
    discard(movie);movie=null;
    if(!sequence.length) {endCinema();return;}
    const name=sequence.shift(), info=library.films[name];
    cinema.dataset.clip=name;
    const video=movie=videoFor(`film_${name}.mp4`,prefs.mute);
    if(!prefs.mute)mixVideo(video,'film_'+name,info.audio,info.voice);
    const caption=cinema.querySelector('p'), bar=cinema.querySelector('progress');
    caption.textContent='';
    bar.value=0;
    video.ontimeupdate=()=>{
        bar.value=video.currentTime/info.duration;
        caption.textContent=prefs.captions&&video.currentTime>=info.start&&video.currentTime<info.end?info.text:'';
    };
    video.onended=nextMovie;
    video.onerror=()=>{if(video===movie) nextMovie();};
    cinema.querySelector('.projector').prepend(video);
    manuallyPaused=false;
    syncMovie();
    score.update();
}
function syncMovie() {
    if(!movie) return;
    const v=movie;
    const toggle=cinema.querySelector('[data-do=pauseFilm]');
    toggle.textContent=manuallyPaused?'Play':'Pause';
    if(document.hidden||interrupted||manuallyPaused) v.pause();
    else v.play().catch(err=>{
        if(v!==movie||err.name==='AbortError') return;
        if(err.name==='NotAllowedError') {manuallyPaused=true;toggle.textContent='Play';}
        else nextMovie();
    });
}
function showFilms(clips,done,title,requested=false) {
    sequence=clips.filter(name=>library.films[name]);
    if(!sequence.length||(!requested&&(!prefs.movies||prefs.reduced||fast))) {done?.();return;}
    clearTimeout(timer);
    afterMovie=done;
    cinema.querySelector('b').textContent=title;
    cinema.showModal();
    map?.setPaused?.(true);
    syncPortrait();
    updateFeed();
    nextMovie();
}
cinema.oncancel=e=>{e.preventDefault();endCinema();};
document.addEventListener('visibilitychange',syncMovie);

function mediaPanel() {
    const select=(title,key,values)=>`<label>${title}<select data-pref="${key}">${values.map(([v,name])=>
        `<option value="${v}" ${prefs[key]===v?'selected':''}>${name}</option>`).join('')}</select></label>`;
    modal('Presentation',btn('mobileLab','Camera, performance & gamepad','row mint')+
        select('Offline radio','radio',[[0,'Off'],[1,'All squads'],[2,'Your commander']])+
        select('3D graphics','quality',[['low','Low'],['balanced','Balanced'],['high','High']])+
        select('Frame target','fps',[[30,'30 FPS'],[60,'60 FPS'],[120,'120 FPS']])+
        '<p>Battery saver limits 3D to 30 FPS, reduces idle updates and pauses phase videos. It also follows system power and thermal warnings.</p>'+
        [['music','Music'],['effectsLevel','Effects'],['dialogue','Dialogue']].map(([key,title])=>
            `<label>${title}<input type="range" min="0" max="100" data-pref="${key}" value="${prefs[key]}"></label>`).join('')+
        [['adaptive','Adaptive resolution'],['battery','Battery saver'],['slow','Slow motion battles'],['haptics','Haptics'],
            ['mute','Mute effects and dialogue'],['movies','Cinematics'],['captions','Film captions'],
            ['feeds','Phase videos'],['reduced','Reduced motion']].map(([key,label])=>
            `<label>${label}<input type="checkbox" data-pref="${key}" ${prefs[key]?'checked':''}></label>`).join('')+
        '<p>Reduced motion disables automatic films and portrait playback.</p>'+
        btn('tracks','Listen to soundtrack','row')+
        (game&&board.art?btn('brief','Replay city briefing','row'):'')+
        btn('close','Done','wide primary'));
}
function tracks() {
    const stateNames={MainMenu:'Main menu',Intro_Domination:'City introduction',PlayerSetup:'Player setup',
        PhaseSetup:'Deployment',PhaseDraft:'Draft',PhaseAttack:'Attack',PhaseFortify:'Fortify',
        PhaseCouncil:'Council',PhaseVictory:'Victory',PhaseDefeat:'Defeat'};
    const seen=new Set();
    const list=[];
    for(const [cue,ids] of Object.entries(library.score)) ids.forEach((id,i)=>{
        if(seen.has(id)) return;
        seen.add(id);
        const seconds=Math.round(library.frames[id]/48000);
        const state=id===previewTrack?'▶ ':'';
        list.push(btn('track',`<b>${state}${stateNames[cue]}${ids.length>1?' '+(i+1):''}</b>
             ${Math.floor(seconds/60)}:${String(seconds%60).padStart(2,'0')}`,'row',id));
    });
    modal('Soundtrack','<p>Choose a recording to loop. Close to return to the game score.</p>'+list.join(''));
}
function savePreference(e) {
    const input=e.target, key=input.dataset.pref;
    if(!key) return;
    prefs[key]=key==='quality'?input.value:['radio','fps','weather'].includes(key)||input.type==='range'?Number(input.value):input.checked;
    if(key==='fps')window.RiskLAN?.refreshRate(prefs.fps);
    if((key==='mute'&&prefs.mute)||(key==='radio'&&!prefs.radio))radioVoice?.pause();
    if(['metrics','weather'].includes(key))graphics();
    if(['quality','fps','adaptive','battery','slow'].includes(key))graphics();
    if(key==='mute'&&prefs.mute) for(const player of sounds.values()) player.pause();
    if(key==='reduced') {
        map?.setReduced?.(prefs.reduced);
        if(prefs.reduced) stopPortrait();
        else if(!game) {
            portraitPreview(document.querySelector('.portrait'),options.card);
            syncPortrait();
        }
        const replay=document.querySelector('[data-do=replayPortrait]');
        if(replay) replay.hidden=prefs.reduced;
    }
    storeOptions();
    score.update();
    updateFeed();
}
document.addEventListener('input',savePreference);

function dossier() {
    const id=options.card,c=catalog.cards[id];
    modal(c.leader,`<div class="dossier"><div class="portrait"><img src="${portraitStill(id)}" alt=""></div>
        <div><small>${c.name}</small><h3>${c.ability}</h3><p>${c.help}</p>
        ${btn('replayPortrait','Replay animation','mint wide')}</div></div>`);
    portraitPreview(sheet.querySelector('.portrait'),id,true);
}
function mountBoard(three) {
    const host=document.querySelector('#map');
    map?.destroy?.();
    host.querySelector('svg')?.remove();
    const controls=host.querySelector('aside');
    controls.innerHTML=btn('viewMode',three?'2D':'3D','mint')+(three?btn('rotate','↻'):'')+
        btn('out','−')+btn('fit','Fit')+btn('in','+');
    const flat=()=>{
        if(!host.isConnected) return;
        mountBoard(false);
        render();
    };
    if(three) {
        try {
            map=createCity(host,board,tap,flat,inspect);
            graphics();
            map.setReduced(prefs.reduced);
            return;
        } catch {controls.innerHTML=btn('viewMode','3D','mint')+btn('out','−')+btn('fit','Fit')+btn('in','+');}
    }
    map=createBoard(host,board,tap,inspect);
}
Object.assign(actions,{
    mediaPanel,tracks,replayPortrait:dossier,
    track(id){
        previewTrack=String(id);
        if(!prefs.music) {prefs.music=55;storeOptions();}
        tracks();
        score.update();
    },
    brief(){close();showFilms(openingFilms(game,board),null,board.city+' · IRIS',true);},
    skip(){endCinema();},
    pauseFilm(){manuallyPaused=!manuallyPaused;syncMovie();},
    rotate(){map.rotate?.(30);},
    viewMode(){prefs.three=!map.rotate;storeOptions();mountBoard(prefs.three);render();}
});
init();
