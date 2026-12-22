// Local conversion of the supplied gyarunazrin FBX 7400 export only.
// Run from the repository root with the extracted source directory as argument.
const fs=require('fs'),path=require('path'),dir=process.argv[2]
const b=fs.readFileSync(path.join(dir,'gyarunazrinsketchfab.fbx'))
const hash=require('crypto').createHash('sha256').update(b).digest('hex')
if(hash!=='9780cd1334307d04d603da70d0fb722052904ef012378be59bb5c0f832f8e932')throw Error('Expected the original gyarunazrinsketchfab.fbx. Region indices are specific to this export.')
// This FBX stores compressed float64 positions/UVs and signed int32 corner
// indices. Geometry 1 is the floor. Geometry 2 is the character.
function array(key) {
    const first = b.indexOf(key)
    const p = b.indexOf(key, first + key.length) + key.length
    const count = b.readUInt32LE(p)
    let data = b.subarray(p + 12, p + 12 + b.readUInt32LE(p + 8))
    if (b.readUInt32LE(p + 4)) data = require('zlib').inflateSync(data)
    return Array.from({length: count}, (_, i) =>
        key.endsWith('d') ? data.readDoubleLE(i * 8) : data.readInt32LE(i * 4))
}
const chunk = (a, n) => Array.from({length: a.length / n}, (_, i) => a.slice(i * n, i * n + n))
const v = chunk(array('Verticesd'), 3)
const uv = chunk(array('UVd'), 2)
const u = array('UVIndexi')
const faces = []
let f = []
let groups = v.map((_, i) => i)
array('PolygonVertexIndexi').forEach((j, i) => {
    f.push([j < 0 ? ~j : j, u[i]])
    if (j >= 0) return
    // Merge connected components while retaining UV seams at corners.
    const linked = f.map(([q]) => groups[q])
    groups = groups.map(g => linked.includes(g) ? linked[0] : g)
    faces.push(f)
    f = []
})

function part(face) {
    const group = groups[face[0][0]]
    if (group === 644 || group === 657) return 3 // thigh band and buckle
    if (group === 311) return 4 // pendant
    if (group !== 696) return 0
    // Blouse and shorts share the main skin mesh. Bounds are in FBX rest space.
    const points = face.map(([i]) => v[i])
    const mean = k => points.reduce((sum, p) => sum + p[k], 0) / points.length
    if (points.every(([x,y,z]) => z >= 2.195 && z < 3.125 && Math.abs(x) < .855 && y < .36)
        && mean(2) >= 2.24 && Math.abs(mean(0)) < .84) return 1
    if (points.every(([,y,z]) => z > 1.55 && z < 2.12 && y < .5) && mean(2) >= 1.62) return 2
    return 0
}
const out='data/avatars/boardwalk'
fs.mkdirSync(out,{recursive:true})
let rows=[]
for(const face of faces.filter(part)) for(let k=2;k<face.length;k++){
    const corners=[face[0],face[k-1],face[k]]
    rows.push([part(face),...corners.flatMap(([i,j])=>[...v[i],uv[j][0],1-uv[j][1]])].join(' '))
}
fs.writeFileSync(out+'/mesh.txt',rows.join('\n'))
for(let file of ['nazrintexture','face','face3','face5','face6','face8','face91'])
    fs.copyFileSync(path.join(dir,file+'.png'),out+'/'+file+'.png')
console.log(rows.length+' triangles')
