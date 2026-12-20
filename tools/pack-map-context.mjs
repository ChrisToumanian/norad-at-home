// Build the optional offline relief, highway and named summit layer.
// See third_party/maps/README.md for the three Natural Earth archives.
import fs from 'node:fs';
import path from 'node:path';
const [, , folder, output='third_party/maps/context.bin']=process.argv;
const read=name=>fs.readFileSync(path.join(folder,name));
const tiles=Array.from({length:120*60},()=>({roads:[],summits:[]}));
const clamp=(x,hi)=>Math.max(0,Math.min(hi,x));
const word=n=>[n&255,n>>8];
function table(name,each){
    const db=read(name+'.dbf'), shp=read(name+'.shp');
    const start=db.readUInt16LE(8), stride=db.readUInt16LE(10), fields={};
    for(let offset=32,pos=1;db[offset]!==13;offset+=32){
        const key=db.toString('ascii',offset,offset+11).replaceAll('\0','').trim();
        const len=db[offset+16];fields[key]=[pos,len];pos+=len;
    }
    let cursor=100;
    for(let row=0;row<db.readUInt32LE(4);row++){
        const bytes=shp.readUInt32BE(cursor+4)*2;
        if(db[start+row*stride]!==42)each(key=>{
            const [at,size]=fields[key], pos=start+row*stride+at;
            return db.toString('utf8',pos,pos+size).trim();
        },shp.subarray(cursor+8,cursor+8+bytes));
        cursor+=8+bytes;
    }
}
const coordinate=(x,cell)=>Math.round(clamp((x-cell*3)/3,1)*2048);
// The optional transport atlas uses the same grid and quantization as
// roads. Keep it separate so normal terrain builds need no new inputs.
// Keep the global route network in a separately credited data resource.
// The GeoPackage contains short edges. Join only two-way nodes so we
// preserve every junction and avoid a break in the dash pattern per edge.
if(process.argv[4]==='--sea'){
    const {DatabaseSync}=await import('node:sqlite');
    const db=new DatabaseSync(path.join(folder,'marnet_plus_5km.gpkg'),{readOnly:true});
    const nodes=new Map(),edges=[];
    function node(x,y){
        const key=x+','+y;
        if(!nodes.has(key))nodes.set(key,{xy:[x+180,y+90],edges:[]});
        return nodes.get(key);
    }
    for(const {geometry} of db.prepare('SELECT geometry FROM type ORDER BY fid').iterate()){
        const b=Buffer.from(geometry);
        const start=8+[0,32,48,48,64][(b[3]>>1)&7];
        const order=b[start]?'LE':'BE';
        const count=b['readUInt32'+order](start+5);
        if(b['readUInt32'+order](start+1)!==2 || start+9+count*16!==b.length)
            throw Error('Expected a 2D LineString');
        let prev;
        for(let i=0;i<count;i++){
            const offset=start+9+i*16;
            const p=node(b['readDouble'+order](offset),b['readDouble'+order](offset+8));
            if(prev && prev!==p && Math.abs(prev.xy[0]-p.xy[0])<180){
                const edge={a:prev,b:p};
                edges.push(edge);prev.edges.push(edge);p.edges.push(edge);
            }
            prev=p;
        }
    }
    db.close();
    function trace(p,edge){
        const line=[p.xy];
        while(edge && !edge.used){
            edge.used=true;
            p=edge.a===p?edge.b:edge.a;
            line.push(p.xy);
            if(p.edges.length!==2)break;
            edge=p.edges.find(e=>!e.used);
        }
        road(line,3,.004);
    }
    for(const p of nodes.values())if(p.edges.length!==2)
        for(const edge of p.edges)if(!edge.used)trace(p,edge);
    for(const edge of edges)if(!edge.used)trace(edge.a,edge);
    writeRoutes('SEA1');
    process.exit(0);
}
if(process.argv[4]==='--transport'){
    table('ne_10m_railroads',(get,shp)=>{
        if(get('featurecla')==='Railroad')readLines(shp,+get('scalerank')<=7?1:0);
    });
    table('ne_10m_railroads_north_america',(get,shp)=>{
        if(get('featurecla')==='Railroad')readLines(shp,0);
    });
    table('ne_10m_roads',(get,shp)=>{
        if(get('featurecla')==='Road' && get('type')==='Secondary Highway' &&
           +get('scalerank')>4 && get('expressway')!=='1')readLines(shp,2);
    });
    const lanes=JSON.parse(read('lanes.geojson'));
    for(const {geometry:g,properties:p} of lanes.features){
        if(!['Traffic Separation Schemes/Traffic Lanes','Shipping Fairways Lanes and Zones'].includes(p.THEMELAYER))continue;
        for(const rings of g.type==='MultiPolygon'?g.coordinates:[g.coordinates])
            for(const points of rings)road(points.map(([x,y])=>[x+180,y+90]),3,.00065);
    }
    writeRoutes('NET1');
    process.exit(0);
}
function writeRoutes(magic){
    const counts=[0,0,0,0];
    const index=Buffer.alloc(4+4*(tiles.length+1));index.write(magic);
    const records=[];let size=0;
    for(const [i,tile] of tiles.entries()){
        index.writeUInt32LE(size,4+4*i);
        const bytes=[];
        function delta(d){
            const n=d<0?-2*d-1:2*d;
            if(n<128)bytes.push(n);else bytes.push(128|(n&127),n>>7);
        }
        // Two high bits select local rail, trunk rail, secondary road or shipping.
        for(const {major:kind,part} of tile.roads){
            if(part.length<2)continue;
            if(part.length>16383)throw Error('Line too long');
            const start=bytes.length;
            bytes.push(...word(part.length|(kind<<14)));
            let x=0,y=0;
            for(const [xx,yy] of part){delta(xx-x);delta(yy-y);x=xx;y=yy;}
            counts[kind]+=bytes.length-start;
        }
        if(bytes.length){records.push(Buffer.from(bytes));size+=bytes.length;}
    }
    index.writeUInt32LE(size,4+tiles.length*4);
    fs.writeFileSync(output,Buffer.concat([index,...records]));
    console.log({counts,total:index.length+size});
}
table('ne_10m_geography_regions_elevation_points',(get,shp)=>{
    if(get('featurecla')!=='mountain' || !get('name') || +get('elevation')<=0)return;
    const x=shp.readDoubleLE(4)+180,y=shp.readDoubleLE(12)+90;
    const i=clamp(Math.floor(x/3),119),j=clamp(Math.floor(y/3),59);
    const name=Buffer.from(get('name').toUpperCase());
    if(name.length>255)throw Error('Name too long');
    tiles[j*120+i].summits.push([...word(coordinate(x,i)),...word(coordinate(y,j)),
        ...word(Math.round(+get('elevation'))),name.length,...name]);
});

