// One build-time snapshot, never run by the application. Node 22+, no npm packages.
// Respect OpenFreeMap's offline-download budget, including when resuming.
import fs from 'node:fs';
import path from 'node:path';
import https from 'node:https';
import zlib from 'node:zlib';
const dir=process.argv[2]||'build/park-inputs';
fs.mkdirSync(dir,{recursive:true});
const url='https://tiles.openfreemap.org/planet/';
const agent='NORAD-at-home/1.24 (https://www.zipfx.net/norad-at-home.html)';
const world=fs.readFileSync('third_party/maps/world.bin');
const land=new Set();
for(let i=0;i<120*60;i++){
    if(world.readUInt32LE(4+i*4)===world.readUInt32LE(8+i*4))continue;
    const column=i%120,row=Math.floor(i/120);
    const y=d=>Math.floor(16*(1-Math.asinh(Math.tan(d*Math.PI/180))/Math.PI));
    for(let j=Math.max(0,y(Math.min(85,row*3-87)));j<=Math.min(31,y(Math.max(-85,row*3-90)));j++)
        for(let k=Math.floor(column*32/120);k<Math.ceil((column+1)*32/120);k++)
            if(j>=1 && j<=22)land.add(j*32+k);
}
const files=[...land].sort((a,b)=>Math.abs((a>>5)-13)-Math.abs((b>>5)-13)||a-b);
// Additional detail for US state parks and Japan. Keep the global
// geometry for parks crossing multiple tiles at different zoom levels.
const extra=(z,x0,x1,y0,y1)=>{
    for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++)
        if(land.has((y>>(z-5))*32+(x>>(z-5))))files.push(z*65536+y*256+x);
};
extra(8,43,45,101,102);
extra(7,111,114,49,51);
extra(6,3,4,27,28);
extra(6,9,20,22,27);
extra(6,5,8,15,21);
const xyz=id=>id<1024?[5,id%32,id>>5]:[id>>16,id%256,(id>>8)%256];
const tilePath=id=>path.join(dir,(id<1024?(id%32)+'-'+(id>>5):xyz(id).join('-'))+'.gz');
let total=0,completed=0;
async function request(suffix){
    return new Promise((resolve,reject)=>{
        const req=https.get(suffix?url+suffix:url.slice(0,-1),{headers:{'User-Agent':agent,'Accept-Encoding':'gzip'}},res=>{
            if(![200,204].includes(res.statusCode)){
                res.resume();reject(Error('HTTP '+res.statusCode+' for '+suffix));return;
            }
            const buffers=[];
            res.on('data',buf=>{
                total+=buf.length;
                if(total>48000000)res.destroy(Error('Offline transfer limit reached'));
                else buffers.push(buf);
            });
            res.on('error',reject);
            res.on('end',()=>resolve(Buffer.concat(buffers)));
        });
        req.setTimeout(25000,()=>req.destroy(Error('Tile download timed out')));
        req.on('error',reject);
    });
}
const unzip=data=>data[0]===31?zlib.gunzipSync(data):data;
const meta=path.join(dir,'version.txt');
if(process.argv.includes('--download')){
    if(!fs.existsSync(meta)){
        const manifest=JSON.parse(unzip(await request('')));
        const key=manifest.tiles[0].split('/')[4];
        if(!/^[a-zA-Z0-9_-]+$/.test(key))throw Error('Unexpected snapshot revision');
        fs.writeFileSync(meta,key);
    }
    const key=fs.readFileSync(meta,'utf8').trim();
    if(!/^[a-zA-Z0-9_-]+$/.test(key))throw Error('Invalid snapshot revision');
    const pending=files.filter(id=>{
        if(!fs.existsSync(tilePath(id)))return true;
        total+=fs.statSync(tilePath(id)).size;completed++;return false;
    });
    console.log(key,files.length,'land tiles,',pending.length,'needed');
    async function worker(){
        while(pending.length && total<45500000){
            const id=pending.shift();
            const data=await request(key+'/'+xyz(id).join('/')+'.pbf');
            unzip(data); // Check the gzip stream before treating a file as complete.
            fs.writeFileSync(tilePath(id),data);
            if(++completed%50===0)console.log(completed,total);
        }
    }
    await Promise.all([worker(),worker(),worker()]);
    console.log(completed,'tiles',total,'bytes');
}
// Extract only tagged park polygons. Keep the feature ID so overlapping
// tiles can be grouped and duplicate reports never appear in the UI.
function reader(buf){
    let i=0;
    function read(){
        let n=0;
        for(let scale=1;i<buf.length&&scale<2**56;scale*=128){
            const b=buf[i++]; n+=(b&127)*scale;
            if(b<128)return n;
        }
        throw Error('Invalid tile field');
    }
    function* fields(){
        while(i<buf.length){
            const tag=read(),kind=tag&7;
            if(kind===0){yield [tag,read()];continue;}
            const size=kind===2?read():kind===5?4:kind===1?8:-1;
            if(size<0||size>buf.length-i)throw Error('Invalid tile size');
            const part=buf.subarray(i,i+size); i+=size;
            yield [tag,part];
        }
    }
    return {read,fields,more:()=>i<buf.length};
}
function parks(data){
    const found=[];
    for(const [tag,v] of reader(data).fields()){
        if(tag!==26)continue;
        const attrs=[...reader(v).fields()];
        if(!attrs.some(([t,b])=>t===10&&b.toString()==='park'))continue;
        const keys=[],values=[];
        for(const [t,b] of attrs){
            if(t===26)keys.push(b.toString());
            if(t===34)values.push([...reader(b).fields()].find(([k])=>k===10)?.[1]?.toString());
            if(t===40 && b!==4096)throw Error('Unexpected tile scale');
        }
        for(const [t,b] of attrs)if(t===18){
            const row=Object.fromEntries(reader(b).fields());
            if(row[24]!==3||!row[8]||!row[18]||!row[34])continue;
            const tags=Object.create(null),r=reader(row[18]);
            while(r.more())tags[keys[r.read()]]=values[r.read()];
            if(tags.name||tags['name:en'])found.push({id:row[8],geom:row[34],tags});
        }
    }
    return found;
}

