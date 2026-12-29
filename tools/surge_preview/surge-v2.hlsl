Texture2D s_surge;
Texture2D s_surge_noise;
float4 surge_time;
float4 surge_bearing;
float surgeSmooth(float x){return smoothstep(0.,1.,x);}
float surgeN(float x,float y){
 float2 p=frac((float2(x,y)+.5)/1024.);
 return s_surge_noise.SampleLevel(smp_linear,p,0).r;
}
float4 surge_stroke;
// Resolve the sky and geometry in proportion to their actual sample coverage.
float surgeCoverage(int2 p,out float z){
 p=clamp(p,int2(0,0),int2(screen_res.xy)-1);
#ifdef USE_MSAA
 float covered=0.;
 z=0.;
 [unroll]for(int i=0;i<MSAA_SAMPLES;i++){
  float d=s_position.Load(p,i).z;
  float occupied=step(.001,d);
  covered+=occupied;
  z+=occupied*d;
 }
 z/=max(1.,covered);
 return covered/float(MSAA_SAMPLES);
#else
 z=s_position.Load(int3(p,0)).z;
 return step(.001,z);
#endif
}
float3 surgeHash(float3 p){
 p=frac(p*float3(.1031,.1030,.0973));
 p+=dot(p,p.yxz+33.33);
 return frac((p.xxy+p.yxx)*p.zyx);
}
// Keep the channel fixed in the sky across the initial stroke and its return.
float channelBend(float h,float seed){
 float4 y=h*float4(9.,31.,104.,310.);
 float4 n=floor(y)+seed;
 float4 a=frac(n*.1031),b=frac((n+1.)*.1031);
 a*=a+33.33;
 b*=b+33.33;
 float4 offset=lerp(frac(a*(a+a)),frac(b*(b+b)),frac(y))-.5;
 return dot(offset,float4(.143,.062,.027,.011));
}
float3 horizonLightning(float3 ray,float t,float veins){
 // Undo the slow introduction so distant strikes keep a real-time cadence.
 float seconds=t<9.?8.+sqrt(324.+72.*(t-1.))-18.:t+11.;
 float beat=(seconds-8.6)/1.1;
 float id=floor(beat),age=frac(beat)*1.1;
 float energy=exp(-age*7.)+.58*step(.14,age)*exp(-max(0.,age-.14)*17.);
 if(beat<0.){
  id=surge_stroke.y<400.?-2.:-1.;
  energy=surge_stroke.x;
 }
 energy*=1.-smoothstep(21.,24.,t);
 if(energy<.012)return 0.;
 float3 key=surgeHash(float3(id,72.,13.));
 float angle=3.141593-(id-22.)*1.62+(key.x-.5)*.49;
 float2 axis=surge_bearing.xy*cos(angle)+float2(surge_bearing.y,-surge_bearing.x)*sin(angle);
 float z=dot(ray.xz,axis);
 if(z<.42)return 0.;
 float2 p=float2(dot(ray.xz,float2(axis.y,-axis.x)),ray.y)/z;
 float height=.54+.42*key.y;
 float seed=key.z*924.;
 float halo=exp2(-dot(p-float2(0.,height*.77),p-float2(0.,height*.77))*6.);
 float light=halo*(.22+.52*veins);
 if(abs(p.x)<.59 && p.y<height && p.y>-.06){
  float slope=(key.x-.5)*.45;
  float d=abs(p.x-slope*p.y-channelBend(p.y,seed));
  float channelGlow=exp2(-d*465.)*2.+.34*exp2(-d*61.);
  [unroll]for(int k=0;k<3;k++){
   float joint=height*(.36+.21*k);
   float drop=joint-p.y;
   float path=joint*slope+channelBend(joint,seed)+drop*(k==1?-.63:.48);
   float bend=channelBend(drop,seed+81.*(k+1))*.68*smoothstep(0.,.075,drop);
   channelGlow+=.75*exp2(-abs(p.x-path-bend)*510.)*step(0.,drop)*(1.-smoothstep(.07,.32,drop));
  }
  light+=channelGlow*smoothstep(-.06,.025,p.y)*(1.-smoothstep(height*.72,height,p.y));
 }
 return float3(.72,.69,1.)*(light*energy*smoothstep(.42,.72,z));
}
// Ray in world space, with scene depth converted to distance along the ray.
// Positive longitudinal coordinates point at the Generators.
float3 surgeFront(float3 scene,float3 ray,float t,float depth,float coverage,float scale){
 if(t<=14.5 || t>=24.)return scene;
 float3 source=float3(surge_bearing.x,0.,surge_bearing.y);
 float3 side=float3(source.z,0.,-source.x);
 float3 dir=float3(dot(ray,side),-ray.y,dot(ray,source));
 float ash=0.,heat=0.,soot=0.,sparks=0.;
 // Oblique dust sheets pass through the origin and keep going behind it.
 [loop]for(int j=0;j<26;j++){
  float id=float(j);
  float3 h=surgeHash(float3(id,38.,11.));
  float age=t-14.5-id*.188;
  float progress=age/(4.8+.91*h.x);
  if(progress<=0.)continue;
  float2 tilt=(h.yz-.5)*1.35;
  float facing=dir.z+dot(dir.xy,tilt);
  if(abs(facing)<.045)continue;
  float z=(1.-progress)/facing;
  if(z<=0. || z>1.7)continue;
  float strength=smoothstep(0.,.19,progress)*smoothstep(0.,.025,z)*smoothstep(.045,.28,abs(facing))
    *lerp(1.,smoothstep(-2.,3.,depth-145.*z),coverage);
  if(strength<.001)continue;
  float2 drift=(h.yz-.5)*float2(54.,33.)*progress;
  float2 q=(dir.xy+float2(0.,.103)*dir.z)*z*290.-drift;
  float span=19.*scale+min(progress,1.3)*114.;
  float radius=length(q*float2(.67,1.24))/span;
  if(radius>1.5)continue;
  float2 p=q+float2(257.,139.)*id;
  float noise=surgeN(p.x*3.+age*7.,p.y*4.-age*5.);
  float fine=surgeN(p.x*13.+noise*38.,p.y*16.+age*11.);
  float plume=smoothstep(.39,.84,noise+.48*fine-.19);
  float mask=strength*(1.-smoothstep(.52,1.5,radius+.32*(.5-noise)));
  float rift=surgeN(q.x*2.+age*12.,q.y*3.-age*14.);
  float density=mask*plume*(.026+.126*saturate(progress))*(.23+1.13*smoothstep(.32,.73,rift));
  ash+=density;
  heat+=density*(.18+.82*h.z);
 }
 // Traverse a moving world-space lattice. Each cell owns one fragment.
 // Its centre, jitter and streak fit inside it, independent of camera angle.
 const float pitch=8.;
 float3 eye=mul(m_inv_V,float4(0.,0.,0.,1.)).xyz;
 float3 velocity=-source*33.+side*1.8+float3(0.,-1.8,0.);
 float3 origin=(eye-velocity*(t-19.))/pitch;
 float3 cell=floor(origin);
 float3 stepDir=step(0.,ray)*2.-1.;
 float3 delta=pitch/max(abs(ray),.00001);
 float3 next=(.5+stepDir*(.5-frac(origin)))*delta;
 float limit=coverage>=1.?min(175.,depth+1.):175.;
 float3 across=cross(ray,float3(0.,1.,0.));
 if(dot(across,across)<.0001)across=cross(ray,float3(1.,0.,0.));
 across=normalize(across);
 float3 up=cross(across,ray);
 float nearEdge=0.;
 [loop]for(int i=0;i<42;i++){
  if(nearEdge>limit)break;
  float3 seed=surgeHash(cell);
  float3 center=(cell+.19+.62*seed-origin)*pitch;
  nearEdge=min(next.x,min(next.y,next.z));
  float3 advance=step(next,nearEdge);
  next+=advance*delta;
  cell+=advance*stepDir;
  float d=dot(center,ray);
  if(d<=.1 || d>limit)continue;
  float longitudinal=dot(center,source);
  float age=t-19.+longitudinal/33.;
  if(age<-.55 || age>4.45)continue;
  float2 lateral=float2(dot(center,side),center.y-.103*longitudinal);
  float spread=lerp(70.,12.*scale,smoothstep(0.,155.,longitudinal));
  float radius=length(lateral*float2(.67,1.24))/spread;
  if(radius>=1.4)continue;
  float3 key=surgeHash(seed*71.+5.);
  float phase=t*2.8+key.z*6.28;
  float3 flutter=side*sin(phase)*.35+float3(0.,cos(phase)*.42,0.);
  float3 chipPosition=center+flutter;
  float2 offset=float2(dot(chipPosition,across),dot(chipPosition,up));
  if(dot(offset,offset)>1.96)continue;
  float hot=step(.87,key.z);
  float angle=key.x*6.28+t*(key.y-.5)*9.;
  float3 v=velocity+side*cos(phase)*.98-float3(0.,sin(phase)*1.176,0.);
  float2 motion=float2(dot(v,across),dot(v,up));
  float2 axis=hot>.5 && length(motion)>.01?normalize(motion):float2(cos(angle),sin(angle));
  float along=dot(offset,axis);
  float acrossChip=dot(offset,float2(-axis.y,axis.x));
  float size=.035+.176*key.y*key.y;
  float width=size*lerp(.23+.63*key.x,.21,hot);
  float tail=lerp(size*(.65+.95*key.z),.012*length(motion),hot);
  float a=along/max(.01,tail);
  float cut=abs(acrossChip+width*(a*.39+sin(a*5.+key.z*9.)*.24));
  float chip=max(cut+width*(abs(a)*.5+a*.25),abs(along)-tail+width);
  float dist=lerp(chip,length(float2(max(0.,abs(along)-tail),acrossChip)),hot);
  float mask=smoothstep(-.55,.45,age)*(1.-smoothstep(3.25,4.45,age))
    *(1.-smoothstep(.54,1.4,radius))*(1.-smoothstep(145.,175.,d))
    *lerp(1.,smoothstep(-.2,.3,depth-d),coverage);
  float aa=max(.001,d/315.);
  float opacity=mask*saturate((width-dist)/aa+.5)*saturate(width*2.6/aa);
  soot+=opacity*(1.-hot);
  sparks+=hot*opacity*(.5+key.x)+hot*mask*.075*exp2(-dist*1.8/aa);
 }
 float envelope=1.-smoothstep(22.,24.,t);
 float3 dustColor=lerp(float3(.035,.007,.012),float3(.59,.084,.026),heat/max(.001,ash));
 scene=lerp(scene,dustColor,(1.-exp(-ash))*envelope);
 scene=lerp(scene,float3(.027,.009,.011),saturate(soot)*.91*envelope);
 return scene+sparks*float3(2.1,1.19,.61)*envelope;
}

