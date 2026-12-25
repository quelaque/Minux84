/* basic.c - Minux84 BASIC, in the spirit of the home computers' BASICs.
 * It runs as an app (it used to be built into the kernel):
 *     basic            interactive: NEW LIST RUN [n] SAVE LOAD FILES BYE
 *     basic prog.bas   load and run a program
 * Statements: PRINT (or ?)  INPUT  LET  IF..THEN  GOTO  GOSUB  RETURN
 *             FOR..TO..STEP  NEXT  REM  END  STOP  CLS  BEEP
 * Several statements on a line go between colons. Numbers have up to three
 * decimals (kept as thousandths in 32 bits: about -2,000,000 to 2,000,000).
 * Variables are A-Z. Functions: RND(1) a fraction from 0 to 0.999, RND(n)
 * a whole number from 0 to n-1, INT(x), ABS(x); CHR$(n) in PRINT (205 and
 * 206 are the two diagonals, as on the Commodore 64, so the famous maze
 *     10 PRINT CHR$(205.5+RND(1)); : GOTO 10
 * runs). GOTO or RUN typed directly starts the program there.
 * Pictures and sound: PSET x,y  LINE x1,y1,x2,y2  CIRCLE x,y,r draw in the
 * Terminal window (x 0-383, y 0-233); SOUND hz,ticks plays a tone.
 * Command-period stops a running program.                                 */
#include "minux84.h"

static const m84_api *os;
#define NPL 100                     /* program lines, up to 77 characters each */
struct pline { unsigned short num; char t[78]; };
static struct pline prog[NPL]; static int nprog;
#define SC 1000                     /* numbers are thousandths */
static int vars[26]; static const char *bp, *resume; static int berr, bpc, brun;
struct gfr { int line; const char *pos; }; static struct gfr gstk[16]; static int gsp;
struct ffr { int v, lim, step, line; const char *pos; }; static struct ffr fstk[8]; static int fsp;
static void kputc(char c){ os->putc(c); }
static void kputs(const char*s){ os->puts(s); }
static void kputi(int n){ os->putn(n); }
static void scpy(char*d,const char*s,int max){ int i=0; while(s[i]&&i<max-1){ d[i]=s[i]; i++; } d[i]=0; }
static int fmul(int a,int b){ int s=1; if(a<0){ a=-a; s=-s; } if(b<0){ b=-b; s=-s; } return s*((a/SC)*b+(a%SC)*b/SC); }
static int fdiv(int a,int b){ int s=1; if(a<0){ a=-a; s=-s; } if(b<0){ b=-b; s=-s; }
  if(b>2000000) return s*(a/(b/SC)); return s*((a/b)*SC+(a%b)*SC/b); }
static void kputv(int v){ char t[16]; int k=0,f; if(v<0){ kputc('-'); v=-v; } kputi(v/SC); f=v%SC;
  if(f){ t[k++]='.'; t[k++]='0'+f/100; t[k++]='0'+f/10%10; t[k++]='0'+f%10; while(t[k-1]=='0') k--; t[k]=0; kputs(t); } }


static void bsp(void){while(*bp==' ')bp++;}
static int kw(const char*k){ bsp(); int i=0; while(k[i]&&bp[i]==k[i])i++; if(k[i])return 0; bp+=i; return 1; }
static int bexpr(void);
static int bclose(int v){ bsp(); if(*bp==')')bp++; else berr=1; return v; }
static int bnum(void){ int v=0,f=0,d=SC/10; while(*bp>='0'&&*bp<='9') v=v*10+(*bp++-'0');
  if(*bp=='.'){ bp++; while(*bp>='0'&&*bp<='9'){ f+=(*bp++-'0')*d; d/=10; } } return v*SC+f; }
static int bprim(void){ bsp();
  if(*bp=='('){bp++; return bclose(bexpr());}
  if(*bp=='-'){bp++; return -bprim();}
  if((*bp>='0'&&*bp<='9')||*bp=='.') return bnum();
  if(kw("RND(")){ int n=bclose(bexpr()); if(n<=SC) return os->random(SC); return os->random(n/SC)*SC; }
  if(kw("ABS(")){ int n=bclose(bexpr()); return n<0?-n:n; }
  if(kw("INT(")){ int n=bclose(bexpr()); return n>=0?n/SC*SC:-((-n+SC-1)/SC*SC); }
  if(*bp>='A'&&*bp<='Z') return vars[*bp++-'A'];
  berr=1; return 0; }
static int bmul(void){ int v=bprim(); for(;;){ bsp();
  if(*bp=='*'){bp++; v=fmul(v,bprim());}
  else if(*bp=='/'){bp++; int d=bprim(); if(!d){berr=2;return 0;} v=fdiv(v,d);}
  else return v; } }
