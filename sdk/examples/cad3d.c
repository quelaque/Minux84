/* cad3d.c - 3D CAD: wireframe models of boxes, cylinders, cones and
 * spheres, drawn in lines like the CAD programs of the 1980s.
 *     cad3d [model.c3d]
 * Drag in empty space to turn the model around; click a solid to select
 * it, drag it to move it (on the ground, or up and down when you look from
 * the side). Edit Shape types exact sizes in millimetres. Hidden Lines
 * leaves out each solid's back edges and draws a curved surface by its
 * outline; without it every edge shows.
 * All arithmetic is integer: a 64-entry sine table, 14-bit fractions.
 * A model file: "M84D", the number of solids (16-bit), 14 bytes each.     */
#include "minux84.h"

static const m84_api *os;
static unsigned char *scr;
#define VX0 8                      /* the view on the screen */
#define VY0 24
#define VX1 504
#define VY1 318
#define MAXO 40
enum { BOX=1, CYL, CONE, SPH };
/* box: a corner + w,d,h; cylinder, cone, sphere: the centre of the base + r,tilt,h.
   spin: turned about the vertical through x,y (256 to a turn); tilt (cylinder,
   cone): laid over about the x axis first, so 64 makes a lying pipe. */
struct obj { char k; unsigned char spin; short x, y, z, a, b, c; };
static struct obj ob[MAXO], uob[MAXO];
static int no, uno, can_undo, sel=-1, dirty, hidden=1, ground=1;
static int yaw=-32, pitch=22, zoom=128;          /* angles: 256 to a turn; zoom: 256 = 1 pixel per mm */
static char fname[48];
static const char *const kname[5]={"","Box","Cylinder","Cone","Sphere"};
static const short sintab[65]={0,402,804,1205,1606,2006,2404,2801,3196,3590,3981,4370,4756,5139,5520,5897,6270,6639,7005,7366,7723,8076,8423,8765,9102,9434,9760,10080,10394,10702,11003,11297,11585,11866,12140,12406,12665,12916,13160,13395,13623,13842,14053,14256,14449,14635,14811,14978,15137,15286,15426,15557,15679,15791,15893,15986,16069,16143,16207,16261,16305,16340,16364,16379,16384};
static int isin(int a){ a&=255; return a<64?sintab[a]:a<128?sintab[128-a]:a<192?-sintab[a-128]:-sintab[256-a]; }
static int icos(int a){ return isin(a+64); }

static const char *const titles[]={"File","Edit","Add","View",0};
static const char *const m_file[]={"New|N","Open...|O","Save|S","Save As...","-","Quit|Q",0};
static const char *m_edit[]={"(Undo|Z","-","(Edit Shape...|E","(Turn 90 Degrees|R","(Duplicate|D","(Delete",0};
static const char *const m_add[]={"Box|B","Cylinder|L","Cone","Sphere",0};
static const char *m_view[]={"Isometric|I","Front","Top","Right Side","-","Zoom In|=","Zoom Out|-","-","!Hidden Lines","!Ground",0};
static const char *const *const items[]={m_file,(const char*const*)m_edit,m_add,(const char*const*)m_view};
static void menu_marks(void){
  m_edit[0]=can_undo?"Undo|Z":"(Undo|Z"; m_edit[2]=sel>=0?"Edit Shape...|E":"(Edit Shape...|E";
  m_edit[3]=sel>=0?"Turn 90 Degrees|R":"(Turn 90 Degrees|R"; m_edit[4]=sel>=0?"Duplicate|D":"(Duplicate|D"; m_edit[5]=sel>=0?"Delete":"(Delete";
  m_view[8]=hidden?"!Hidden Lines":"Hidden Lines"; m_view[9]=ground?"!Ground":"Ground"; }

/* ---- the camera: world (mm, z up) -> camera (right, up, depth) -> screen ---- */
static int cy_, sy_, cp_, sp_;
static void camera(void){ cy_=icos(yaw); sy_=isin(yaw); cp_=icos(pitch); sp_=isin(pitch); }
static void project(int x,int y,int z,short*X,short*Y,short*U,short*D,short*R){
  /* 16 x 16 -> 32-bit products: one MULS each on the 68000 */
  #define M(a,b) ((long)(short)(a)*(short)(b))
  long x1=(M(x,cy_)-M(y,sy_))>>14, y1=(M(x,sy_)+M(y,cy_))>>14;
  long up=(M(z,cp_)+M(y1,sp_))>>14, d=(M(y1,cp_)-M(z,sp_))>>14;
  *R=x1; *U=up; *D=d; *X=(VX0+VX1)/2+((x1*zoom)>>8); *Y=(VY0+VY1)/2+60-((up*zoom)>>8); }

