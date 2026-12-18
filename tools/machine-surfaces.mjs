// Tileable 1.6 m workshop finish. Linear data, no baked light or camera projection.
export function makeMachineSurfaces(write) {
  const N=2048, mask=N-1, count=N*N;
  let state=0x94aa71c3;
  const random=()=>((state=(Math.imul(state,1664525)+1013904223)>>>0)/4294967296);
  const at=(x,y)=>(y&mask)*N+(x&mask);
  const byte=v=>Math.max(0,Math.min(255,Math.round(v*255)));
  const fade=t=>t*t*(3-2*t);
  function field(nx,ny=nx) {
    const a=Float32Array.from({length:nx*ny},()=>random()-.5);
    const out=new Float32Array(count);
    for(let y=0;y<N;y++){
      const v=y*ny/N, iy=Math.floor(v), fy=fade(v-iy), row=iy*nx, next=((iy+1)%ny)*nx;
      for(let x=0;x<N;x++){
        const u=x*nx/N, ix=Math.floor(u), j=(ix+1)%nx, fx=fade(u-ix);
        const top=a[row+ix]*(1-fx)+a[row+j]*fx, low=a[next+ix]*(1-fx)+a[next+j]*fx;
        out[y*N+x]=top+(low-top)*fy;
      }
    }
    return out;
  }
  const large=field(6,5), runs=field(64,14), patch=field(25), grit=field(151),
        peel=field(593), brush=field(17,920), track=new Float32Array(count), spots=new Float32Array(count);
  // Overlapping grit impacts, feathered edges and a few thin runs below each cluster.
  for(let i=0;i<570;i++){
    const cx=random()*N,cy=random()*N,spread=4+random()*54;
    for(let k=0;k<16;k++){
      const u=cx+(random()-.5)*spread,v=cy+(random()-.5)*spread;
      const r=1+Math.pow(random(),4)*spread*.29,b=r*(1+random()*.72);
      for(let y=Math.floor(v-b);y<=v+b;y++)for(let x=Math.floor(u-r);x<=u+r;x++){
        const d=((x-u)/r)**2+((y-v)/b)**2, p=at(x,y);
        spots[p]=Math.max(spots[p],Math.min(1,(1-d)*2));
      }
    }
  }
  for(let i=0;i<1900;i++){
    const x=random()*N,y=random()*N,len=5+random()**3*330,slope=(random()-.5)*(i%7===0?1.6:.16);
    const strength=.15+.85*random();
    for(let j=0;j<len;j++){
      const v=y+j*slope+.35*Math.sin(j*.063),h=strength*Math.sin(Math.PI*j/len);
      for(let k=-1;k<=1;k++){
        const p=at(Math.floor(x+j),Math.floor(v)+k);
        track[p]=Math.max(track[p],h*(1-Math.abs(k)*.76));
      }
    }
  }
  const height=new Float32Array(count), data=new Uint8Array(count*4), normal=new Uint8Array(count*4);
  for(let i=0;i<count;i++){
    const grain=random()-.5;
    // R deposition, G gloss breakup, B abrasion, A soil inclusions.
    data[i*4]=byte(.47+.54*large[i]+.37*patch[i]+.26*runs[i]+.24*grit[i]+.08*peel[i]+.55*spots[i]);
    data[i*4+1]=byte(.5+.32*patch[i]+.26*grit[i]+.30*peel[i]+.21*grain+.39*brush[i]);
    data[i*4+2]=byte(track[i]+.14*Math.max(0,brush[i]+grain));
    data[i*4+3]=byte(.15+.58*spots[i]+.25*grit[i]+.15*peel[i]+.30*Math.max(0,grain));
    height[i]=.38*peel[i]+.14*grain+.25*grit[i]+.18*brush[i]-.7*track[i]+.26*spots[i];
  }
  for(let y=0;y<N;y++)for(let x=0;x<N;x++){
    const u=(height[at(x-1,y)]-height[at(x+1,y)])*.5;
    const v=(height[at(x,y-1)]-height[at(x,y+1)])*.5;
    const l=1/Math.hypot(u,v,1), i=4*at(x,y);
    normal[i]=byte(.5+.5*u*l);normal[i+1]=byte(.5+.5*v*l);normal[i+2]=byte(.5+.5*l);normal[i+3]=255;
  }
  write('Machine_Masks',N,N,data);
  write('Machine_Normal',N,N,normal);
}