static int badd(void){ int v=bmul(); for(;;){ bsp(); if(*bp=='+'){bp++;v+=bmul();} else if(*bp=='-'){bp++;v-=bmul();} else return v; } }
static int bexpr(void){ int a=badd(); bsp();
  if(bp[0]=='<'&&bp[1]=='>'){bp+=2;return (a!=badd())*SC;}
  if(bp[0]=='<'&&bp[1]=='='){bp+=2;return (a<=badd())*SC;}
  if(bp[0]=='>'&&bp[1]=='='){bp+=2;return (a>=badd())*SC;}
  if(*bp=='<'){bp++;return (a<badd())*SC;}
  if(*bp=='>'){bp++;return (a>badd())*SC;}
  if(*bp=='='){bp++;return (a==badd())*SC;}
  return a; }
static int findline(int n){int i;for(i=0;i<nprog;i++)if(prog[i].num==n)return i;return -1;}
static int bgoto(int n){ int i=findline(n/SC); if(i<0){berr=3;return -1;} bpc=i; resume=0; return 1; }
static int bvar(void){ bsp(); if(*bp<'A'||*bp>'Z'){berr=1;return -1;} return *bp++-'A'; }
/* drawing in the Terminal window, straight into the screen's memory */
static unsigned char *scr;
static void bplot(int x,int y){ if(x<0||y<0||x>=M84_WIN_X1-M84_WIN_X0||y>=M84_WIN_Y1-M84_WIN_Y0) return;
  x+=M84_WIN_X0; y+=M84_WIN_Y0; scr[y*64+(x>>3)]|=0x80>>(x&7); }
static void bline_(int x0,int y0,int x1,int y1){ int dx=x1>x0?x1-x0:x0-x1, dy=y1>y0?y0-y1:y1-y0, sx=x0<x1?1:-1, sy=y0<y1?1:-1, e=dx+dy, n=0;
  for(;;){ bplot(x0,y0); if((x0==x1&&y0==y1)||++n>2000) break; int e2=2*e; if(e2>=dy){ e+=dy; x0+=sx; } if(e2<=dx){ e+=dx; y0+=sy; } } }
static void bcircle(int cx,int cy,int r){ int x=r,y=0,e=1-r; if(r<0||r>1000) return;
  while(x>=y){ bplot(cx+x,cy+y); bplot(cx-x,cy+y); bplot(cx+x,cy-y); bplot(cx-x,cy-y); bplot(cx+y,cy+x); bplot(cx-y,cy+x); bplot(cx+y,cy-x); bplot(cx-y,cy-x);
    y++; if(e<0) e+=2*y+1; else { x--; e+=2*(y-x)+1; } } }
/* n numbers separated by commas */
static int bargs(int*v,int n){ int i; for(i=0;i<n;i++){ if(i){ bsp(); if(*bp!=','){ berr=1; return 0; } bp++; } v[i]=bexpr()/SC; if(berr) return 0; } return 1; }
/* one statement: 0 = go on, 1 = jump (bpc, resume), 2 = end, 3 = skip the
   rest of the line (IF was false), -1 = error */
