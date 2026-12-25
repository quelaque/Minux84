/* basic.c - Minux84 BASIC, an integer BASIC in the spirit of 1970s home
 * computers. It runs as an app (it used to be built into the kernel):
 *     basic            interactive: NEW LIST RUN SAVE LOAD FILES BYE
 *     basic prog.bas   load and run a program
 * Statements: PRINT (or ?)  INPUT  LET  IF..THEN  GOTO  GOSUB  RETURN
 *             FOR..TO..STEP  NEXT  REM  END  STOP  CLS  BEEP
 * Numbers are integers; variables are A-Z; functions RND(n), ABS(n).
 * Command-period stops a running program.                                 */
#include "minux84.h"

static const m84_api *os;
#define NPL 120                     /* program lines */
struct pline { unsigned short num; char t[58]; };
static struct pline prog[NPL]; static int nprog;
static int vars[26]; static const char *bp; static int berr, bpc, brun;
static int gstk[16], gsp; struct ffr { int v, lim, step, line; }; static struct ffr fstk[8]; static int fsp;

static void kputc(char c){ os->putc(c); }
static void kputs(const char*s){ os->puts(s); }
static void kputi(int n){ os->putn(n); }
static void scpy(char*d,const char*s,int max){ int i=0; while(s[i]&&i<max-1){ d[i]=s[i]; i++; } d[i]=0; }

static void bsp(void){while(*bp==' ')bp++;}
static int kw(const char*k){ bsp(); int i=0; while(k[i]&&bp[i]==k[i])i++; if(k[i])return 0; bp+=i; return 1; }
static int bexpr(void);
static int bclose(int v){ bsp(); if(*bp==')')bp++; else berr=1; return v; }
static int bprim(void){ bsp(); int v=0;
  if(*bp=='('){bp++; return bclose(bexpr());}
  if(*bp=='-'){bp++; return -bprim();}
  if(*bp>='0'&&*bp<='9'){ while(*bp>='0'&&*bp<='9') v=v*10+(*bp++-'0'); return v; }
  if(kw("RND(")){ int n=bclose(bexpr()); return n>0?os->random(n):0; }
  if(kw("ABS(")){ int n=bclose(bexpr()); return n<0?-n:n; }
  if(*bp>='A'&&*bp<='Z') return vars[*bp++-'A'];
  berr=1; return 0; }
static int bmul(void){ int v=bprim(); for(;;){ bsp();
  if(*bp=='*'){bp++; v=v*bprim();}
  else if(*bp=='/'){bp++; int d=bprim(); if(!d){berr=2;return 0;} v=v/d;}
  else return v; } }
static int badd(void){ int v=bmul(); for(;;){ bsp(); if(*bp=='+'){bp++;v+=bmul();} else if(*bp=='-'){bp++;v-=bmul();} else return v; } }
static int bexpr(void){ int a=badd(); bsp();
  if(bp[0]=='<'&&bp[1]=='>'){bp+=2;return a!=badd();}
  if(bp[0]=='<'&&bp[1]=='='){bp+=2;return a<=badd();}
  if(bp[0]=='>'&&bp[1]=='='){bp+=2;return a>=badd();}
  if(*bp=='<'){bp++;return a<badd();}
  if(*bp=='>'){bp++;return a>badd();}
  if(*bp=='='){bp++;return a==badd();}
  return a; }