/* ---- pixels (clipped to the view) ---- */
static int bold;
static int xorm;                  /* XOR: drawing the same lines again takes them away */
static void plot(int x,int y){ if(x<=VX0||x>=VX1-1||y<=VY0||y>=VY1-1) return; if(xorm) scr[y*64+(x>>3)]^=0x80>>(x&7); else scr[y*64+(x>>3)]|=0x80>>(x&7); }
static void line(int x0,int y0,int x1,int y1,int dotted){
  int dx=x1>x0?x1-x0:x0-x1, dy=y1>y0?y0-y1:y1-y0, sx=x0<x1?1:-1, sy=y0<y1?1:-1, e=dx+dy, n=0;
  if(dx>3000||-dy>3000) return;
  for(;;){ if(!dotted||!(n&2)){ plot(x0,y0); if(bold){ plot(x0+1,y0); plot(x0,y0+1); } }
    if(x0==x1&&y0==y1) break; n++; int e2=2*e; if(e2>=dy){ e+=dy; x0+=sx; } if(e2<=dx){ e+=dx; y0+=sy; } } }
/* ---- a solid as faces: each face lists its corners (outward, counter-
   clockwise) and which of its edges are soft (on a curved surface) ---- */
#define MV 64
#define MF 80
static short X[MV],Y[MV],U[MV],D[MV],R[MV];
static short fi[300], fo[MF], fn[MF]; static unsigned short fs[MF]; static char front[MF];
static int nv, nf, nfi;
/* a corner, given relative to the solid's base point, turned as the solid is */
static int px_,py_,pz_,rsc,rss,rtc,rts;
static void vert(int lx,int ly,int lz){
  long ty=(M(ly,rtc)-M(lz,rts))>>14, tz=(M(ly,rts)+M(lz,rtc))>>14;
  long x=(M(lx,rsc)-M(ty,rss))>>14, y=(M(lx,rss)+M(ty,rsc))>>14;
  project(px_+(int)x,py_+(int)y,pz_+(int)tz,&X[nv],&Y[nv],&U[nv],&D[nv],&R[nv]); nv++; }
static void face(int n,const short*ix,unsigned soft){ int i; fo[nf]=nfi; fn[nf]=n; fs[nf]=soft; for(i=0;i<n;i++) fi[nfi++]=ix[i]; nf++; }
static void face4(int a,int b,int c,int d,unsigned soft){ short t[4]; t[0]=a; t[1]=b; t[2]=c; t[3]=d; face(4,t,soft); }
static void face3(int a,int b,int c,unsigned soft){ short t[3]; t[0]=a; t[1]=b; t[2]=c; face(3,t,soft); }
#define NS 16                      /* sides of a cylinder or cone */
static void build(const struct obj*o){
  int i,j,tilt=o->k==CYL||o->k==CONE?o->b:0; nv=nf=nfi=0;
  px_=o->x; py_=o->y; pz_=o->z; rsc=icos(o->spin); rss=isin(o->spin); rtc=icos(tilt); rts=isin(tilt);
  if(o->k==BOX){ int x=0,y=0,z=0,w=o->a,d=o->b,h=o->c;
    vert(x,y,z); vert(x+w,y,z); vert(x+w,y+d,z); vert(x,y+d,z); vert(x,y,z+h); vert(x+w,y,z+h); vert(x+w,y+d,z+h); vert(x,y+d,z+h);
    face4(0,3,2,1,0); face4(4,5,6,7,0); face4(0,1,5,4,0); face4(1,2,6,5,0); face4(2,3,7,6,0); face4(3,0,4,7,0); return; }
  if(o->k==CYL||o->k==CONE){ int r=o->a,h=o->c; short cap[NS];
    for(i=0;i<NS;i++) vert((int)(((long)r*icos(i*256/NS))>>14),(int)(((long)r*isin(i*256/NS))>>14),0);
    if(o->k==CYL) for(i=0;i<NS;i++) vert((int)(((long)r*icos(i*256/NS))>>14),(int)(((long)r*isin(i*256/NS))>>14),h);
    else vert(0,0,h);
    for(i=0;i<NS;i++){ j=i+1<NS?i+1:0;
      if(o->k==CYL) face4(i,j,NS+j,NS+i,0xA); else face3(i,j,NS,0x6); }
    for(i=0;i<NS;i++) cap[i]=NS-1-i; face(NS,cap,0);
    if(o->k==CYL){ for(i=0;i<NS;i++) cap[i]=NS+i; face(NS,cap,0); }
    return; }
  if(o->k==SPH){ int r=o->a, la, lo; const int NL=6, NO=12;
    vert(0,0,0);
    for(la=1;la<NL;la++){ int a=la*128/NL-64, rr=(int)(((long)r*icos(a))>>14), zz=r+(int)(((long)r*isin(a))>>14);
      for(lo=0;lo<NO;lo++) vert((int)(((long)rr*icos(lo*64/3))>>14),(int)(((long)rr*isin(lo*64/3))>>14),zz); }
    vert(0,0,2*r);
    int top=nv-1;
    for(lo=0;lo<NO;lo++){ j=lo+1<NO?lo+1:0; face3(0,1+j,1+lo,7); face3(top,1+(NL-2)*NO+lo,1+(NL-2)*NO+j,7); }
    for(la=0;la<NL-2;la++) for(lo=0;lo<NO;lo++){ j=lo+1<NO?lo+1:0; int b=1+la*NO, t=b+NO; face4(b+lo,b+j,t+j,t+lo,15); } } }
