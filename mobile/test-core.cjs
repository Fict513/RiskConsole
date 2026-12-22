'use strict';
const assert=require('node:assert/strict');
const createRisk=require('../build/mobile/www/risk.js');
const boards=require('../build/boards/boards.json');

async function test() {
    const module=await createRisk();
    function call(name,...args) {
        return JSON.parse(module.ccall('rc_'+name,'string',args.map(x=>typeof x),args));
    }
    const {missions,cards}=call('catalog');
    assert.equal(cards.length,15);
    assert.equal(missions.length,12);
    const daily=call('preset',3,20261221,0,1);
    assert.deepEqual(call('preset',3,20261221,8,5),daily);
    assert.notDeepEqual(call('preset',3,20261222,0,1),daily);
    const phases=new Set(), orders=new Set();
    let ticks=0;
    const setups=[
        ...missions.map((m,i)=>[-1,1000+i,3,1,m.factions[0],i%4,3,i,0,0,0,-1]),
        [0,101,5,5,6,2,4,-1,7,0,10,-1],
        [1,102,2,1,7,3,5,-1,8,3,10,2],
        [2,103,4,2,8,0,4,-1,16,0,15,0],
        [3,104,2,1,9,3,4,-1,1,0,20,1],
        [4,105,3,3,5,2,3,-1,4,0,10,-1],
        [5,106,3,1,1,1,3,-1,0,0,0,-1],
        ...[0,1,2,3].map(mode=>call('preset',mode,20261221,5,5)),
        ...[3,4].map(personality=>[1,108,2,1,7,2,3,-1,8,3,10,personality])
    ];
    for(const args of setups) {
        let state=call('start',...args), journal=args.join(' ');
        assert.equal(state.cells.length,boards[state.board].districts.length);
        assert.ok(call('restore',journal+' 88 0 0 0').error);
        assert.ok(call('play',0,-1,999,100).error);
        assert.deepEqual(call('state'),state);
        for(let i=0;i<5000;i++) {
            assert.equal(state.tick,i);
            phases.add(state.phase);
            if(i%50===0||state.winner>=0) assert.deepEqual(call('restore',journal),state);
            if(state.winner>=0) break;
            const hint=call('hint');
            assert.ok(state.legal.some(c=>c.order===hint.order&&c.from===hint.from&&c.to===hint.to&&
                c.amount<=hint.amount&&c.maximum>=hint.amount&&c.except!==hint.amount));
            const move=(state.mission<0&&state.legal.find(c=>!orders.has(c.order)))||hint;
            if(move.order===3&&i%7===0) {
                const odds=call('forecast',move.from,move.to,move.amount,0,0);
                assert.ok(odds.capture>=0&&odds.capture<=1.000001);
                assert.deepEqual(call('state'),state);
            }
            orders.add(move.order);
            const command=[move.order,move.from,move.to,move.amount];
            state=call('play',...command);
            journal+=' '+command.join(' ');
            ++ticks;
        }
        assert.ok(state.winner>=0);
        assert.equal(state.legal.length,0);
    }
    const portable=[];
    for(let i=0;i<15;++i){
        let current=call('begin',i%boards.length,77800+i,4,1,i,1,3,-1,4,0,15,-1,3,2,4,1);
        assert.equal(current.players[0].card,i);
        assert.equal(current.players[0].commander,3);
        assert.ok(current.cells.every(c=>!c.hidden||(!c.troops&&!c.facility&&!c.damage)));
        assert.ok(current.cells.some(c=>c.hidden));
        for(let j=0;j<90&&current.winner<0;++j){
            const c=call('hint');
            current=call('play',c.order,c.from,c.to,c.amount);
        }
        const line=call('portable').text;
        assert.deepEqual(call('restore',line),current);
        assert.ok(call('restore',line+'1').error);
        assert.deepEqual(call('state'),current);
        portable.push(line);
    }
    for(let week=2900;week<2903;++week) {
        let state=call('week',week);
        assert.equal(state.operation,1+week%3);
        for(let i=0;i<5000&&state.winner<0;++i){
            const c=call('hint');
            state=call('play',c.order,c.from,c.to,c.amount);
        }
        assert.ok(state.winner>=0);
        const line=call('portable').text;
        assert.deepEqual(call('restore',line),state);
        portable.push(line);
    }
    if(process.env.RISK_TRANSFER_PEER){
        const result=require('node:child_process').execFileSync(process.env.RISK_TRANSFER_PEER,[],
            {input:portable.join('\n')+'\n',encoding:'utf8'}).trim().split(/\r?\n/);
        assert.equal(result.length,portable.length);
        for(const line of result){
            assert.ok(call('restore',line).portable);
            assert.equal(call('portable').text,line);
        }
        console.log('PASS 18 Windows / WebAssembly round trips');
    }
    assert.equal(orders.size,18);
    assert.equal(phases.size,9);
    console.log(`PASS ${setups.length} matches, ${ticks} commands, ${orders.size} orders, ${phases.size} phases`);
}
test().catch(err=>{console.error(err);process.exitCode=1;});