static int findline(int n){int i;for(i=0;i<nprog;i++)if(prog[i].num==n)return i;return -1;}
static int bgoto(int n){ int i=findline(n); if(i<0){berr=3;return -1;} bpc=i; return 1; }
static int bvar(void){ bsp(); if(*bp<'A'||*bp>'Z'){berr=1;return -1;} return *bp++-'A'; }
static int bstmt(void){
  bsp(); if(!*bp||kw("REM")) return 0;
  if(kw("PRINT")||kw("?")){ int nl=1; for(;;){ bsp(); if(!*bp)break;
      if(*bp=='"'){ bp++; while(*bp&&*bp!='"')kputc(*bp++); if(*bp)bp++; }
      else { int v=bexpr(); if(berr)return -1; kputi(v); }
      nl=1; bsp(); if(*bp==';'){bp++;nl=0;} else if(*bp==','){bp++;kputc(' ');nl=0;} else break; }
    if(nl)kputc('\n'); return *bp?-1:0; }
  if(kw("CLS")){ os->clear(); return 0; }
  if(kw("BEEP")){ os->beep(); return 0; }
  if(kw("END")||kw("STOP")) return 2;
  if(kw("GOTO")){ int n=bexpr(); if(berr)return -1; if(!brun){berr=4;return -1;} return bgoto(n); }
  if(kw("GOSUB")){ int n=bexpr(); if(berr)return -1; if(!brun||gsp>=16){berr=4;return -1;} gstk[gsp++]=bpc+1; return bgoto(n); }
  if(kw("RETURN")){ if(!gsp){berr=5;return -1;} bpc=gstk[--gsp]; return 1; }
  if(kw("IF")){ int c=bexpr(); if(berr)return -1; if(!kw("THEN")){berr=1;return -1;} bsp();
    if(*bp>='0'&&*bp<='9'){ int n=bexpr(); if(!c)return 0; if(!brun){berr=4;return -1;} return bgoto(n); }
    return c?bstmt():0; }
  if(kw("FOR")){ int v=bvar(); if(v<0)return -1; bsp(); if(*bp!='='){berr=1;return -1;} bp++;
    vars[v]=bexpr(); if(!kw("TO")){berr=1;return -1;} int lim=bexpr(), st=1; if(kw("STEP")) st=bexpr();
    if(berr)return -1; if(!brun||fsp>=8){berr=4;return -1;}
    fstk[fsp].v=v; fstk[fsp].lim=lim; fstk[fsp].step=st; fstk[fsp].line=bpc+1; fsp++; return 0; }
  if(kw("NEXT")){ if(!fsp){berr=6;return -1;} struct ffr*f=&fstk[fsp-1]; vars[f->v]+=f->step;
    if(f->step>=0?vars[f->v]<=f->lim:vars[f->v]>=f->lim){ bpc=f->line; return 1; } fsp--; return 0; }
  if(kw("INPUT")){ bsp(); if(*bp=='"'){ bp++; while(*bp&&*bp!='"')kputc(*bp++); if(*bp)bp++; bsp(); if(*bp==';'||*bp==',')bp++; }
    int v=bvar(); if(v<0)return -1; char b[32]; kputs("? "); os->getline(b,32);
    const char*sv=bp; bp=b; bsp(); int neg=0,x=0; if(*bp=='-'){neg=1;bp++;} while(*bp>='0'&&*bp<='9')x=x*10+(*bp++-'0');
    vars[v]=neg?-x:x; bp=sv; return 0; }
  kw("LET"); bsp();
  if(*bp>='A'&&*bp<='Z'){ int v=*bp++-'A'; bsp(); if(*bp=='='){ bp++; int x=bexpr(); if(berr)return -1; vars[v]=x; bsp(); return *bp?-1:0; } }
  berr=1; return -1;
}
static const char *berrs[7]={"SYNTAX ERROR","SYNTAX ERROR","DIVISION BY ZERO","UNDEFINED LINE","ILLEGAL DIRECT","RETURN WITHOUT GOSUB","NEXT WITHOUT FOR"};
static void berror(void){ kputc('?'); kputs(berrs[berr>0&&berr<7?berr:0]); if(brun&&bpc<nprog){kputs(" IN ");kputi(prog[bpc].num);} kputc('\n'); }
static void brun_prog(void){
  int i; for(i=0;i<26;i++) vars[i]=0; gsp=fsp=0; bpc=0; brun=1;
  while(bpc<nprog){ bp=prog[bpc].t; berr=0; int r=bstmt();
    if(r<0){ if(!berr)berr=1; berror(); break; }
    if(r==2) break; if(r==0) bpc++;
    if(os->brk()){ kputs("\nBREAK\n"); break; } }
  brun=0; }
static void bstore(int num,const char*t){ int i=findline(num); while(*t==' ')t++;
  if(!*t){ if(i>=0){ for(;i<nprog-1;i++)prog[i]=prog[i+1]; nprog--; } return; }
  if(i<0){ if(nprog>=NPL){kputs("?OUT OF MEMORY\n");return;} i=nprog; while(i>0&&prog[i-1].num>num){prog[i]=prog[i-1];i--;} nprog++; prog[i].num=num; }
  scpy(prog[i].t,t,58); }
static void bupper(char*s){ int q=0; for(;*s;s++){ if(*s=='"')q=!q; else if(!q&&*s>='a'&&*s<='z')*s-=32; } }
static int bline(char*s){ while(*s==' ')s++; if(*s<'0'||*s>'9')return 0; int n=0; while(*s>='0'&&*s<='9')n=n*10+(*s++-'0'); bstore(n,s); return 1; }
static void blist(void){ int i; for(i=0;i<nprog;i++){ kputi(prog[i].num); kputc(' '); kputs(prog[i].t); kputc('\n'); } }
/* files are read and written in pieces, so the program can be large */
static char fbuf[256];
static int bload(const char*path){
  char ln[64]; int j=0,k,n; long off=0;
  n=os->fread_at(path,0,fbuf,sizeof fbuf); if(n<0){ kputs("?FILE NOT FOUND\n"); return 0; }
  nprog=0;
  while(n>0){
    for(k=0;k<n;k++){ char c=fbuf[k]; if(c=='\n'){ ln[j]=0; bupper(ln); bline(ln); j=0; } else if(j<63&&c!='\r') ln[j++]=c; }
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
  kputs("Minux84 BASIC 0.2   Cmd-. = break\nNEW LIST RUN SAVE LOAD FILES BYE\n");
  char buf[64], orig[64];
  for(;;){ kputs("] "); os->getline(buf,64); scpy(orig,buf,64); bupper(buf);
    if(bline(buf)) continue;
    bp=buf; berr=0;
    if(kw("BYE")||kw("EXIT")||kw("QUIT")) return 0;
    if(kw("RUN")){ brun_prog(); continue; }
    if(kw("LIST")){ blist(); continue; }
    if(kw("NEW")){ nprog=0; continue; }
    if(kw("SAVE")){ char n[48]; bname(orig+(bp-buf),n); bsave(n); continue; }
    if(kw("LOAD")){ char n[48]; bname(orig+(bp-buf),n); if(bload(n)) kputs("LOADED\n"); continue; }
    if(kw("FILES")){ os->shell("ls"); continue; }
    bp=buf; int r=bstmt(); if(r<0){ if(!berr)berr=1; berror(); }
  }
}