/* a face is in front when its corners go round counter-clockwise on the screen */
static void facing(void){ int f,i; for(f=0;f<nf;f++){ long a=0; const short*ix=fi+fo[f];
    for(i=0;i<fn[f];i++){ int p=ix[i], q=ix[i+1<fn[f]?i+1:0]; a+=(long)X[p]*Y[q]-(long)X[q]*Y[p]; } front[f]=a<0; } }
static int edge_back(int p,int q){ int f,i; for(f=0;f<nf;f++){ const short*ix=fi+fo[f]; for(i=0;i<fn[f];i++) if(ix[i]==q&&ix[i+1<fn[f]?i+1:0]==p) return !front[f]; } return 1; }
/* paint a face white (so that what is behind it disappears): each edge
   walks its rows with one division, keeping the left and right ends */
static short xl[VY1-VY0], xr[VY1-VY0]; static int xinit;
static void whiten(int f){
  const short*ix=fi+fo[f]; int n=fn[f], i, y, y0=VY1, y1=VY0;
  if(!xinit){ for(i=0;i<VY1-VY0;i++){ xl[i]=32767; xr[i]=-32767; } xinit=1; }
  for(i=0;i<n;i++){ int a=ix[i], b=ix[i+1<n?i+1:0], ya=Y[a], yb=Y[b];
    if(ya>yb){ int t=a; a=b; b=t; t=ya; ya=yb; yb=t; }
    int s0=ya<VY0+1?VY0+1:ya, e=yb>VY1-2?VY1-2:yb; if(s0>e) continue;
    long st=ya==yb?0:((long)(X[b]-X[a])<<16)/(yb-ya), fx=(long)X[a]<<16;
    if(s0>ya) fx+=((long)(X[b]-X[a])*(s0-ya)/(yb-ya))<<16;
    if(s0<y0) y0=s0; if(e>y1) y1=e;
    for(y=s0;y<=e;y++,fx+=st){ int x=(int)(fx>>16), k=y-VY0; if(x<xl[k]) xl[k]=x; if(x>xr[k]) xr[k]=x; }
    if(ya==yb){ int k=ya-VY0; if(X[b]<xl[k]) xl[k]=X[b]; if(X[b]>xr[k]) xr[k]=X[b]; } }
  for(y=y0;y<=y1;y++){ int k=y-VY0, a=xl[k], b=xr[k]; xl[k]=32767; xr[k]=-32767;
    if(a<VX0+1) a=VX0+1; if(b>VX1-2) b=VX1-2; if(a>b) continue;
    unsigned char*r=scr+y*64; int b0=a>>3, b1=b>>3, q; unsigned char m0=0xFF>>(a&7), m1=(unsigned char)(0xFF<<(7-(b&7)));
    if(b0==b1) r[b0]&=~(m0&m1); else { r[b0]&=~m0; for(q=b0+1;q<b1;q++) r[q]=0; r[b1]&=~m1; } } }
