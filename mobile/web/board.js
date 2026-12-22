// Geometry is immutable during a match. Only change SVG attributes as orders arrive.
function createBoard(host, board, select, inspect) {
    const NS = 'http://www.w3.org/2000/svg';
    function add(parent, tag, attrs = {}) {
        const el = document.createElementNS(NS, tag);
        for (const [key, value] of Object.entries(attrs)) el.setAttribute(key, value);
        parent.appendChild(el);
        return el;
    }
    const svg = add(host, 'svg', {role:'img', 'aria-label':board.city + ' districts'});
    const points = board.districts.flatMap(d => d.contours.flat());
    const x = points.map(p => p[0]), y = points.map(p => p[1]);
    const left = Math.min(...x)-5, top = Math.min(...y)-6;
    const width = Math.max(...x)+5-left, height = Math.max(...y)+6-top;
    const group = add(svg, 'g');
    function path(rings) {
        return rings.map(r => 'M'+r.map(([x,y])=>x.toFixed(2)+','+y.toFixed(2)).join('L')+'Z').join('');
    }
    const shapes = board.districts.map((d,i) =>
        add(group, 'path', {d:path(d.contours), 'data-id':i, 'fill-rule':'evenodd'}));
    for (const {start,end} of board.trade_routes)
        add(group,'line',{x1:start[0],y1:start[1],x2:end[0],y2:end[1],class:'route'});
    const marks = board.districts.map((d,i) => {
        const marker = add(group, 'g', {transform:`translate(${d.center})`, 'data-id':i});
        const circle = add(marker, 'circle', {r:4.25});
        const count = add(marker, 'text', {y:1.7});
        const badge = add(marker, 'text', {y:-4.9,class:'badge'});
        return {circle,count,badge};
    });
    let zoom=1, cx=left+width/2, cy=top+height/2;
    const clamp = (v,lo,hi) => Math.max(lo,Math.min(hi,v));
    function draw() {
        const w=width/zoom,h=height/zoom;
        cx=clamp(cx,left+w/2,left+width-w/2);
        cy=clamp(cy,top+h/2,top+height-h/2);
        svg.setAttribute('viewBox',`${cx-w/2} ${cy-h/2} ${w} ${h}`);
    }
    function change(factor) {
        zoom=clamp(zoom*factor,1,4);
        draw();
    }
    const touches=new Map();
    let tap=null;
    function gesture() {
        const [a,b=a]=touches.values();
        return {x:(a.x+b.x)/2, y:(a.y+b.y)/2, distance:Math.max(8, Math.hypot(a.x-b.x,a.y-b.y))};
    }
    svg.onpointerdown=e=>{
        svg.setPointerCapture(e.pointerId);
        touches.set(e.pointerId,{x:e.clientX,y:e.clientY});
        tap=touches.size===1 ? {x:e.clientX,y:e.clientY,id:e.target.closest('[data-id]')?.dataset.id} : null;
        const target=tap;
        if(tap&&inspect)setTimeout(()=>{
            if(target!==tap||!svg.isConnected||target.id===undefined)return;
            tap=null;
            inspect(Number(target.id));
        },480);
        // Expand tiny counter targets without overriding a direct hit on a counter.
        if(tap&&!e.target.closest('g[data-id]')){
            let radius=20;
            marks.forEach(({circle},i)=>{
                const r=circle.getBoundingClientRect();
                const distance=Math.hypot(tap.x-r.left-r.width/2,tap.y-r.top-r.height/2);
                if(distance<radius){tap.id=i;radius=distance;}
            });
        }
    };
    svg.onpointermove=e=>{
        if (!touches.has(e.pointerId)) return;
        if (tap && Math.hypot(e.clientX-tap.x,e.clientY-tap.y)<6) return;
        tap=null;
        const before=gesture();
        touches.set(e.pointerId,{x:e.clientX,y:e.clientY});
        const after=gesture(), rect=svg.getBoundingClientRect();
        const scale=zoom*Math.min(rect.width/width,rect.height/height);
        const next=clamp(zoom*after.distance/before.distance,1,4);
        cx+=(before.x-after.x+(after.x-rect.left-rect.width/2)*(1-zoom/next))/scale;
        cy+=(before.y-after.y+(after.y-rect.top-rect.height/2)*(1-zoom/next))/scale;
        zoom=next;
        draw();
    };
    svg.onpointercancel=e=>{touches.delete(e.pointerId);tap=null;};
    svg.onpointerup=e=>{
        touches.delete(e.pointerId);
        if (tap&&Math.hypot(e.clientX-tap.x,e.clientY-tap.y)<8) select(tap.id===undefined ? -1 : Number(tap.id));
        tap=null;
    };
    draw();
    return {change,paint(game,from,to,targets) {
        game.cells.forEach((c,i)=>{
            const p=game.players[c.owner], active=i===from||i===to;
            const color=p?'#'+p.color.toString(16).padStart(6,'0'):'#54717a';
            const highlighted=targets.has(i);
            const stroke=active?'#ffdb78':highlighted?'#aaFFe8':'#0d2631';
            shapes[i].setAttribute('fill',color);
            shapes[i].setAttribute('fill-opacity',active?1:highlighted?.82:.56);
            shapes[i].setAttribute('stroke',stroke);
            shapes[i].setAttribute('stroke-width',active?.96:highlighted?.53:.33);
            const {circle,count,badge}=marks[i];
            circle.setAttribute('stroke',active||highlighted?stroke:color);
            circle.setAttribute('fill',active?'#ffdb78':'#10212c');
            count.setAttribute('fill',active?'#071921':'white');
            count.textContent=c.hidden?'?':c.troops||'·';
            badge.textContent=(p?.commander===i?'★':'')+(c.hall?'⚑':'')+
                ['','M','B','R'][c.facility]+(c.shield?'◆':'');
        });
    }};
}