static int bstmt(void){
  bsp(); if(!*bp||*bp==':') return 0; if(kw("REM")){ while(*bp) bp++; return 0; }
  if(kw("PRINT")||kw("?")){ int nl=1; for(;;){ bsp(); if(!*bp||*bp==':')break;
      if(*bp=='"'){ bp++; while(*bp&&*bp!='"')kputc(*bp++); if(*bp)bp++; }
      else if(kw("CHR$(")){ int c=bclose(bexpr())/SC; if(berr)return -1;
        kputc(c==205?(char)128:c==206?(char)129:c==13?'\n':c>=32&&c<127?c:'?'); }
      else { int v=bexpr(); if(berr)return -1; kputv(v); }
      nl=1; bsp(); if(*bp==';'){bp++;nl=0;} else if(*bp==','){bp++;kputc(' ');nl=0;} else break; }
    if(nl)kputc('\n'); return 0; }
  if(kw("CLS")){ os->clear(); return 0; }
  if(kw("PSET")){ int v[2]; if(!bargs(v,2)) return -1; scr=os->screen(); bplot(v[0],v[1]); return 0; }
  if(kw("LINE")){ int v[4]; if(!bargs(v,4)) return -1; scr=os->screen(); bline_(v[0],v[1],v[2],v[3]); return 0; }
  if(kw("CIRCLE")){ int v[3]; if(!bargs(v,3)) return -1; scr=os->screen(); bcircle(v[0],v[1],v[2]); return 0; }
  if(kw("SOUND")){ int v[2]; if(!bargs(v,2)) return -1; if(os->version>=3) os->sound(v[0],v[1]); return 0; }
  if(kw("BEEP")){ os->beep(); return 0; }
  if(kw("END")||kw("STOP")) return 2;
  if(kw("GOTO")){ int n=bexpr(); if(berr)return -1; brun=1; return bgoto(n); }
  if(kw("GOSUB")){ int n=bexpr(); if(berr)return -1; if(!brun||gsp>=16){berr=4;return -1;} gstk[gsp].line=bpc; gstk[gsp++].pos=bp; return bgoto(n); }
  if(kw("RETURN")){ if(!gsp){berr=5;return -1;} gsp--; bpc=gstk[gsp].line; resume=gstk[gsp].pos; return 1; }
  if(kw("IF")){ int c=bexpr(); if(berr)return -1; if(!kw("THEN")){berr=1;return -1;} bsp();
    if((*bp>='0'&&*bp<='9')){ int n=bexpr(); if(!c)return 3; brun=1; return bgoto(n); }
    return c?bstmt():3; }
  if(kw("FOR")){ int v=bvar(); if(v<0)return -1; bsp(); if(*bp!='='){berr=1;return -1;} bp++;
    vars[v]=bexpr(); if(!kw("TO")){berr=1;return -1;} int lim=bexpr(), st=SC; if(kw("STEP")) st=bexpr();
    if(berr)return -1; if(!brun||fsp>=8){berr=4;return -1;}
    fstk[fsp].v=v; fstk[fsp].lim=lim; fstk[fsp].step=st; fstk[fsp].line=bpc; fstk[fsp].pos=bp; fsp++; return 0; }
  if(kw("NEXT")){ bsp(); if(*bp>='A'&&*bp<='Z') bp++;
    if(!fsp){berr=6;return -1;} struct ffr*f=&fstk[fsp-1]; vars[f->v]+=f->step;
    if(f->step>=0?vars[f->v]<=f->lim:vars[f->v]>=f->lim){ bpc=f->line; resume=f->pos; return 1; } fsp--; return 0; }
  if(kw("INPUT")){ bsp(); if(*bp=='"'){ bp++; while(*bp&&*bp!='"')kputc(*bp++); if(*bp)bp++; bsp(); if(*bp==';'||*bp==',')bp++; }
    int v=bvar(); if(v<0)return -1; char b[32]; kputs("? "); os->getline(b,32);
    const char*sv=bp; bp=b; bsp(); int neg=0; if(*bp=='-'){neg=1;bp++;} int x=bnum();
    vars[v]=neg?-x:x; bp=sv; return 0; }
  kw("LET"); bsp();
  if(*bp>='A'&&*bp<='Z'){ int v=*bp++-'A'; bsp(); if(*bp=='='){ bp++; int x=bexpr(); if(berr)return -1; vars[v]=x; return 0; } }
  berr=1; return -1;
}
/* the statements of a line, between colons */
static int bline_run(void){ for(;;){ int r=bstmt(); if(r==3) return 0; if(r) return r; bsp();
    if(*bp==':'){ bp++; continue; } if(*bp){ berr=1; return -1; } return 0; } }
static const char *berrs[7]={"SYNTAX ERROR","SYNTAX ERROR","DIVISION BY ZERO","UNDEFINED LINE","ILLEGAL DIRECT","RETURN WITHOUT GOSUB","NEXT WITHOUT FOR"};
static void berror(void){ kputc('?'); kputs(berrs[berr>0&&berr<7?berr:0]); if(brun&&bpc>=0&&bpc<nprog){kputs(" IN ");kputi(prog[bpc].num);} kputc('\n'); }
/* run from line index `from`, keeping the variables if `keep` */
static void brun_from(int from,int keep){
  int i; if(!keep) for(i=0;i<26;i++) vars[i]=0; gsp=fsp=0; bpc=from; brun=1;
  while(bpc>=0&&bpc<nprog){ bp=resume?resume:prog[bpc].t; resume=0; berr=0; int r=bline_run();
    if(r<0){ if(!berr)berr=1; berror(); break; }
    if(r==2) break; if(r==0) bpc++;
    if(os->brk()){ kputs("\nBREAK\n"); break; } }
  brun=0; resume=0; }
static void brun_prog(void){ brun_from(0,0); }
static void bstore(int num,const char*t){ int i=findline(num); while(*t==' ')t++;
  if(!*t){ if(i>=0){ for(;i<nprog-1;i++)prog[i]=prog[i+1]; nprog--; } return; }
  if(i<0){ if(nprog>=NPL){kputs("?OUT OF MEMORY\n");return;} i=nprog; while(i>0&&prog[i-1].num>num){prog[i]=prog[i-1];i--;} nprog++; prog[i].num=num; }
  scpy(prog[i].t,t,78); }