// Use the world direction on the sky dome, with no longitude seam or pole.
// Each face fades out before its projection goes edge-on.
float domeNoise(float3 p,float3 weights,float2 drift){
 float2 a=p.zy+drift;
 float2 b=p.xz+drift;
 float2 c=p.xy+drift;
 return dot(weights,float3(surgeN(a.x,a.y),surgeN(b.x,b.y),surgeN(c.x,c.y)));
}
float3 stormScene(float3 img,float2 pix,float depth){
 float t=surge_time.x;
 float storm=surgeSmooth((t-1.)/6.)*(1.-surgeSmooth((t-20.)/4.));
 float tint=surge_time.y,shape=surge_time.z,charge=surge_time.w;
 if(tint<.001)return img;
 float wave=surgeSmooth((t-16.)/4.5),hit=exp(-pow(abs(t-20.1),2.)*2.),wind=t*9.;
 float last=t>=19.7?19.7:t>=18.4?18.4:t>=16.2?16.2:t>=14.6?14.6:t>=12.?12.:t>=10.?10.:t>=7.6?7.6:5.2;
 float flash=t<last?0.:charge*exp(-(t-last)*4.);
 float arc=charge*storm*(.41+.12*sin(5.*t)+.13*cos(t*3.)+flash*.62);
 // The storm faces the atlas epicentre, independently of the player's yaw.
 float3 ray=mul((float3x3)m_inv_V,float3(pix*pos_decompression_params.zw-pos_decompression_params.xy,1.));
 float3 forward=float3(surge_bearing.x*cos(.32),sin(.32),surge_bearing.y*cos(.32));
 float3 rightDir=float3(surge_bearing.y,0.,-surge_bearing.x);
 float3 upDir=cross(forward,rightDir);
 float rayLength=length(ray); ray/=rayLength;
 float ahead=dot(ray,forward);
 float facing=smoothstep(.48,.79,ahead);
 float2 local=float2(dot(ray,rightDir),dot(ray,upDir))/max(.36,ahead);
 // Fixed reference lens: turning, zooming and changing aspect ratio do
 // not move the discharge off the world horizon. Z is in PDA atlas units.
 float2 lens=float2(16./9.,-1.)*tan(radians(75.)*.5);
 float2 skyUV=.5+.5*local/lens;
 float2 xy=((skyUV-.5)/1.02+.5)*float2(800.,450.);
 // Perspective falloff softened near the source. Jupiter is the 1x view.
 float scale=sqrt((780.*780.+600.*600.)/(surge_bearing.z*surge_bearing.z+600.*600.));
 float2 base=float2(.5,.5-.5*tan(.32)/lens.y);
 float2 uv=base+(skyUV-base)/scale;
 float2 vortex=((uv-.5)/1.02+.5)*float2(800.,450.);
 float visibility=smoothstep(.0,.04,min(min(uv.x,1.-uv.x),min(uv.y,1.-uv.y)))*step(.05,ahead);
 uv=saturate(uv);
 float cx=400.+sin(t*.67+3.)*10.,cy=104.+133.*surgeSmooth((t-2.)/7.);
 float x=xy.x,y=xy.y,u=vortex.x-cx,v=(vortex.y-cy)*2.28;
 float r=length(float2(u,v));
 float edge=lerp(.69+.10*max(0.,ahead),max(.59,1.-.0000022*((x-cx)*(x-cx)+(y-221.)*(y-221.))),facing);
 float xx=x+200.-t*3.,yy=y*2.85+300.;
 float warp=surgeN(xx*.83+wind,yy*.83)*115.-60.;
 float mass=surgeN(xx*1.85+warp,yy*1.85+warp+wind)+.48*surgeN(xx*4.6-wind,yy*4.6+warp)-.77;
 float dist=max(0.,r+warp*1.6+mass*94.);
 float core=facing/(1.+dist*dist*.00032),rim=facing/(1.+(dist-132.)*(dist-132.)*.00017);
 float mist=surgeN(x*.86-wind,y*1.95+wind*.3);
 if(facing<1.){
  float3 weights=ray*ray;
  weights*=weights;
  weights/=dot(weights,float3(1,1,1));
  float3 p=ray*float3(460.,-1140.,460.);
  float swirl=domeNoise(p*.83,weights,float2(wind,281.))*115.-60.;
  float clouds=domeNoise(p*1.85,weights,float2(swirl,swirl+wind))
              +.48*domeNoise(p*4.6,weights,float2(-wind,swirl))-.77;
  mass=lerp(clouds,mass,facing);
  mist=lerp(domeNoise(p*.8,weights,float2(-wind,wind*.3)),mist,facing);
 }
 float veins=surgeSmooth(.51+mass*2.9),glow=(core*1.2+rim*.09)*(.56+veins)*arc;
 float blood=(.09+veins*.44+mist*.52)*(1.-.46*rim)+.14*rim*veins;
 float skyY=lerp(338.-ray.y*385.,y,facing);
 float fogAmount=surgeSmooth((skyY-202.)/146.);
 float3 sky=blood*float3(151,13,18)+fogAmount*float3(48,10,7)+glow*float3(177,175,235)+float3(0,0,rim*8.);
 float haze=tint*(.4+mist)*max(0.,1.-abs(skyY-338.)/85.);
 float3 air=haze*float3(78,14,9);
 float f=flash*storm*12.;
 float4 layer=visibility*s_surge.SampleLevel(smp_rtlinear,float2(uv.x,clamp(uv.y,.001,.999)*.5),0);
 float sidePulse=step(.01,surge_stroke.x)*(1.-smoothstep(110.,185.,abs(vortex.x-surge_stroke.y)));
 layer*=lerp(shape,1.,sidePulse);
 float4 debris=s_surge.SampleLevel(smp_rtlinear,float2(pix.x*screen_res.z,.5+.5*pix.y*screen_res.w),0);
 // Retain the moving weather clouds while the sky turns red, before the vortex arrives.
 float lum=dot(img,float3(.3,.59,.11));
 float3 crimson=(float3(.105,.009,.017)+lum*float3(.53,.079,.047))*edge+air/255.;
 float3 bg=lerp(img,lerp(crimson,saturate(((sky+air+float3(hit*51.,0,0))*edge+f)/255.),shape),tint);
 float2 strokeDelta=(vortex-surge_stroke.yz)/float2(120.,66.);
 float earlyLight=facing*surge_stroke.x*exp2(-dot(strokeDelta,strokeDelta));
 bg+=float3(.59,.63,.87)*earlyLight*(.5+veins)+surge_stroke.x*float3(.065,.06,.09);
 float hr=saturate(length(vortex-float2(cx,cy))/95.);
 float4 mid=float4(163,140,255,.467);
 float4 halo=hr<.28?lerp(float4(244,223,255,1.),mid,hr/.28):lerp(mid,float4(135,87,255,0.),(hr-.28)/.72);
 bg=bg*(1.-layer.a)+(layer.rgb+halo.rgb*halo.a*min(.95,arc)*(1.-wave)*facing)/255.;
 bg+=horizonLightning(ray,t,veins);
 float coverage=surgeCoverage(int2(pix),depth);
 float3 ground=img*float3(.38,.105,.135)+lum*float3(.43,.045,.04)+float3(.19,.026,.022)*saturate(depth*.007);
 ground+=arc*float3(.43,.34,.61)*lum*(.2+facing/(1.+u*u*.00018));
 ground+=lum*float3(.48,.5,.67)*surge_stroke.x;
 ground+=air/255.*saturate(depth*.008);
 float3 scene=lerp(bg,lerp(img,ground,tint),coverage);
 scene=surgeFront(scene,ray,t,depth*rayLength,coverage,scale);
 debris.a*=1.-.94*smoothstep(14.5,18.,t);
 return lerp(scene,debris.rgb/255.,debris.a);
}
