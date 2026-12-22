const fs=require('fs'),path=require('path'),sharp=require('sharp')
const root=process.argv[2],out='data/avatars/wardrobe/'
fs.mkdirSync(out,{recursive:true})
const src=d=>{let f=path.join(root,d,'source')+'/';return fs.readFileSync(f+fs.readdirSync(f)[0])}
const groups=(a,n)=>Array.from({length:a.length/n},(_,i)=>a.slice(n*i,n*i+n))
function arrays(b,key){
let out=[],i=0
while((i=b.indexOf(key,i+1))>0){
let a=i+key.length,N=b.readUInt32LE(a),dat=b.subarray(a+12,a+12+b.readUInt32LE(a+8))
if(b.readUInt32LE(a+4))dat=require('zlib').inflateSync(dat)
out.push(Array.from({length:N},(_,j)=>key.endsWith('d')?dat.readDoubleLE(j*8):dat.readInt32LE(j*4)))}
return out}
const gl=src('elven'),end=20+gl.readUInt32LE(12),j=JSON.parse(gl.toString('utf8',20,end))
function read(i){let a=j.accessors[i],v=j.bufferViews[a.bufferView],off=end+8+(v.byteOffset||0)+(a.byteOffset||0),n={SCALAR:1,VEC2:2,VEC3:3,VEC4:4}[a.type],T={5126:Float32Array,5123:Uint16Array,5121:Uint8Array,5125:Uint32Array}[a.componentType];return groups([...new T(gl.buffer,gl.byteOffset+off,a.count*n)],n)}
function fbx(d,m=0){
let b=src(d),v=groups(arrays(b,'Verticesd').at(d=='annie'?m==2?-1:-2:0),3),idx=arrays(b,'PolygonVertexIndexi')[m],uv=groups(arrays(b,'UVd')[m],2),u=arrays(b,'UVIndexi')[m],f=[],faces=[]
idx.forEach((q,i)=>{let [x,y,z]=v[q<0?~q:q], [s,t]=uv[u[i]];f.push([...(d=='low'?[x,y,z]:[x,z,-y]),s,1-t]);if(q<0){for(let j=2;j<f.length;j++)faces.push([f[0],f[j-1],f[j]]);f=[]}})
return faces}
function elf(m,n){let p=j.meshes[m].primitives[n],v=read(p.attributes.POSITION),uv=read(p.attributes.TEXCOORD_0);return groups(read(p.indices).flat().map(i=>[v[i][0]+(m>1?.707:-.789),...v[i].slice(1),uv[i][0],1-uv[i][1]]),3)}
function islands(faces){
let par=new Map(),key=p=>p.slice(0,3).map(x=>Math.round(x*1000)).join(',')
function root(k){if(!par.has(k))return k;let a=root(par.get(k));par.set(k,a);return a}
for(let f of faces){let a=root(key(f[0]));for(let p of f){let b=root(key(p));if(b!=a)par.set(b,a)}}
let m=new Map();for(let f of faces){let k=root(key(f[0]));if(!m.has(k))m.set(k,[]);m.get(k).push(f)}
return [...m.values()].sort((a,b)=>b.length-a.length)}
function rig(id){const b=fs.readFileSync('data/avatars/'+id+'/avatar.vav')
return Array.from({length:23},(_,i)=>[0,1,2].map(k=>b.readFloatLE(36+i*40+k*4)))}