static void bupper(char*s){ int q=0; for(;*s;s++){ if(*s=='"')q=!q; else if(!q&&*s>='a'&&*s<='z')*s-=32; } }
static int bline(char*s){ while(*s==' ')s++; if(*s<'0'||*s>'9')return 0; int n=0; while(*s>='0'&&*s<='9')n=n*10+(*s++-'0'); bstore(n,s); return 1; }
static void blist(void){ int i; for(i=0;i<nprog;i++){ kputi(prog[i].num); kputc(' '); kputs(prog[i].t); kputc('\n'); } }
/* files are read and written in pieces, so the program can be large */
static char fbuf[256];
static int bload(const char*path){
  char ln[84]; int j=0,k,n; long off=0;
  n=os->fread_at(path,0,fbuf,sizeof fbuf); if(n<0){ kputs("?FILE NOT FOUND\n"); return 0; }
  nprog=0;
  while(n>0){
    for(k=0;k<n;k++){ char c=fbuf[k]; if(c=='\n'){ ln[j]=0; bupper(ln); bline(ln); j=0; } else if(j<83&&c!='\r') ln[j++]=c; }
    off+=n; if(n<(int)sizeof fbuf) break;
    n=os->fread_at(path,off,fbuf,sizeof fbuf);
  }
  if(j){ ln[j]=0; bupper(ln); bline(ln); }
  return 1; }
static int fput(const char*path,const char*s,int*k){   /* buffer s, flush when full */
  while(*s){ fbuf[(*k)++]=*s++; if(*k==sizeof fbuf){ if(os->fappend(path,fbuf,*k)<0) return 0; *k=0; } } return 1; }
static void bsave(const char*path){
  int i,k=0,ok; char num[8];
  if(os->fwrite(path,"",0)<0){ kputs("?CANNOT WRITE\n"); return; }
  for(i=0,ok=1;i<nprog&&ok;i++){ int v=prog[i].num,m=0; char t[8]; do{ t[m++]='0'+v%10; v/=10; }while(v);
    int q; for(q=0;q<m;q++) num[q]=t[m-1-q]; num[m++]=' '; num[m]=0;
    ok=fput(path,num,&k)&&fput(path,prog[i].t,&k)&&fput(path,"\n",&k); }
  if(ok&&k&&os->fappend(path,fbuf,k)<0) ok=0;
  kputs(ok?"SAVED\n":"?DISK FULL\n"); }
static void bname(const char*o,char*out){ while(*o==' ')o++; if(*o=='"')o++; int n=0; while(*o&&*o!='"'&&n<47)out[n++]=*o++; out[n]=0; }

int main(const m84_api *api, int argc, char **argv){
  os=api;
  if(os->version<2){ kputs("basic: needs Minux84 0.4 or later\n"); return 1; }
  if(argc>1){ if(bload(argv[1])) brun_prog(); return 0; }
  kputs("Minux84 BASIC 0.3   Cmd-. = break\nNEW LIST RUN SAVE LOAD FILES BYE\n");
  char buf[84], orig[84];
  for(;;){ kputs("] "); os->getline(buf,84); scpy(orig,buf,84); bupper(buf);
    if(bline(buf)) continue;
    bp=buf; berr=0;
    if(kw("BYE")||kw("EXIT")||kw("QUIT")) return 0;
    if(kw("RUN")){ bsp(); if(*bp>='0'&&*bp<='9'){ int i=findline(bnum()/SC); if(i<0){ berr=3; berror(); } else brun_from(i,0); } else brun_prog(); continue; }
    if(kw("LIST")){ blist(); continue; }
    if(kw("NEW")){ nprog=0; continue; }
    if(kw("SAVE")){ char n[48]; bname(orig+(bp-buf),n); bsave(n); continue; }
    if(kw("LOAD")){ char n[48]; bname(orig+(bp-buf),n); if(bload(n)) kputs("LOADED\n"); continue; }
    if(kw("FILES")){ os->shell("ls"); continue; }
    /* a line typed directly: it may loop on itself (FOR..NEXT), or GOTO a line */
    bp=buf; bpc=-1; brun=1; gsp=fsp=0; int r;
    for(;;){ r=bline_run(); if(r==1&&bpc<0&&resume){ bp=resume; resume=0; if(os->brk()){ kputs("\nBREAK\n"); r=0; break; } continue; } break; }
    brun=0;
    if(r<0){ if(!berr)berr=1; berror(); }
    else if(r==1&&bpc>=0) brun_from(bpc,1);      /* GOTO typed directly: run from there */
  }
}
