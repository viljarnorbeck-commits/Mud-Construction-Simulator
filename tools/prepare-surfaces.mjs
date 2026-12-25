// Deterministic, dependency-free preparation of the CC0 scans. Originals stay intact.
import fs from 'node:fs';
import {makeMachineSurfaces} from './machine-surfaces.mjs';
import path from 'node:path';
import zlib from 'node:zlib';
import {fileURLToPath} from 'node:url';
const folder=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../art/surfaces');
const target=path.join(folder,'Prepared'); fs.mkdirSync(target,{recursive:true});
const names=['Soil','Mud','Grass','Gravel','Sand','Clay','Rock'];
const latest=Math.max(fs.statSync(fileURLToPath(new URL('./machine-surfaces.mjs',import.meta.url))).mtimeMs,fs.statSync(fileURLToPath(import.meta.url)).mtimeMs,...names.slice(0,4).map(n=>fs.statSync(path.join(folder,n+'_Color.png')).mtimeMs));
const derived=new Set(['Sand','Clay','Rock']);
const outputs=names.flatMap(n=>derived.has(n)?[n+'_Color',n+'_Normal']:[n+'_Color']);
outputs.push('Machine_Masks','Machine_Normal','Bark_Color','Bark_Normal');
if(outputs.every(n=>fs.existsSync(path.join(target,n+'.png'))&&fs.statSync(path.join(target,n+'.png')).mtimeMs>=latest)){
 console.log('Prepared surface maps are current.');process.exit(0);
}
const crcTable=Array.from({length:256},(_,n)=>{for(let k=0;k<8;k++)n=n&1?0xedb88320^(n>>>1):n>>>1;return n>>>0;});
function crc(bytes){let c=0xffffffff;for(const b of bytes)c=crcTable[(c^b)&255]^(c>>>8);return (c^0xffffffff)>>>0;}
function chunk(name,data){const type=Buffer.from(name),result=Buffer.alloc(data.length+12);result.writeUInt32BE(data.length);type.copy(result,4);data.copy(result,8);result.writeUInt32BE(crc(Buffer.concat([type,data])),data.length+8);return result;}
makeMachineSurfaces(write);
function read(name){
 const bytes=fs.readFileSync(path.join(folder,name+'_Color.png'));const w=bytes.readUInt32BE(16),h=bytes.readUInt32BE(20);
 if(bytes[24]!==8||bytes[25]!==6||bytes[28]!==0)throw Error('Expected non-interlaced RGBA8 PNG');
 let parts=[];for(let p=8;p<bytes.length;){const n=bytes.readUInt32BE(p);if(bytes.toString('ascii',p+4,p+8)==='IDAT')parts.push(bytes.subarray(p+8,p+8+n));p+=n+12;}
 const raw=zlib.inflateSync(Buffer.concat(parts)),out=Buffer.alloc(w*h*4),stride=w*4;
 const paeth=(a,b,c)=>{const p=a+b-c,da=Math.abs(p-a),db=Math.abs(p-b),dc=Math.abs(p-c);return da<=db&&da<=dc?a:db<=dc?b:c;};
 for(let y=0;y<h;y++){const filter=raw[y*(stride+1)];for(let x=0;x<stride;x++){const i=y*stride+x,a=x>=4?out[i-4]:0,b=y?out[i-stride]:0,c=y&&x>=4?out[i-stride-4]:0;
  if(filter>4)throw Error('Unknown PNG filter');out[i]=(raw[y*(stride+1)+1+x]+[0,a,b,(a+b)>>>1,paeth(a,b,c)][filter])&255;}}
 return {w,h,pixels:out};
}
function blur(image,radius){
 const {w,h,pixels}=image,tmp=new Float32Array(pixels.length),out=new Uint8Array(pixels.length),n=radius*2+1;
 // Wrap at the scan edges so mipmapping remains tileable.
 for(let y=0;y<h;y++)for(let c=0;c<4;c++){let sum=0;for(let x=-radius;x<=radius;x++)sum+=pixels[(y*w+(x+w)%w)*4+c];
  for(let x=0;x<w;x++){tmp[(y*w+x)*4+c]=sum/n;sum+=pixels[(y*w+(x+radius+1)%w)*4+c]-pixels[(y*w+(x-radius+w)%w)*4+c];}}
 for(let x=0;x<w;x++)for(let c=0;c<4;c++){let sum=0;for(let y=-radius;y<=radius;y++)sum+=tmp[(((y+h)%h)*w+x)*4+c];
  for(let y=0;y<h;y++){out[(y*w+x)*4+c]=Math.round(sum/n);sum+=tmp[(((y+radius+1)%h)*w+x)*4+c]-tmp[(((y-radius+h)%h)*w+x)*4+c];}}
 return out;
}
function write(name,w,h,pixels){const raw=Buffer.alloc(h*(w*4+1));for(let y=0;y<h;y++){raw[y*(w*4+1)]=0;Buffer.from(pixels.buffer,pixels.byteOffset+y*w*4,w*4).copy(raw,y*(w*4+1)+1);}
 const header=Buffer.alloc(13);header.writeUInt32BE(w);header.writeUInt32BE(h,4);header[8]=8;header[9]=6;
 fs.writeFileSync(path.join(target,name+'.png'),Buffer.concat([Buffer.from('89504e470d0a1a0a','hex'),chunk('IHDR',header),chunk('IDAT',zlib.deflateSync(raw,{level:7})),chunk('IEND',Buffer.alloc(0))]));
}
// Periodic fields sampled at the scan resolution. One height signal drives both
// the colour/roughness of small inclusions and their DirectX tangent normals.
function grainField(w,h,nx,ny,seed){
 const knots=new Float32Array(nx*ny),result=new Float32Array(w*h);
 for(let i=0;i<knots.length;i++){
  seed=(Math.imul(seed,1664525)+1013904223)>>>0;
  knots[i]=seed/2147483648-1;
 }
 for(let y=0;y<h;y++){
  const v=y*ny/h,row=Math.floor(v),a=row*nx,b=(row+1)%ny*nx;
  const t=v-row,fy=t*t*(3-2*t);
  for(let x=0;x<w;x++){
   const u=x*nx/w,i=Math.floor(u),j=(i+1)%nx,s=u-i,fx=s*s*(3-2*s);
   result[y*w+x]=((1-fx)*knots[a+i]+fx*knots[a+j])*(1-fy)+((1-fx)*knots[b+i]+fx*knots[b+j])*fy;
  }
 }
 return result;
}
const byte=x=>Math.round(Math.max(0,Math.min(255,x)));
// Central differences wrap in both directions. The positive tangent axes
// follow increasing UV, including the downwards image Y used by DirectX.
function reliefNormals(name,w,h,relief){
 const normal=new Uint8Array(w*h*4);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){
  const i=(y*w+x)*4;
  const dx=(relief[y*w+(x+w-1)%w]-relief[y*w+(x+1)%w])*.5;
  const dy=(relief[((y+h-1)%h)*w+x]-relief[((y+1)%h)*w+x])*.5;
  const z=127.5/Math.hypot(dx,dy,1);
  normal[i]=byte(127.5+dx*z);normal[i+1]=byte(127.5+dy*z);
  normal[i+2]=byte(127.5+z);normal[i+3]=255;
 }
 write(name+'_Normal',w,h,normal);
}
function coniferBark(){
 const w=1024,h=1024,relief=new Float32Array(w*h),colour=new Uint8Array(w*h*4);
 const bend=grainField(w,h,12,6,104),plates=grainField(w,h,41,12,933);
 const cracks=grainField(w,h,25,5,442),scales=grainField(w,h,99,31,837);
 const fibres=grainField(w,h,308,85,622),chips=grainField(w,h,243,216,894);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){
  const k=y*w+x,i=k*4;
  // Warp the long grain before splitting it into irregular raised plates.
  const u=x+9*bend[k]+2.5*plates[k],left=Math.floor(u),fraction=u-left;
  const a=y*w+(left+w)%w,b=y*w+(left+1+w)%w;
  const ridge=Math.abs(cracks[a]*(1-fraction)+cracks[b]*fraction+.12*scales[k]);
  const groove=Math.max(0,1-6.2*ridge);
  const flake=.49*plates[k]+.34*scales[k]+.17*fibres[k]+.13*chips[k];
  relief[k]=2.85*flake-4.1*groove+1.6*ridge;
  const value=26*flake-31*groove+12*bend[k];
  colour[i]=byte(95+value);
  colour[i+1]=byte(72+value*.91+6*plates[k]);
  colour[i+2]=byte(53+value*.70+9*plates[k]);
  colour[i+3]=byte(208+28*groove-19*flake);
 }
 write('Bark_Color',w,h,colour);
 reliefNormals('Bark',w,h,relief);
}
coniferBark();
function mineral(name,{w,h,pixels},soft,out){
 const rock=name==='Rock',sand=name==='Sand';
 const broad=grainField(w,h,rock?13:24,rock?19:43,817);
 const mid=grainField(w,h,rock?59:86,sand?275:127,352);
 const fine=grainField(w,h,sand?w:749,sand?h:685,713);
 const relief=new Float32Array(w*h);
 for(let k=0;k<relief.length;k++){
  const i=k*4;
  const grit=(pixels[i+1]-soft[i+1])/64;
  // Broken faces in crushed rock, smooth folds in clay and fine grains in sand.
  const seam=Math.max(0,1-Math.abs(broad[k]+.22*mid[k]+.03*grit)*8);
  const detail=rock?(.43*grit+.5*mid[k]+.36*broad[k]-seam):
   sand?(.45*fine[k]+.28*mid[k]+.2*broad[k]):(.38*mid[k]+.52*broad[k]+.13*grit+.045*fine[k]);
  relief[k]=rock?detail*2.7:sand?detail*.46:detail*2.1;
  for(let c=0;c<3;c++)out[i+c]=byte(out[i+c]+detail*(rock?23:sand?12:18));
  out[i+3]=byte(out[i+3]-detail*(rock?20:13));
 }
 reliefNormals(name,w,h,relief);
}
const scans={};
for(const [name,source,radius,detail,contrast,tint,roughness] of [
 ['Soil','Soil',2,.63,.94,[1,.985,.975],.82],['Mud','Mud',2,.53,.85,[1.03,1,.97],.65],
 ['Grass','Grass',2,.48,.85,[.95,.995,.91],.89],['Gravel','Gravel',2,.39,.66,[.95,.96,.98],.81],
 ['Sand','Soil',15,.035,.30,[1.28,1.20,1.00],.91],['Clay','Mud',7,.10,.45,[1.07,.92,.83],.82],
 ['Rock','Gravel',8,.15,.65,[.75,.80,.87],.76]]){
 const image=scans[source]??=read(source),soft=blur(image,radius),out=new Uint8Array(image.pixels.length);
 for(let i=0;i<out.length;i+=4){for(let c=0;c<3;c++){let value=soft[i+c]+(image.pixels[i+c]-soft[i+c])*detail;
   value=(value-128)*contrast+128;out[i+c]=Math.max(0,Math.min(255,Math.round(value*tint[c])));}
  const mean=source==='Gravel'?.475:.93;
  out[i+3]=Math.round(255*Math.max(.48,Math.min(.96,roughness+(soft[i+3]/255-mean)*.38)));}
 if(derived.has(name))mineral(name,image,soft,out);
 write(name+'_Color',image.w,image.h,out);console.log('Prepared '+name+' ('+image.w+'px, filtered albedo + bounded roughness)');
}