// Strip all unrelated map layers and the unused multilingual dictionaries.
// Reuse original features, geometry commands and attribution. A park in two
// zooms keeps one geometry set so its edges and pin never appear twice.
function int(n){
    const bytes=[];
    while(n>=128){bytes.push(n%128+128);n=Math.floor(n/128);}
    return Buffer.from([...bytes,n]);
}
function chunk(tag,data){
    const b=Buffer.from(data);
    return Buffer.concat([int(tag),int(b.length),b]);
}
const keys=['class','name','name:en','name:ja','name:ko','name:zh','name:es','name:de','name:fr'];
function layer(rows){
    const entries=[],values=new Map();
    for(const {id,tags,geom} of rows){
        const fields=[];
        for(const [k,key] of keys.entries()){
            const s=tags[key];
            if(!s || (k>1 && s===tags.name))continue;
            if(!values.has(s))values.set(s,values.size);
            fields.push(int(k),int(values.get(s)));
        }
        entries.push(chunk(18,Buffer.concat([int(8),int(id),chunk(18,Buffer.concat(fields)),int(24),int(3),chunk(34,geom)])));
    }
    for(const key of keys)entries.push(chunk(26,key));
    for(const key of values.keys())entries.push(chunk(34,chunk(10,key)));
    return Buffer.concat(entries);
}
const groups=new Map(),used=new Map();
let states=0,national=0;
for(const file of files){
    const src=tilePath(file);
    if(!fs.existsSync(src))throw Error('Missing '+src);
    const [z,x,y]=xyz(file),rows=[];
    for(const f of parks(unzip(fs.readFileSync(src)))){
        const {tags,id}=f;
        const name=[tags.name,tags['name:en'],tags.class].join(' ');
        if(!/national_park|\bparks?\b|\bparc[os]?\b|\bparque\b|nationalpark|公園|公园|공원|национальный парк|nacionalni park|парк национал|taman nasional|milli park|פארק|منتزه|อุทยานแห่งชาติ/iu.test(name))continue;
        if(used.has(id)&&used.get(id)!==z)continue;
        if(!used.has(id)){
            if(/state park/i.test(name))states++;
            if(/national[_ ]park/i.test(name))national++;
        }
        used.set(id,z);
        rows.push(f);
    }
    if(rows.length)groups.set(file,layer(rows));
}
const blocks=[Buffer.from('PRK1')];
for(const [file,data] of groups){
    const header=Buffer.alloc(7);
    header.set(xyz(file));header.writeUInt32LE(data.length,3);
    blocks.push(header,data);
}
const output=Buffer.concat(blocks);
console.log(used.size,'parks,',states,'state parks,',national,'national park matches,',output.length,'bytes');
fs.writeFileSync('third_party/maps/parks.bin',output);
