/* mines.c - Mines: clear a field of 16 by 12 squares without stepping on
 * any of the 30 mines. Click a square to open it: the number says how many
 * of its eight neighbours hold a mine. Shift-click (or Option-click) puts a
 * flag on a square you think hides one. The first click is always safe.
 * Game menu: New Game (Command-N), Easy, Medium, Hard, Quit (Command-Q).  */
#include "minux84.h"

static const m84_api *os;
#define NX 16
#define NY 12
#define SZ 18                       /* square, in pixels */
#define GX0 112                     /* the field */
#define GY0 76
#define MINE 9
static unsigned char cell[NY][NX];  /* 0-8 neighbours, MINE */
static unsigned char st[NY][NX];    /* 0 closed, 1 open, 2 flag */
static int mines=30, flags, opened, state, first;   /* state 0 play, 1 lost, 2 won */
static unsigned long t0, secs;

static const char *const titles[]={"Game",0};
static const char *m_game[]={"New Game|N","-","Easy (15 mines)","Medium (30 mines)","Hard (45 mines)","-","Quit|Q",0};
static const char *const *const items[]={m_game};
/* a check mark ("!") on the level being played */
static void levels(void){ m_game[2]=mines==15?"!Easy (15 mines)":"Easy (15 mines)";
  m_game[3]=mines==30?"!Medium (30 mines)":"Medium (30 mines)"; m_game[4]=mines==45?"!Hard (45 mines)":"Hard (45 mines)"; }

static void num(int v,char*o){ char b[8]; int i=0,k=0; if(v<0){ o[k++]='-'; v=-v; } do{ b[i++]='0'+v%10; v/=10; }while(v); while(i) o[k++]=b[--i]; o[k]=0; }
static void put(char*b,int*k,const char*s){ while(*s) b[(*k)++]=*s++; }
static void status(void){ char b[64],t[8]; int k=0;
  if(state==1) put(b,&k,"Boom! Click the face for a new game.");
  else { if(state==2) put(b,&k,"Cleared in "); else { put(b,&k,"Mines left "); num(mines-flags,t); put(b,&k,t); put(b,&k,"      Time "); }
    num(secs,t); put(b,&k,t); if(state==2) put(b,&k," seconds!"); }
  b[k]=0; os->fill(GX0,GY0-22,GX0+NX*SZ+1,GY0-6,M84_WHITE); os->text2(GX0,GY0-20,b,M84_FONT_SMALL,0); }
/* a small face above the field: it starts a new game */
static void face(void){ int x=GX0+NX*SZ/2-10, y=36;
  os->fill(x,y,x+20,y+16,M84_WHITE); os->frame(x,y,x+20,y+16);
  os->text2(x+3,y+2,state==1?"x(":state==2?"B)":":)",M84_FONT_SYSTEM,0); }
static void draw(int r,int c){ int x=GX0+c*SZ, y=GY0+r*SZ; char t[2];
  if(st[r][c]==1){ os->fill(x,y,x+SZ,y+SZ,M84_WHITE); os->frame(x,y,x+SZ+1,y+SZ+1);
    if(cell[r][c]==MINE){ os->fill(x+5,y+5,x+SZ-4,y+SZ-4,M84_BLACK); os->fill(x+8,y+2,x+10,y+SZ-1,M84_BLACK); os->fill(x+2,y+8,x+SZ-1,y+10,M84_BLACK); }
    else if(cell[r][c]){ t[0]='0'+cell[r][c]; t[1]=0; os->text2(x+6,y+3,t,M84_FONT_SYSTEM,0); } }
  else { os->fill(x,y,x+SZ,y+SZ,M84_LTGRAY); os->frame(x,y,x+SZ+1,y+SZ+1); os->fill(x+1,y+1,x+SZ,y+3,M84_WHITE); os->fill(x+1,y+1,x+3,y+SZ,M84_WHITE);
    if(st[r][c]==2){ os->fill(x+7,y+4,x+9,y+15,M84_BLACK); os->fill(x+9,y+4,x+14,y+9,M84_BLACK); os->fill(x+4,y+14,x+13,y+16,M84_BLACK); } } }
static void board(void){ int r,c; for(r=0;r<NY;r++) for(c=0;c<NX;c++) draw(r,c); }
static void screen(void){ levels(); os->fill(0,20,512,342,M84_GRAY); os->menubar(titles,items);
  os->fill(GX0-12,28,GX0+NX*SZ+13,GY0+NY*SZ+13,M84_WHITE); os->frame(GX0-12,28,GX0+NX*SZ+13,GY0+NY*SZ+13);
  os->frame(GX0-1,GY0-1,GX0+NX*SZ+2,GY0+NY*SZ+2); face(); board(); status(); }