// Douglas-Peucker with longitude scaled by latitude. Cut each segment on
// the tile grid so a viewport never needs to decode a neighboring route.
function simplify(pts,first,last,keep,tol){
    if(last-first<2)return;
    const [x,y]=pts[first], [xx,yy]=pts[last];
    const cos=Math.cos((y-90)*Math.PI/180);
    const dx=(xx-x)*cos,dy=yy-y;
    let max=tol*tol,where;
    for(let i=first+1;i<last;i++){
        const a=(pts[i][0]-x)*cos,b=pts[i][1]-y;
        const t=clamp((a*dx+b*dy)/(dx*dx+dy*dy||1),1);
        const dist=(a-dx*t)**2+(b-dy*t)**2;
        if(dist>max){where=i;max=dist;}
    }
    if(where!==undefined){
        keep[where]=1;
        simplify(pts,first,where,keep,tol);
        simplify(pts,where,last,keep,tol);
    }
}
function road(pts,major,tolerance=major ? .0035 : .006){
    if(pts.length<2)return;
    const keep=new Uint8Array(pts.length);
    keep[0]=keep[pts.length-1]=1;
    simplify(pts,0,pts.length-1,keep,tolerance);
    let current,part;
    let [x,y]=pts[0];
    for(let n=1;n<pts.length;n++){
        if(!keep[n])continue;
        const [xx,yy]=pts[n],dx=xx-x,dy=yy-y,cuts=[0,1];
        if(Math.abs(dx)>180){current=null;x=xx;y=yy;continue;}
        for(const [a,b] of [[x,xx],[y,yy]])
            for(let edge=Math.floor(Math.min(a,b)/3)*3+3;edge<Math.max(a,b);edge+=3)
                cuts.push((edge-a)/(b-a));
        cuts.sort((a,b)=>a-b);
        for(let k=1;k<cuts.length;k++){
            const t=(cuts[k-1]+cuts[k])/2;
            const col=clamp(Math.floor((x+dx*t)/3),119),row=clamp(Math.floor((y+dy*t)/3),59);
            const tile=tiles[row*120+col];
            const point=u=>[coordinate(x+dx*u,col),coordinate(y+dy*u,row)];
            if(tile!==current){
                current=tile;part=[point(cuts[k-1])];
                tile.roads.push({major,part});
            }
            const end=point(cuts[k]),prev=part.at(-1);
            if(end[0]!==prev[0] || end[1]!==prev[1])part.push(end);
        }
        x=xx;y=yy;
    }
}
table('ne_10m_roads',(get,shp)=>{
    const type=get('type'),rank=+get('scalerank');
    if(get('featurecla')!=='Road' || shp.readUInt32LE(0)!==3)return;
    const major=type==='Major Highway' || type==='Beltway' || type==='Bypass' || get('expressway')==='1';
    if(!major && !(rank<=4 && (type==='Road'||type==='Secondary Highway')))return;
    readLines(shp,major || rank===3);
});
function readLines(shp,kind){
    if(shp.readUInt32LE(0)!==3)return;
    const parts=shp.readUInt32LE(36),count=shp.readUInt32LE(40);
    for(let i=0;i<parts;i++){
        const end=i+1===parts?count:shp.readUInt32LE(48+4*i),pts=[];
        for(let j=shp.readUInt32LE(44+4*i);j<end;j++){
            const p=44+4*parts+16*j;
            pts.push([shp.readDoubleLE(p)+180,shp.readDoubleLE(p+8)+90]);
        }
        road(pts,kind,typeof kind==='boolean'?undefined:kind===1 ? .0018 : .0035);
    }
}