static void draw_solid(int i){
  int f,k; build(&ob[i]); facing(); bold=(i==sel);
  if(hidden) for(f=0;f<nf;f++) if(front[f]) whiten(f);
  for(f=0;f<nf;f++) if(front[f]||!hidden){
    const short*ix=fi+fo[f];
    for(k=0;k<fn[f];k++){ int p=ix[k], q=ix[k+1<fn[f]?k+1:0];
      if(!hidden||!(fs[f]>>k&1)||edge_back(p,q)) line(X[p],Y[p],X[q],Y[q],0); } }
  bold=0; }
static long depth_of(int i){ const struct obj*o=&ob[i]; short x,y,u,d,r; int cx=o->x, cy=o->y;
  if(o->k==BOX){ cx+=o->a/2; cy+=o->b/2; } project(cx,cy,o->z+o->c/2,&x,&y,&u,&d,&r); return d; }
static short order[MAXO];
static void sort_far_first(void){ int i,j; for(i=0;i<no;i++) order[i]=i;
  for(i=1;i<no;i++){ int t=order[i]; long dt=depth_of(t); for(j=i;j>0&&depth_of(order[j-1])<dt;j--) order[j]=order[j-1]; order[j]=t; } }

/* ---- the screen ---- */
static void num(int v,char*o){ char b[8]; int i=0,k=0; if(v<0){ o[k++]='-'; v=-v; } do{ b[i++]='0'+v%10; v/=10; }while(v); while(i) o[k++]=b[--i]; o[k]=0; }
static const char *base_name(const char*p){ const char*b=p; for(;*p;p++) if(*p=='/') b=p+1; return b; }
static void put(char*b,int*k,const char*s){ while(*s&&*k<70) b[(*k)++]=*s++; }
static void putn(char*b,int*k,int v){ char t[8]; num(v,t); put(b,k,t); }
static void status(void){
  char b[72]; int k=0;
  if(sel>=0){ const struct obj*o=&ob[sel]; put(b,&k,kname[(int)o->k]); put(b,&k,"  ");
    if(o->k==BOX){ putn(b,&k,o->a); put(b,&k," x "); putn(b,&k,o->b); put(b,&k," x "); putn(b,&k,o->c); }
    else { put(b,&k,"r "); putn(b,&k,o->a); if(o->k!=SPH){ put(b,&k,"  h "); putn(b,&k,o->c); } }
    put(b,&k," mm  at "); putn(b,&k,o->x); put(b,&k,", "); putn(b,&k,o->y); put(b,&k,", "); putn(b,&k,o->z); }
  else put(b,&k,"Drag to turn the model; click a solid to select it.");
  b[k]=0; scr=os->screen(); os->fill(VX0,VY1+3,VX1,VY1+17,M84_WHITE); os->text2(VX0+4,VY1+5,b,M84_FONT_SMALL,0);
  k=0; put(b,&k,fname[0]?base_name(fname):"Untitled"); b[k]=0; os->text2(VX1-4-os->textwidth(b,M84_FONT_SMALL),VY1+5,b,M84_FONT_SMALL,0); }
static void axes(void){ short x0,y0,x,y,u,d,r; int k; static const char nm[3]={'x','y','z'};
  for(k=0;k<3;k++){ project(0,0,0,&x0,&y0,&u,&d,&r); project(k==0?40:0,k==1?40:0,k==2?40:0,&x,&y,&u,&d,&r);
    int ox=VX0+40-x0, oy=VY1-34-y0; line(x0+ox,y0+oy,x+ox,y+oy,0);
    static char t[2]; t[0]=nm[k]; if(x+ox>VX0+4&&x+ox<VX1-12&&y+oy>VY0+4&&y+oy<VY1-14) os->text2(x+ox+2,y+oy-5,t,M84_FONT_SMALL,0), scr=os->screen(); } }
static void view(int quick){
  int i; camera(); scr=os->screen(); os->fill(VX0+1,VY0+1,VX1-1,VY1-1,M84_WHITE); scr=os->screen();
  if(ground){ int g; for(g=-300;g<=300;g+=50){ short a,b,c,d,e,f,u,r; project(g,-300,0,&a,&b,&u,&d,&r); project(g,300,0,&c,&e,&u,&d,&r); line(a,b,c,e,1);
      project(-300,g,0,&a,&b,&u,&d,&r); project(300,g,0,&c,&e,&u,&d,&r); line(a,b,c,e,1); (void)f; } }
  sort_far_first();
  (void)quick; for(i=0;i<no;i++) draw_solid(order[i]);
  axes(); status(); }
