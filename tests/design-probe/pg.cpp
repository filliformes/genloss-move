// GenLoss probe: writes raw float files for each case
#include "/gen/gen_engine.h"
#include <cstdio>
#include <string>
using namespace gen;
static const float FS=44100;
static void dump(const char*n,const std::vector<float>&v){FILE*f=fopen((std::string("/out/")+n).c_str(),"wb");fwrite(v.data(),4,v.size(),f);fclose(f);}
static Settings base(){Settings s;s.wow=0;s.flutter=0;s.saturate=0;s.failure=0;s.model=0;s.noise=0;s.dry=0;s.crinkle=64;return s;}
static void run(const char*n,Settings s,std::vector<float> in){Engine e;e.set(s);e.prepare(FS);std::vector<float> l=in,r=in;e.process(l.data(),r.data(),l.data(),r.data(),(int)in.size());dump(n,l);}
int main(){
  int N=(int)(FS*20); std::vector<float> sine(N),quiet(N,0.f),lo(N),imp(N,0.f);
  for(int i=0;i<N;i++){sine[i]=0.25f*sin(2*M_PI*1000.0*i/FS);} imp[1000]=0.01f;
  char b[64];
  for(int h:{8,32,64,96,127})for(int nz:{1,2}){auto s=base();s.noise=nz;s.hiss=h;s.mechNoise=64;sprintf(b,"g_hiss_%d_%d.f32",nz,h);run(b,s,quiet);}
  for(int w:{16,32,64,96,127}){auto s=base();s.wow=w;sprintf(b,"g_wow_%d.f32",w);run(b,s,sine);auto t=base();t.flutter=w;sprintf(b,"g_flt_%d.f32",w);run(b,t,sine);}
  for(int w:{0,32,50,64,96,127}){auto s=base();s.saturate=w;sprintf(b,"g_sat_%d.f32",w);run(b,s,sine);}
  for(int k=0;k<kNumModels;k++){auto s=base();s.model=kModelCC[k];sprintf(b,"g_model_%d.f32",k);run(b,s,imp);}
  for(int f:{16,32,64,96,127}){auto s=base();s.failure=f;s.dropByp=s.snagByp=true;sprintf(b,"g_crk_%d.f32",f);run(b,s,quiet);}
  {std::vector<float> nz(N);Rng r(77);for(auto&x:nz)x=0.2f*r.next();dump("noise_in.f32",nz);auto s=base();s.wow=45;s.dry=2;run("g_mix.f32",s,nz);}
}