// Transfer source landmarks into each creator base's A pose. Use the same
// joint order and byte weights as AvatarVertex. Coordinates are in metres.
const clamp=x=>Math.max(0,Math.min(1,x))
const smooth=(a,b,x)=>{let t=clamp((x-a)/(b-a));return t*t*(3-2*t)}
const mix=(p,q,t)=>p.map((x,i)=>x+(q[i]-x)*t)
function fit([X,Y,Z,u,v],kind,J,base){
    let sign=X<0?-1:1,x=Math.abs(X),arm=sign>0?6:10,leg=sign>0?15:19
    let waist=J[1][1],h=J[13][1]-waist,body=base=='buff'?1.37:base=='young'?1.12:1
    let p,bone=1,next=2,w=0
    const spine=()=>{while(bone<3 && p[1]>J[bone+1][1])bone++;next=bone+1;w=clamp((p[1]-J[bone][1])/(J[next][1]-J[bone][1]))}
    function sleeve(t,up,front,blend){
        t=Math.min(2,t)
        let b=arm+(t>1?1:0),q=mix(J[b],J[b+1],t-(b-arm))
        let dx=Math.abs(J[b+1][0]-J[b][0]),dy=J[b][1]-J[b+1][1],L=Math.hypot(dx,dy)
        q[0]+=sign*up*dy/L;q[1]+=up*dx/L;q[2]+=front
        p=mix(p,q,blend)
        if(blend<1){bone=4;next=arm;w=blend}
        else {bone=b;next=b+1;w=smooth(.78,1.22,t); if(b>arm){bone=arm;next=arm+1}}
    }
    function trouser(t,dx,dz,follow){
        let b=leg+(t>1?1:0),q=mix(J[b],J[b+1],t-(b-leg))
        q[0]+=sign*dx;q[2]+=dz
        p=mix(p,q,follow)
        if(follow<1){bone=1;next=leg;w=follow}
        else {bone=leg;next=leg+1;w=smooth(.8,1.2,t)}
    }
    if(kind=='amethyst'){
        p=[-X*1.42,J[14][1]+(Y-1.421)*1.34,-Z*1.33-.036]
        // Sweep the long fringe clear of the creator eye line.
        if(Z<0) p[0]-=.078*smooth(.0,.085,-Z)*smooth(1.56,1.41,Y)
        bone=next=14
    }else if(kind=='maple'||kind=='indigo'||kind=='haori'){
        let f=kind=='maple',t=(Y-(f?.86:.95))/(f?.46:.57)
        p=[X*body*(f?1.15:1.1),waist+t*h,(Z-(f?-.015:.03))*(f?1.61:1.32)*body]
        spine()
        let shoulder=f?.127:.18,reach=f?.19:.245
        let blend=kind=='haori'?0:smooth(shoulder*.76,shoulder+.09,x)*smooth(.3,.68,t+.95*(x-shoulder))
        if(blend>0){
            let along=(x-shoulder)/reach
            let up=Y-(f?1.28:1.49)+along*(f?.115:.15)
            sleeve(along,up*(f?1.0:.94),(Z+(f?.07:.03)+Math.min(along,1)*.08)*1.12,blend)
        }
    }else if(kind=='maple_skirt'){
        let t=(Y-.86)/.46,fall=clamp(-t*.5)
        p=[X*.93,waist+(t>0?t*h:t*(waist-.14)/2.1),(Z+.015)*1.11]
        spine()
        if(t<0){bone=1;next=leg;w=.24*fall*smooth(0,.2,x)}
    }else if(kind=='indigo_pants'){
        let t=(.99-Y)/.48
        p=[X*1.16,waist+Y-.97,(Z-.04)*1.28]
        trouser(t,(x-.112)*1.15,(Z-.04)*1.1,smooth(-.02,.34,t))
    }else if(kind=='plate' ||kind=='steel'){
        let t=(Y-14.1)/7.65
        p=[X*.077*body,waist+h*t,(Z-.82)*.098*body]
        spine()
        if(kind=='plate'){
            let along=(13.6-Y)/7.33
            trouser(along,(x-(1.68+along*1.72))*.066,(Z-1.05+along*.49)*.07,smooth(-.05,.42,along))
        }else if(x>2.15||Y<15.6&&x>1.55){
            let along=((x-3.1)*.56+(20-Y)*.83)/4.1
            sleeve(along,((x-3.1)*.83-(20-Y)*.56)*.062,(Z+.35)*.064,smooth(1.9,3.7,x))
        }
    }else{
        let t=(Y-51)/33
        p=[X*.019*body,waist+h*t,Z*.023*body]
        spine()
        if(kind=='boots'){
            let along=(50-Y)/23.1
            trouser(along,(x-8.6)*.016,Z*.016,smooth(.03,.36,along))
            if(Y<9){
                p[1]=Y*J[leg+1][1]/27
                w=1-smooth(4,9,Y);bone=leg+1;next=leg+2
            }
        }else if(x>8 && Y>65){
            sleeve((x-12)/16,(Y-74)*.0155,Z*.0155,smooth(8,15,x))
        }
    }
    return {p,bone,next,w,u:clamp(u),v:clamp(v)}
}
// Cluster source positions once, retaining a separate UV average per island.
// All faces sharing a geometric edge use identical positions across UV seams.
function reduce(faces,cell) {
    const clusters=new Map()
    const mapped=faces.map(f=>f.map(p=>{
        const key=p.slice(0,3).map(x=>Math.round(x/cell)).join()
        if(!clusters.has(key))clusters.set(key,{sum:[0,0,0],count:0,uv:new Map()})
        const c=clusters.get(key), island=p.slice(3).map(x=>Math.round(x*32)).join()
        if(!c.uv.has(island))c.uv.set(island,{u:0,v:0,n:0})
        const q=c.uv.get(island)
        c.sum.forEach((_,i)=>c.sum[i]+=p[i])
        c.count++;q.u+=p[3];q.v+=p[4];q.n++
        return {c,q}
    }))
    return mapped.filter(f=>new Set(f.map(v=>v.c)).size===3)
        .map(f=>f.map(({c,q})=>[...c.sum.map(x=>x/c.count),q.u/q.n,q.v/q.n]))
}