/* A long menu may not fit in the room this app leaves: what it covered
   comes back white. Repaint the band above the view, its frame and the view. */
static void after_menu(void){ scr=os->screen(); os->fill(0,20,512,VY0,M84_LTGRAY); os->fill(0,20,VX0,342,M84_LTGRAY);
  os->frame(VX0,VY0,VX1,VY1); os->fill(VX1,VY0+2,VX1+2,VY1,M84_BLACK); menu_marks(); os->menubar(titles,items); view(0); }
static void screen_all(void){
  scr=os->screen(); os->fill(0,20,512,342,M84_LTGRAY); menu_marks(); os->menubar(titles,items);
  os->fill(VX0,VY0,VX1,VY1,M84_WHITE); os->frame(VX0,VY0,VX1,VY1); os->fill(VX0+2,VY1,VX1+2,VY1+2,M84_BLACK); os->fill(VX1,VY0+2,VX1+2,VY1,M84_BLACK);
  view(0); }

/* ---- picking and editing ---- */
static int inside(int f,int x,int y){ const short*ix=fi+fo[f]; int n=fn[f],i;
  for(i=0;i<n;i++){ int p=ix[i], q=ix[i+1<n?i+1:0]; if((long)(X[q]-X[p])*(y-Y[p])-(long)(Y[q]-Y[p])*(x-X[p])>0) return 0; } return 1; }
static int pick(int x,int y){ int i,f; camera(); sort_far_first();
  for(i=no-1;i>=0;i--){ build(&ob[order[i]]); facing(); for(f=0;f<nf;f++) if(front[f]&&inside(f,x,y)) return order[i]; } return -1; }
static void save_undo(void){ int i; for(i=0;i<no;i++) uob[i]=ob[i]; uno=no; can_undo=1; dirty=1; }
static int snap10(int v){ return v<0?-((-v+5)/10*10):(v+5)/10*10; }
static void add(int k){
  if(no>=MAXO){ os->alert("The model is full","(40 solids).",0); screen_all(); return; }
  save_undo(); struct obj*o=&ob[no]; int off=(no%5)*120-240;
  o->k=k; o->x=off; o->y=0; o->z=0; o->a=k==BOX?100:50; o->b=k==BOX?100:0; o->c=100;
  if(k==BOX){ o->x-=50; o->y=-50; } sel=no++; view(0); }
static int parse(const char*s,int*v,int n){ int k=0; while(*s&&k<n){ while(*s==' '||*s==',') s++; if(!*s) break;
    int neg=0,x=0,any=0; if(*s=='-'){ neg=1; s++; } while(*s>='0'&&*s<='9'){ x=x*10+*s++-'0'; any=1; } if(!any) return k; v[k++]=neg?-x:x; } return k; }
static int deg(int u){ return (int)(((long)(u&255)*360+128)/256); }
static int units(int d){ d%=360; if(d<0) d+=360; return (int)(((long)d*256+180)/360)&255; }
static void edit_shape(void){
  struct obj*o=&ob[sel]; char b[48]; int k=0,v[8],i,ok,n=o->k==BOX?7:o->k==SPH?4:7;
  putn(b,&k,o->x); put(b,&k," "); putn(b,&k,o->y); put(b,&k," "); putn(b,&k,o->z); put(b,&k,"  "); putn(b,&k,o->a);
  if(o->k==BOX){ put(b,&k," "); putn(b,&k,o->b); } if(o->k!=SPH){ put(b,&k," "); putn(b,&k,o->c); put(b,&k,"  "); putn(b,&k,deg(o->spin)); }
  if(o->k==CYL||o->k==CONE){ put(b,&k," "); putn(b,&k,deg(o->b)); } b[k]=0;
  static const char *const pr[5]={"","Box: x y z  w d h  turn","Cylinder: x y z  r h  turn tilt","Cone: x y z  r h  turn tilt","Sphere: x y z  r"};
  ok=os->ask(pr[(int)o->k],b,48)&&parse(b,v,n)==n;
  for(i=3;ok&&i<(o->k==BOX?6:o->k==SPH?4:5);i++) if(v[i]<1||v[i]>2000) ok=0;
  if(ok){ save_undo(); o->x=v[0]; o->y=v[1]; o->z=v[2]; o->a=v[3];
    if(o->k==BOX){ o->b=v[4]; o->c=v[5]; o->spin=units(v[6]); }
    else if(o->k==SPH) o->c=2*v[3];
    else { o->c=v[4]; o->spin=units(v[5]); o->b=units(v[6]); } }
  screen_all(); }
