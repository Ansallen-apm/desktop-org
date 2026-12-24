// TEMPORARY: finds out which kind of child window is visible behind the icons.
#include "win.h"
#include "zone_painter.h"
#include "backdrop.h"
#include <cstdio>
static void Pump(int ms){DWORD e=GetTickCount()+ms;do{MSG m;while(PeekMessageW(&m,0,0,0,PM_REMOVE))DispatchMessageW(&m);Sleep(10);}while(GetTickCount()<e);}
static COLORREF Px(int x,int y){HDC d=GetDC(0);COLORREF c=GetPixel(d,x,y);ReleaseDC(0,d);return c;}
static void Tree(HWND h,int depth){
  wchar_t c[64];GetClassNameW(h,c,64);RECT r;GetWindowRect(h,&r);
  std::printf("%*s%ls style %08lx ex %08lx vis %d rect %ld,%ld,%ld,%ld\n",depth*2,"",c,(long)GetWindowLongW(h,GWL_STYLE),(long)GetWindowLongW(h,GWL_EXSTYLE),IsWindowVisible(h),r.left,r.top,r.right,r.bottom);
  if(depth<3)for(HWND k=GetWindow(h,GW_CHILD);k;k=GetWindow(k,GW_HWNDNEXT))Tree(k,depth+1);}
static LRESULT CALLBACK P(HWND h,UINT m,WPARAM w,LPARAM l){
  if(m==WM_PAINT){PAINTSTRUCT p;HDC d=BeginPaint(h,&p);HBRUSH b=CreateSolidBrush(RGB(0,255,0));FillRect(d,&p.rcPaint,b);DeleteObject(b);EndPaint(h,&p);return 0;}
  return DefWindowProcW(h,m,w,l);}
int main(){
  WNDCLASSW wc{};wc.lpfnWndProc=P;wc.hInstance=GetModuleHandleW(0);wc.lpszClassName=L"Probe";RegisterClassW(&wc);
  HWND prog=FindWindowW(L"Progman",0);DWORD_PTR x;SendMessageTimeoutW(prog,0x052C,0xD,1,SMTO_NORMAL,1000,&x);Pump(1000);
  Tree(prog,0);
  for(HWND k=0;(k=FindWindowExW(0,k,L"WorkerW",0))!=0;)Tree(k,0);
  HWND view=FindWindowExW(prog,0,L"SHELLDLL_DefView",0),worker=FindWindowExW(prog,0,L"WorkerW",0);
  if(!view){std::puts("old layout, nothing to probe");return 0;}
  std::printf("base pixel %06lx\n",Px(550,250));
  struct V{const char*n;HWND parent;DWORD ex;int mode;HWND after;int reparent;};
  // mode 0 = UpdateLayeredWindow, 1 = SetLayeredWindowAttributes, 2 = not layered
  V vs[]={{"ULW transparent below view",prog,WS_EX_LAYERED|WS_EX_TRANSPARENT,0,view,0},
          {"ULW below view",prog,WS_EX_LAYERED,0,view,0},{"ULW top",prog,WS_EX_LAYERED,0,HWND_TOP,0},
          {"LWA below view",prog,WS_EX_LAYERED,1,view,0},{"LWA transparent below view",prog,WS_EX_LAYERED|WS_EX_TRANSPARENT,1,view,0},{"LWA top",prog,WS_EX_LAYERED,1,HWND_TOP,0},
          {"plain below view",prog,0,2,view,0},
          {"ULW in worker",worker,WS_EX_LAYERED,0,HWND_TOP,0},{"LWA in worker",worker,WS_EX_LAYERED,1,HWND_TOP,0},{"plain in worker",worker,0,2,HWND_TOP,0},
          {"ULW reparented",prog,WS_EX_LAYERED,0,view,1},{"LWA reparented",prog,WS_EX_LAYERED,1,view,1}};
  for(auto&v:vs){
    if(!v.parent){std::printf("%-28s no parent\n",v.n);continue;}
    HWND h=CreateWindowExW(v.ex|(v.reparent?WS_EX_TOOLWINDOW:0),L"Probe",L"",v.reparent?WS_POPUP:WS_CHILD,500,200,100,100,v.reparent?0:v.parent,0,wc.hInstance,0);
    DWORD e0=GetLastError();
    if(v.reparent){SetWindowLongW(h,GWL_STYLE,WS_CHILD);SetParent(h,v.parent);}
    BOOL ok=TRUE;SetLastError(0);
    if(v.mode==1)ok=SetLayeredWindowAttributes(h,0,128,LWA_ALPHA);
    if(v.mode==0){Zone z;z.rect={0,0,100,100};z.color=RGB(0,255,0);HBITMAP b=RenderZone(z,96);HDC d=CreateCompatibleDC(0);HGDIOBJ o=SelectObject(d,b);POINT s{0,0};SIZE sz{100,100};BLENDFUNCTION bf{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
      ok=UpdateLayeredWindow(h,0,0,&sz,d,&s,0,&bf,ULW_ALPHA);SelectObject(d,o);DeleteDC(d);DeleteObject(b);}
    DWORD e=GetLastError();
    SetWindowPos(h,v.after,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);Pump(800);
    std::printf("%-28s hwnd %d (%lu) set %d (%lu) vis %d pixel %06lx\n",v.n,h!=0,e0,ok,e,IsWindowVisible(h),Px(550,250));
    DestroyWindow(h);Pump(200);
  }
  std::fflush(stdout);
}