function save(kind,faces,base){
    let J=rig(base),data=Buffer.alloc(4+faces.length*84),i=4
    data.writeUInt32LE(faces.length*3)
    for(const face of faces){
        let pts=face.map(v=>fit(v,kind,J,base))
        let [a,b,c]=pts.map(q=>q.p),d=b.map((x,k)=>x-a[k]),e=c.map((x,k)=>x-a[k])
        let n=d.map((_,k)=>d[(k+1)%3]*e[(k+2)%3]-d[(k+2)%3]*e[(k+1)%3])
        let L=Math.hypot(...n)||1
        for(let q of pts){
            q.p.forEach((x,k)=>data.writeFloatLE(x,i+4*k))
            n.forEach((x,k)=>data.writeInt8(Math.round(x*127/L),i+12+k))
            data.writeUInt16LE(Math.round(65535*q.u),i+16)
            data.writeUInt16LE(Math.round(65535*q.v),i+18)
            data[i+20]=q.bone;data[i+21]=q.next
            data[i+25]=Math.round(q.w*255);data[i+24]=255-data[i+25]
            i+=28
        }
    }
    fs.writeFileSync(out+kind+'_'+base+'.bin',data)
}
async function make(kind,faces,d,file){
    if(d=='assassin')faces=reduce(faces,1.35)
    let input=path.join(root,d,'textures',file+'.png')
    await sharp(input).resize({width:512,withoutEnlargement:true,kernel:'nearest'}).png().toFile(out+kind+'.png')
    for(let id of ['zzz','thick','young','buff'])save(kind,faces,id)
    console.log(kind,faces.length)
}
async function run(){
    await sharp(path.join(root,'annie/textures/F00_000_00_EyeIris_00.001.png'))
        .extract({left:147,top:130,width:218,height:251})
        .resize(32,32,{fit:'fill',kernel:'nearest'}).png().toFile(out+'amber.png')
    await make('amethyst',fbx('annie',2),'annie','F00_000_Hair_00.002')
    await make('maple',elf(1,0),'elven','f kimono difuse_3')
    await make('maple_skirt',elf(1,1),'elven','f dress difuse_4')
    await make('indigo',elf(3,1),'elven','m kimono difuse_8')
    await make('haori',elf(3,0),'elven','m jibaori difuse_7')
    await make('indigo_pants',elf(3,2),'elven','m_a_pants_difuse')
    const knight=islands(fbx('low'))
    const region=(mesh,test)=>mesh.filter(f=>test(...[0,1,2].map(k=>f.reduce((s,v)=>s+v[k]/3,0))))
    const core=region(knight[0],(x,y,z)=>y>13.7&&y<21.75&&Math.abs(x)<7.5)
    await make('steel',core.concat(...knight.slice(2,7)),'low','Knight_Diffuse')
    await make('plate',region(knight[0],(x,y)=>y<=13.7&&Math.abs(x)<6),'low','Knight_Diffuse')
    const rogue=islands(fbx('assassin'))[0]
    await make('forest',region(rogue,(x,y,z)=>y>44&&y<83&&Math.abs(x)<43&&z>-11),'assassin','Material_Pbr_Diffuse')
    await make('boots',region(rogue,(x,y)=>y<=46&&Math.abs(x)<16),'assassin','Material_Pbr_Diffuse')
}
run().catch(e=>{console.error(e);process.exitCode=1})