/* While dragging, only a quick outline moves (every edge once, in XOR, so
   that drawing it again takes it away); the full drawing comes when the
   button goes up, as in the CAD programs of the time. */
static void ghost(int i){ int f,k; build(&ob[i]);
  for(f=0;f<nf;f++){ const short*ix=fi+fo[f]; for(k=0;k<fn[f];k++){ int p=ix[k], q=ix[k+1<fn[f]?k+1:0]; if(p<q) line(X[p],Y[p],X[q],Y[q],0); } } }
static void preview(void){ int i; scr=os->screen(); camera(); xorm=1; if(sel>=0) ghost(sel); else for(i=0;i<no;i++) ghost(i); xorm=0; }
static void drag(int x,int y){
  int mx,my,lx=x,ly=y,hit=pick(x,y);
  if(hit!=sel){ sel=hit; menu_marks(); os->menubar(titles,items); view(0); }
  int moved=0, y0=yaw, p0=pitch; struct obj start=ob[sel>=0?sel:0];
  for(;;){ os->mouse(&mx,&my); if(!os->button()) break;
    if(mx==lx&&my==ly) continue;                       /* nothing to do while the mouse rests */
    int dx=mx-x, dy=my-y; if(!moved&&dx*dx+dy*dy<9) continue;
    if(!moved){ if(sel>=0) save_undo(); else { scr=os->screen(); os->fill(VX0+1,VY0+1,VX1-1,VY1-1,M84_WHITE); } }
    else preview();                                    /* take the last outline away */
    moved=1; lx=mx; ly=my;
    if(sel<0){ yaw=y0-dx/2; pitch=p0+dy/2; if(pitch>64) pitch=64; if(pitch<-64) pitch=-64; }
    else { long wx_=((long)dx<<8)/zoom, wy_=((long)-dy<<8)/zoom; struct obj*o=&ob[sel]; camera();
      o->x=start.x+snap10((int)((wx_*cy_)>>14));     /* screen right is (cos, -sin) on the ground */ o->y=start.y+snap10((int)((-wx_*sy_)>>14));
      if(pitch<32) o->z=start.z+snap10((int)wy_); else { o->x+=snap10((int)((wy_*sy_)>>14)); o->y+=snap10((int)((wy_*cy_)>>14)); o->z=start.z; }
      status(); }
    preview(); }
  if(moved) view(0); }

/* ---- files ---- */
static int ask_name(const char*prompt){
  char b[48]; int i,ok; for(i=0;(b[i]=fname[i]);i++); if(!b[0]){ const char*d="model.c3d"; for(i=0;(b[i]=d[i]);i++); }
  ok=os->ask(prompt,b,48)&&b[0]; screen_all(); if(ok) for(i=0;(fname[i]=b[i]);i++); return ok; }
static void save(void){
  static char h[6]; int ok,e; h[0]='M'; h[1]='8'; h[2]='4'; h[3]='D'; h[4]=no>>8; h[5]=no;
  os->busy(1); ok=os->fwrite(fname,h,6)>=0&&(!no||os->fappend(fname,(char*)ob,no*(int)sizeof(struct obj))>=0);
  e=ok?os->sync():0; os->busy(0);
  if(!ok) os->alert("The disk is full.","The model was not saved.",0);
  else if(e) os->alert(e==-44?"The disk is locked.":"The disk could not be written.","The model is kept until you quit.",0);
  else dirty=0;
  screen_all(); }
static int load(void){ static char h[6]; int n;
  if(os->fread_at(fname,0,h,6)!=6||h[0]!='M'||h[1]!='8'||h[2]!='4'||h[3]!='D') return 0;
  n=((unsigned char)h[4]<<8)|(unsigned char)h[5]; if(n>MAXO) n=MAXO;
  no=os->fread_at(fname,6,(char*)ob,n*(int)sizeof(struct obj))/(int)sizeof(struct obj); if(no<0) no=0;
  sel=-1; can_undo=dirty=0; return 1; }