static void new_game(void){ int r,c; for(r=0;r<NY;r++) for(c=0;c<NX;c++){ cell[r][c]=0; st[r][c]=0; }
  flags=opened=state=0; first=1; secs=0; screen(); }
/* the mines go down after the first click, away from it */
static void lay(int r0,int c0){ int n=0,r,c,dr,dc;
  while(n<mines){ r=os->random(NY); c=os->random(NX);
    if(cell[r][c]==MINE||(r>=r0-1&&r<=r0+1&&c>=c0-1&&c<=c0+1)) continue; cell[r][c]=MINE; n++; }
  for(r=0;r<NY;r++) for(c=0;c<NX;c++) if(cell[r][c]!=MINE){ n=0;
    for(dr=-1;dr<=1;dr++) for(dc=-1;dc<=1;dc++){ int rr=r+dr, cc=c+dc; if(rr>=0&&rr<NY&&cc>=0&&cc<NX&&cell[rr][cc]==MINE) n++; }
    cell[r][c]=n; } }
/* open a square; an empty one opens its neighbours (with a small stack) */
static void open_at(int r0,int c0){
  static unsigned char sr[NX*NY], sc[NX*NY]; int sp=0;
  sr[sp]=r0; sc[sp]=c0; sp++;
  while(sp){ int r,c,dr,dc; sp--; r=sr[sp]; c=sc[sp];
    if(st[r][c]) continue; st[r][c]=1; opened++; draw(r,c);
    if(cell[r][c]) continue;
    for(dr=-1;dr<=1;dr++) for(dc=-1;dc<=1;dc++){ int rr=r+dr, cc=c+dc;
      if(rr>=0&&rr<NY&&cc>=0&&cc<NX&&!st[rr][cc]&&sp<NX*NY){ sr[sp]=rr; sc[sp]=cc; sp++; } } } }
static void lose(int r0,int c0){ int r,c; state=1;
  for(r=0;r<NY;r++) for(c=0;c<NX;c++) if(cell[r][c]==MINE&&st[r][c]!=2){ st[r][c]=1; draw(r,c); }
  { int x=GX0+c0*SZ, y=GY0+r0*SZ; os->invert(x+1,y+1,x+SZ,y+SZ); }
  face(); status(); os->sound(110,8); os->sound(82,16); }
static void click(int x,int y){
  int c=(x-GX0)/SZ, r=(y-GY0)/SZ, m=os->mods();
  if(x<GX0||y<GY0||c>=NX||r>=NY||state) return;
  if(m&(M84_SHIFT|M84_OPTION)){ if(st[r][c]==1) return; st[r][c]=st[r][c]?0:2; flags+=st[r][c]?1:-1; draw(r,c); status(); os->sound(1320,1); return; }
  if(st[r][c]) return;
  if(first){ lay(r,c); first=0; t0=os->ticks(); }
  if(cell[r][c]==MINE){ lose(r,c); return; }
  open_at(r,c); os->sound(990,1);
  if(opened==NX*NY-mines){ state=2; face(); status(); os->sound(523,6); os->sound(659,6); os->sound(784,12); } }

int main(const m84_api *api,int argc,char**argv){
  int x,y; os=api; (void)argc; (void)argv;
  if(os->version<3){ os->puts("mines: needs Minux84 0.4.2 or later\n"); return 1; }
  new_game();
  for(;;){
    int k=os->pollkey2();
    if(k>=0&&(k&M84_CMD)){ char ch=k&0xFF; if(ch>='a') ch-=32; if(ch=='Q') break; if(ch=='N') new_game(); }
    if(!first&&!state){ unsigned long s=(os->ticks()-t0)/60; if(s!=secs&&s<1000){ secs=s; status(); } }
    if(!os->button()) continue;
    os->mouse(&x,&y);
    if(y<20){ int r=os->menuselect(x,y); screen();
      if(r==0) new_game(); else if(r>=2&&r<=4){ mines=15*(r-1); new_game(); } else if(r==6) break; continue; }
    if(x>=GX0+NX*SZ/2-10&&x<GX0+NX*SZ/2+10&&y>=36&&y<52){ while(os->button()); new_game(); continue; }
    click(x,y); while(os->button());
  }
  os->redraw();
  return 0;
}
