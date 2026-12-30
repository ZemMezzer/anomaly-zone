struct YardAxes {
 Fvector axis[3];
 YardAxes(float a,float rx,float rz){
  float c=cosf(a),s=sinf(a),u=cosf(rx),v=sinf(rx),b=cosf(rz),d=sinf(rz);
  axis[0].set(c*b,d,s*b);
  axis[1].set(-c*d*u-s*v,b*u,-s*d*u+c*v);
  axis[2].set(c*d*v-s*u,-b*v,s*d*v+c*u);
 }
 float half(float w,float h,float l)const{
  return .5f*(fabsf(axis[0].y)*w+fabsf(axis[1].y)*h+fabsf(axis[2].y)*l);
 }
};