static int command(int m,int it){
  if(m==0){
    if((it==0||it==1||it==5)&&dirty){ int ok=os->alert("Your model is not saved.","Go on and lose it?",1); screen_all(); if(!ok) return 1; }
    if(it==0){ no=0; sel=-1; fname[0]=0; can_undo=dirty=0; screen_all(); }
    else if(it==1){ char keep[48]; int i; for(i=0;(keep[i]=fname[i]);i++);
      if(ask_name("Open which model?")){ if(!load()){ for(i=0;(fname[i]=keep[i]);i++); os->alert("That is not a model","made with CAD 3D.",0); } screen_all(); } }
    else if(it==2||it==3){ if((it==3||!fname[0])&&!ask_name("Save this model as:")) return 1; save(); }
    else if(it==5) return 0; }
  else if(m==1){
    if(it==0&&can_undo){ int i,n=no; struct obj t; for(i=0;i<MAXO;i++){ t=ob[i]; ob[i]=uob[i]; uob[i]=t; } no=uno; uno=n; sel=-1; dirty=1; view(0); }
    else if(it==2&&sel>=0) edit_shape();
    else if(it==3&&sel>=0){ save_undo(); ob[sel].spin+=64; view(0); }
    else if(it==4&&sel>=0&&no<MAXO){ save_undo(); ob[no]=ob[sel]; ob[no].x+=20; ob[no].y+=20; sel=no++; view(0); }
    else if(it==5&&sel>=0){ int i; save_undo(); for(i=sel;i<no-1;i++) ob[i]=ob[i+1]; no--; sel=-1; view(0); } }
  else if(m==2) add(it+1);
  else if(m==3){
    if(it==0){ yaw=-32; pitch=22; } else if(it==1){ yaw=0; pitch=0; } else if(it==2){ yaw=0; pitch=64; } else if(it==3){ yaw=-64; pitch=0; }
    else if(it==5&&zoom<1024) zoom*=2; else if(it==6&&zoom>64) zoom/=2; else if(it==8) hidden=!hidden; else if(it==9) ground=!ground;
    view(0); }
  menu_marks(); os->menubar(titles,items); status();
  return 1; }

int main(const m84_api *api,int argc,char**argv){
  int x,y,i; os=api;
  if(os->version<2||!os->menubar){ os->puts("cad3d: needs Minux84 0.4 or later\n"); return 1; }
  if(argc>1){ for(i=0;i<47&&(fname[i]=argv[1][i]);i++); fname[i]=0; if(!load()) no=0; }
  if(!no&&!fname[0]){ static const struct obj demo[4]={{BOX,0,-60,-60,0,120,120,60},{CYL,0,0,0,60,40,0,80},{CONE,0,0,0,140,40,0,60},{CYL,64,-100,-110,20,20,64,200}};
    for(i=0;i<4;i++) ob[i]=demo[i]; no=4; }
  screen_all();
  for(;;){
    int k=os->pollkey2();
    if(k>=0){ char c=k&0xFF; int r=1;
      if(k&M84_CMD){ if(c>='a') c-=32;
        if(c=='N') r=command(0,0); else if(c=='O') r=command(0,1); else if(c=='S') r=command(0,2); else if(c=='Q') r=command(0,5);
        else if(c=='Z') r=command(1,0); else if(c=='E') r=command(1,2); else if(c=='R') r=command(1,3); else if(c=='D') r=command(1,4); else if(c=='B') r=command(2,0); else if(c=='L') r=command(2,1);
        else if(c=='I') r=command(3,0); else if(c=='='||c=='+') r=command(3,5); else if(c=='-') r=command(3,6);
        if(!r) break; }
      else if(c==8&&sel>=0) command(1,5); }
    os->mouse(&x,&y);
    if(!os->button()) continue;
    if(y<20){ menu_marks(); os->menubar(titles,items); int r=os->menuselect(x,y);
      if(r>=0&&!command(r>>8,r&255)) break;
      after_menu(); continue; }
    if(x>VX0&&x<VX1-1&&y>VY0&&y<VY1-1){ drag(x,y); continue; }
    while(os->button()) os->mouse(&x,&y);
  }
  os->redraw();
  return 0;
}
