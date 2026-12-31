#include "/mello/mello.c"
static mello_t *M;
static void reset(void){memset(M,0,sizeof *M);M->sm_input=0.5f;M->sm_bias=0.5f;M->fx.rng=12345;M->sm_dj_filter=0.5f;M->fx.dj_djf_smooth=0.5f;M->fx.prev_dj_mode=-1;}
static void dump(const char*n,float*x,int N){char p[128];sprintf(p,"/out/%s",n);FILE*f=fopen(p,"wb");fwrite(x,4,N,f);fclose(f);}
typedef void(*fx)(mello_t*,float*,float*,int);
static void run(const char*n,fx f,const float*in,int N){float*l=malloc(4*N),*r=malloc(4*N);memcpy(l,in,4*N);memcpy(r,in,4*N);for(int i=0;i+128<=N;i+=128)f(M,l+i,r+i,128);dump(n,l,N);free(l);free(r);}
int main(){
  M=calloc(1,sizeof *M);int N=44100*20;float*sine=malloc(4*N),*imp=calloc(N,4),*zero=calloc(N,4),*dc=malloc(4*N);char b[64];
  for(int i=0;i<N;i++){sine[i]=0.25f*sin(2*M_PI*1000.0*i/44100);dc[i]=0.1f;} imp[1000]=0.01f;
  for(int k=0;k<=4;k++){float d=k*.25f;for(int st=0;st<6;st+=5){reset();M->p_tape_style=st;M->sm_degrade=d;sprintf(b,"m_deg_%d_%d.f32",st,k*25);run(b,apply_tape_stage,dc,N);}}
  reset();M->sm_degrade=1;run("m_deg_silence.f32",apply_tape_stage,zero,N);
  for(int st=1;st<6;st++){for(int k=0;k<=4;k++){reset();M->p_tape_style=st;M->sm_tape_sat=k*.25f;sprintf(b,"m_sat_%d_%d.f32",st,k*25);run(b,apply_tape_stage,sine,N);}
    reset();M->p_tape_style=st;sprintf(b,"m_style_%d.f32",st);run(b,apply_tape_stage,imp,N);}
  for(int k=0;k<=8;k++){reset();M->sm_dj_filter=M->fx.dj_djf_smooth=k/8.f;sprintf(b,"m_dj_%d.f32",k);run(b,fx_dj_filter,imp,N);}
  /* limiter pump: kick + pad file made by python */
  FILE*f=fopen("/out/beat.f32","rb");if(f){float*bt=calloc(N,4);int n=fread(bt,4,N,f);fclose(f);for(int k=0;k<=2;k++){reset();M->sm_lim=k*.5f;sprintf(b,"m_lim_%d.f32",k*50);run(b,apply_limiter,bt,n);}}
}
