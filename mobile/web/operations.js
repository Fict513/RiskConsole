'use strict';
// The journal is authoritative. Named snapshots stay immutable until explicitly replaced.
const slot=m=>m<0?'match':'campaign'+m;
const chapterMedals=i=>Number((BigInt(medals)>>BigInt(5*i))&31n);
let currentSlot='match',guided=false,achievements=Number(read('achievements'))||0;
function persist(update) {
    if(window.riskSaves) {
        window.webkit.messageHandlers.save.postMessage(update);
        Object.assign(window.riskSaves,update);
    } else {
        for(const [key,value] of Object.entries(update))localStorage.setItem('risk.v1.'+key,value);
    }
}
function snapshot(name='') {
    return JSON.stringify({name,journal,history:game.history,board:game.board,round:game.round,
        finished:game.winner>=0,guided});
}
function saved(key) {
    try {
        const record=JSON.parse(read(key));
        if(typeof record?.journal==='string'&&typeof record.history==='string'&&
           Number.isInteger(record.board)&&maps[record.board]&&Number.isInteger(record.round))return record;
    } catch {}
    return null;
}
function save() {
    try {
        // Chapter seven crosses the 32-bit boundary of JavaScript bitwise arithmetic.
        medals=BigInt(medals)|BigInt(game.earnedMedals);
        achievements|=game.achievements;
        const update={medals:String(medals),achievements:String(achievements)};
        const old=saved(currentSlot);
        if(old&&old.history!==game.history)update[currentSlot+'.bak']=JSON.stringify(old);
        update[currentSlot]=snapshot();
        persist(update);
        storageFailed=false;
    } catch {storageFailed=true;}
}
function recover(key) {
    let next,old,backup=false;
    for(const candidate of [key,key+'.bak']){
        old=saved(candidate);
        if(!old)continue;
        try {
            const result=call('restore',old.journal);
            if(result.history===old.history&&result.board===old.board){
                next=result;backup=candidate!==key;break;
            }
        } catch {}
    }
    if(!next){
        if(game)call('restore',journal);
        throw Error('This checkpoint could not be replayed. Try another snapshot in Save & restore.');
    }
    game=next;journal=old.journal;guided=!!old.guided;
    currentSlot=key.startsWith('named')?'restored':key;
    if(key.endsWith('.bak'))currentSlot=key.slice(0,-4);
    if(backup||key.endsWith('.bak')){
        game.message='Recovered the previous checkpoint.';
        try {persist({[currentSlot]:snapshot()});storageFailed=false;}catch{storageFailed=true;}
    } else if(key.startsWith('named'))save();
}
const checkpointNames={match:'Local match',daily:'Daily',training:'Training',restored:'Restored',weekly:'Weekly operation'};
function checkpoints(){
    return [...Object.entries(checkpointNames),...catalog.missions.map((mission,i)=>[slot(i),mission.title])];
}
const safeLabel=name=>String(name||'').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
function describeRecord(record){
    return maps[record.board].city+' · Round '+record.round+(record.finished?' · Finished':'');
}
function saves(){
    let html='<p>Snapshots stay on this device. Loading a named game uses a separate autosave.</p>';
    for(let i=0;i<3;i++){
        const item=saved('named'+i);
        html+='<article><b>'+(i+1)+' · '+(item?safeLabel(item.name):'Empty slot')+'</b>'+
            (item?btn('loadNamed',describeRecord(item),'row',i):'')+
            (game?btn('nameSave',item?'Replace snapshot':'Save here','row mint',i):'')+'</article>';
    }
    html+='<h3>Automatic checkpoints</h3>';
    checkpoints().forEach(([key,title],i)=>{
        const item=saved(key), backup=saved(key+'.bak');
        if(!item&&!backup)return;
        html+='<article><b>'+title+'</b>'+(item?btn('loadAuto',describeRecord(item),'row',i):'')+
            (backup?btn('loadBackup','Previous · '+describeRecord(backup),'row',i):'')+'</article>';
    });
    modal('Save & restore',html);
}
function badges(){
    const count=achievements.toString(2).split('1').length-1;
    modal('Achievements · '+count+'/'+catalog.achievements.length,catalog.achievements.map((label,i)=>
        '<article class="'+(achievements&(1<<i)?'earned':'')+'">'+(achievements&(1<<i)?'★ ':'☆ ')+label+'</article>').join(''));
}
const today=()=>Number(new Date().toISOString().slice(0,10).replaceAll('-',''));
function operations(){
    const date=today(), daily=call('preset',3,date,options.card,options.city);
    const previous=saved('daily')||saved('daily.bak'), training=saved('training')||saved('training.bak');
    modal('Play more',
        btn('weekly','Weekly operation · '+maps[weekNumber()%maps.length].city,'row mint')+
        btn('lan','Join LAN table','row')+
        btn('transfer','Transfer a save','row')+
        btn('saves','Save & restore','row')+btn('badges','Achievements','row')+
        '<h3>First match</h3><p>Learn the controls in London with IRIS. Your local match stays saved.</p>'+
        (training&&!training.finished?btn('loadAuto','Resume training','row',2):'')+
        btn('preset','Guided match','row mint',4)+
        '<h3>Daily challenge</h3><p>'+date+' UTC · '+maps[daily[0]].city+' · '+catalog.cards[daily[4]].leader+
        ' · '+(daily[2]-1)+' rivals · Hard · 15 rounds</p>'+
        (previous&&!previous.finished?btn('loadAuto','Resume daily · '+describeRecord(previous),'row',1):'')+
        btn('preset','Play today’s challenge','row mint',3)+
        '<h3>'+maps[options.city].city+' · '+catalog.cards[options.card].leader+'</h3>'+
        ['Quick · Duel for two halls in 10 rounds','Survival · Four aggressive rivals, 10 rounds',
         'Domination · Four factions, connected supply lines'].map((text,i)=>btn('preset',text,'row',i)).join(''));
}
function preset(mode,replace=false){
    const key=mode===4?'training':mode===3?'daily':'match';
    const old=saved(key);
    if(!replace&&old&&!old.finished){
        modal('Restart '+(key==='match'?'local match':key)+'?',
            '<p>This replaces '+describeRecord(old)+'. Other saves stay on your device.</p>'+
            btn('replacePreset','Replace and start','wide primary',mode));
        return;
    }
    const args=mode===4?call('preset',0,137,5,maps.findIndex(b=>b.city==='London')):
        call('preset',mode,mode===3?today():Math.floor(Math.random()*2147483647),options.card,options.city);
    if(mode===4)args[5]=0;
    start(false,args,key);
}
function guidance(){
    if(game.pendingRegion>=0)return 'Place a hall in the highlighted borough.';
    if(choice)return 'Check '+orderName(choice)+' and confirm, or clear to choose again.';
    if(source>=0)return 'Tap a highlighted destination.';
    if(game.phase===0&&!game.draft)return 'When ready, advance to the attack phase.';
    return ['Tap a highlighted district to deploy reserves.','Attack from a stack with at least two troops.',
        'Move troops to protect a border or end your turn.','Choose a council action in Orders.',
        'Review the result.','Claim a free district.','Place troops to cover a border.',
        'Strengthen a neutral district.','Position your commander.'][game.phase]||'Open Orders to see your choices.';
}
function iris(){
    modal('IRIS · '+game.phaseName,'<p>'+guidance()+'</p><p>Hold a district to inspect it. Preview highlights an order. You decide whether to commit it.</p>'+
        btn('suggest','Preview an order','wide primary')+(guided?btn('graduate','Turn off guidance','row'):''));
}
function inspect(i){
    const districtInfo=board.districts[i];
    if(!districtInfo||sheet.open||cinema.open||document.hidden)return;
    const cell=game.cells[i],region=board.regions[districtInfo.region],owner=game.players[cell.owner];
    feedback(1);
    if(cell.hidden)return modal(districtInfo.name,'<p>Beyond your scouts. Move into a neighboring district to see its forces.</p>');
    modal(districtInfo.name,'<p>'+region.name+' · +'+region.bonus+' troops for control</p><h3>'+
        (owner?.name||'Unclaimed')+' · '+cell.troops+' troops</h3><p>'+
        [owner?.commander===i?owner.leader:'',cell.hall?'Hall':'',facilities[cell.facility],cell.shield?'Shield':''].filter(Boolean).join(' · ')+
        '</p><h3>Connected districts</h3><p>'+districtInfo.links.map(link=>district(link.to)).join(', ')+'</p>');
}
function feedback(level){
    if(!prefs.haptics||document.hidden)return;
    const native=window.webkit?.messageHandlers?.impact;
    if(native)native.postMessage(level);
    else navigator.vibrate?.([9,16,32][level]);
}
let responseTimer=0,responsePose=null;
function finishReaction(){
    clearTimeout(responseTimer);
    responsePose?.destroy?.();
    discard(responsePose?.video);
    responsePose=null;
    document.querySelector('.reaction')?.remove();
}
function react(before,cmd){
    finishReaction();
    if(fast)return;
    let p,mood,text;
    if(game.winner>=0){
        const won=game.humanWon||game.spectator;
        p=game.players[won?game.winner:game.hero];mood=won?'win':'defeat';text=won?'Victory':'Defeat';
    } else if(cmd.order===3&&before.cells[cmd.to].owner!==game.cells[cmd.to].owner){
        p=before.players[before.cells[cmd.to].owner];mood='loss';text='Lost '+district(cmd.to);
    }
    if(!p||p.neutral)return;
    const id=cardId(p),notice=document.createElement('div');
    notice.className='reaction '+mood;
    notice.innerHTML='<div class="portrait"><img src="'+portraitStill(id)+'" alt=""></div><div><small>'+p.leader+'</small><b>'+text+'</b></div>';
    document.getElementById('map').append(notice);
    const host=notice.firstChild;
    if(!prefs.reduced&&!savingPower()){
        if(library.portraits[id]){
            const video=videoFor('portrait_'+id+(mood==='win'?'_selection':'_idle')+'.mp4');
            responsePose={video};host.append(video);
            video.onplaying=()=>video.classList.add('playing');video.play().catch(()=>{});
        }else try {responsePose=inkPerformance(host,id,mood);}catch{}
        notice.animate([{opacity:0,transform:'translateY(-6px)'},{opacity:1,transform:'none'}],{duration:360});
    }
    responseTimer=setTimeout(finishReaction,mood==='loss'?2350:3800);
}
Object.assign(actions,{
    operations,preset,saves,badges,iris,
    suggest(){close();hint();},graduate(){guided=false;save();close();render();},
    replacePreset(i){preset(i,true);},
    loadNamed(i){start(true,null,'named'+i);},
    loadAuto(i){start(true,null,checkpoints()[i][0]);},
    loadBackup(i){start(true,null,checkpoints()[i][0]+'.bak');},
    nameSave(i){
        modal('Name snapshot','<label>Name <input id="saveName" maxlength="32" type="text"></label>'+
            btn('storeNamed','Save snapshot','wide primary',i));
        document.querySelector('#saveName').value=saved('named'+i)?.name||board.city+' · '+game.round;
    },
    storeNamed(i){
        const name=document.querySelector('#saveName').value.trim()||board.city;
        persist({['named'+i]:snapshot(name)});saves();
    }
});