// SR_HR 3.2 is a single-band, little-endian, uncompressed GeoTIFF.
// Rows run north to south. The flat land and ocean gray is 206.
const tif=read('SR_HR.tif'), ifd=tif.readUInt32LE(4), tags={};
for(let n=0;n<tif.readUInt16LE(ifd);n++){
    const p=ifd+2+n*12;
    tags[tif.readUInt16LE(p)]=tif.readUInt32LE(p+8);
}
if(tif.readUInt16LE(0)!==0x4949 || tags[256]!==21600 || tags[257]!==10800 ||
    tags[258]!==8 || tags[259]!==1 || tags[277]!==1 || tags[278]!==1)throw Error('Expected SR_HR.tif');
const rowOffsets=Array.from({length:10800},(_,y)=>tif.readUInt32LE(tags[273]+y*4));
function relief(col,row){
    const x=col*180,y=(59-row)*180;
    let rugged=0;
    for(let j=0;j<180;j+=4)for(let i=0;i<180;i+=4)
        if(Math.abs(tif[rowOffsets[y+j]+x+i]-206)>24)rugged++;
    const step=rugged>105?3:6,side=180/step,bytes=[];
    let zeros=0,bits=0,byte=0;
    for(let j=0;j<180;j+=step)for(let i=0;i<180;i+=step){
        let sum=0;
        for(let a=j;a<j+step;a++){
            let p=rowOffsets[y+a]+x+i;
            for(let b=0;b<step;b++)sum+=tif[p+b];
        }
        const v=sum/(step*step);
        const q=v<163?1:v<193?2:v>214?3:0;
        byte|=q<<bits;bits+=2;
        if(bits===8){
            if(byte===0)zeros++;
            if(zeros && (byte || zeros===255)){bytes.push(0,zeros);zeros=0;}
            if(byte)bytes.push(byte);
            bits=byte=0;
        }
    }
    return bytes.length?[side,...bytes]:[];
}
const header=Buffer.alloc(4+4*(tiles.length+1));header.write('GEO1');
let size=0,roadBytes=0,hillBytes=0,summitBytes=0;
const records=[];
for(const [i,tile] of tiles.entries()){
    header.writeUInt32LE(size,4+4*i);
    const data=relief(i%120,Math.floor(i/120));
    const bytes=[...word(data.length),...data,...word(tile.summits.length)];
    hillBytes+=data.length;
    for(const p of tile.summits){bytes.push(...p);summitBytes+=p.length;}
    const delta=d=>{
        const n=d<0?-2*d-1:2*d;
        if(n<128)bytes.push(n);else bytes.push(128|(n&127),n>>7);
    };
    const before=bytes.length;
    for(const {major,part} of tile.roads){
        if(part.length<2)continue;
        if(part.length>=32768)throw Error('Road too long');
        bytes.push(...word(part.length|(major?32768:0)));
        let x=0,y=0;
        for(const [xx,yy] of part){delta(xx-x);delta(yy-y);x=xx;y=yy;}
    }
    roadBytes+=bytes.length-before;
    if(bytes.length>4){records.push(Buffer.from(bytes));size+=bytes.length;}
}
header.writeUInt32LE(size,4+tiles.length*4);
fs.writeFileSync(output,Buffer.concat([header,...records]));
console.log({roadBytes,hillBytes,summitBytes,total:size+header.length});
