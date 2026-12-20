#pragma once
#include "files.h"
#include <commctrl.h>
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")

namespace ui {
constexpr COLORREF hex(unsigned rgb) { return RGB(rgb>>16, rgb>>8, rgb); }
struct Colors {
    COLORREF page, card, line, text, muted, accent, onAccent, selection, dim,
        danger, dangerBg, warning, warningBg;
};
inline Colors color{};
inline HWND window, list, hot;
inline HBRUSH backdrop, surface;
inline HFONT title, body, bold;
inline HIMAGELIST spacer;
inline bool highContrast=false, queue=false;
inline int checkState=0;
inline HICON mark=nullptr;
inline int px(int n) { return MulDiv(n, GetDpiForWindow(window), 96); }
inline RECT box(int id) {
    RECT rect{};
    GetWindowRect(GetDlgItem(window,id), &rect);
    MapWindowPoints(HWND_DESKTOP, window, (POINT*)&rect, 2);
    return rect;
}
inline void rounded(HDC dc, RECT r, COLORREF bg, COLORREF edge, int radius) {
    auto brush = CreateSolidBrush(bg);
    auto pen = CreatePen(PS_SOLID, 1, edge);
    auto oldBrush = SelectObject(dc, brush);
    auto oldPen = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, px(radius), px(radius));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}
inline void text(HDC dc, RECT r, const wchar_t* s, COLORREF fg, HFONT font, UINT align = DT_LEFT) {
    auto old = SelectObject(dc,font);
    SetTextColor(dc,fg);
    SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,s,-1,&r,DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | (align&DT_PATH_ELLIPSIS?0:DT_END_ELLIPSIS) | align);
    SelectObject(dc,old);
}
inline BOOL readColors() {
    BOOL dark = darkMode();
    HIGHCONTRASTW contrast{sizeof(contrast)};
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    highContrast=(contrast.dwFlags & HCF_HIGHCONTRASTON)!=0;
    if (highContrast) {
        auto base = GetSysColor(COLOR_WINDOW), fg = GetSysColor(COLOR_WINDOWTEXT);
        color = {base, base, fg, fg, fg, GetSysColor(COLOR_HIGHLIGHT), GetSysColor(COLOR_HIGHLIGHTTEXT),
            base, GetSysColor(COLOR_GRAYTEXT), fg, base, fg, base};
        dark = FALSE;
    } else if (dark) {
        color = {hex(0x202024), hex(0x2d2d33), hex(0x414147), hex(0xf2f2f5), hex(0xb7b7c2),
            hex(0x88bdff), hex(0x142133), hex(0x354762), hex(0x96969e),
            hex(0xffaaa6), hex(0x4e3036), hex(0xffcf88), hex(0x473522)};
    } else {
        color = {hex(0xf5f8fb), hex(0xffffff), hex(0xd9e3ea), hex(0x142939), hex(0x506579),
            hex(0x00736e), hex(0xffffff), hex(0xe2f6f3), hex(0x8294a2),
            hex(0xb62f37), hex(0xffeeed), hex(0x994700), hex(0xffefd6)};
    }
    return dark;
}

// Paint the native scrollbar's geometry with the app palette. The transparent
// hit test leaves scrolling, keyboard focus and accessibility with the control.
inline LRESULT CALLBACK barPaint(HWND bar,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
    if (msg==WM_NCHITTEST) return HTTRANSPARENT;
    if (msg==WM_ERASEBKGND) return TRUE;
    if (msg!=WM_PAINT && msg!=WM_PRINTCLIENT) return DefSubclassProc(bar,msg,w,l);
    PAINTSTRUCT ps{};
    HDC dc=msg==WM_PAINT ? BeginPaint(bar,&ps) : (HDC)w;
    RECT r{};
    GetClientRect(bar,&r);
    FillRect(dc,&r,surface);
    SCROLLBARINFO info{sizeof(info)};
    if (GetScrollBarInfo((HWND)ref,OBJID_VSCROLL,&info)) {
        int mid=r.right/2,half=std::max(3,mid*2/5);
        if (info.xyThumbBottom>info.xyThumbTop) {
            RECT thumb{mid-half,info.xyThumbTop,mid+half,info.xyThumbBottom};
            COLORREF fill=GetCapture()==(HWND)ref ? color.accent : color.muted;
            rounded(dc,thumb,fill,fill,8);
        }
        auto pen=CreatePen(PS_SOLID,px(2),color.muted);
        auto old=SelectObject(dc,pen);
        for (int sign:{-1,1}) {
            int y=sign<0 ? info.dxyLineButton/2 : r.bottom-info.dxyLineButton/2;
            MoveToEx(dc,mid-half,y-sign,nullptr);
            LineTo(dc,mid,y+sign*(half-1));
            LineTo(dc,mid+half,y-sign);
        }
        SelectObject(dc,old);
        DeleteObject(pen);
    }
    if (msg==WM_PAINT) EndPaint(bar,&ps);
    return 0;
}
inline LRESULT CALLBACK syncBar(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR ref) {
    auto result=DefSubclassProc(h,msg,w,l);
    HWND bar=(HWND)ref;
    switch (msg) {
    case WM_PAINT: case WM_NCPAINT: case WM_VSCROLL: case WM_MOUSEWHEEL:
    case WM_SIZE: case WM_SHOWWINDOW: case WM_KEYDOWN: case WM_CAPTURECHANGED:
    case WM_THEMECHANGED: case WM_SETTINGCHANGE: {
        if (!IsWindow(bar)) break;
        SCROLLBARINFO info{sizeof(info)};
        if (highContrast || !(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE) ||
            !GetScrollBarInfo(h,OBJID_VSCROLL,&info) ||
            (info.rgstate[0]&(STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN))) {
            if (GetWindowLongPtrW(bar,GWL_STYLE)&WS_VISIBLE) ShowWindow(bar,SW_HIDE);
            break;
        }
        RECT bounds=info.rcScrollBar,old{};
        GetWindowRect(bar,&old);
        if (!EqualRect(&bounds,&old) || !(GetWindowLongPtrW(bar,GWL_STYLE)&WS_VISIBLE)) {
            MapWindowPoints(HWND_DESKTOP,GetParent(h),(POINT*)&bounds,2);
            SetWindowPos(bar,HWND_TOP,bounds.left,bounds.top,bounds.right-bounds.left,
                bounds.bottom-bounds.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        }
        InvalidateRect(bar,nullptr,FALSE);
        if (msg==WM_VSCROLL) UpdateWindow(bar);
        break;
    }
    }
    return result;
}
inline void themeScrollbar(HWND control) {
    HWND bar=CreateWindowExW(0,L"STATIC",nullptr,WS_CHILD|SS_NOTIFY,0,0,0,0,
                             GetParent(control),nullptr,instance,nullptr);
    if (!bar) return;
    if (!SetWindowSubclass(bar,barPaint,1,(DWORD_PTR)control) ||
        !SetWindowSubclass(control,syncBar,1,(DWORD_PTR)bar)) {
        DestroyWindow(bar);
        return;
    }
    SetWindowLongPtrW(control,GWL_STYLE,GetWindowLongPtrW(control,GWL_STYLE)|WS_CLIPSIBLINGS);
}
inline void refresh() {
    BOOL dark = readColors();
    if (backdrop) DeleteObject(backdrop);
    if (surface) DeleteObject(surface);
    backdrop = CreateSolidBrush(color.page);
    surface = CreateSolidBrush(color.card);
    if (FAILED(DwmSetWindowAttribute(window, 20, &dark, sizeof(dark))))
        DwmSetWindowAttribute(window, 19, &dark, sizeof(dark));
    if (mark) DestroyIcon(mark);
    mark=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(GetRValue(color.page)<128?ID_MARK_WHITE:ID_MARK_BLACK),
                          IMAGE_ICON,px(20),px(20),0);
    ListView_SetBkColor(list, color.card);
    ListView_SetTextBkColor(list, color.card);
    ListView_SetTextColor(list, color.text);
    RedrawWindow(window,nullptr,nullptr,RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

inline void paintBackground(HDC dc) {
    RECT bounds;
    GetClientRect(window,&bounds);
    FillRect(dc,&bounds,backdrop);
    if (queue) return;
    auto path=box(ID_PATH);
    InflateRect(&path,px(8),px(6));
    rounded(dc,path,color.card,GetFocus()==GetDlgItem(window,ID_PATH)?color.accent:color.line,8);
}
inline void github() {
    if ((INT_PTR)ShellExecuteW(window,L"open",L"https://github.com/Tommie-P-xl/LockLens",
                                nullptr,nullptr,SW_SHOWNORMAL)<=32)
        MessageBoxW(window,L"https://github.com/Tommie-P-xl/LockLens",L"GitHub",MB_ICONINFORMATION);
}
inline void drawButton(DRAWITEMSTRUCT& item) {
    bool disabled = (item.itemState & ODS_DISABLED) != 0;
    bool primary = !disabled && (item.CtlID == ID_SCAN || item.CtlID == ID_NORMAL ||
        (!queue && item.CtlID == ID_CLOSE));
    bool danger = !disabled && (item.CtlID == ID_FORCE || (queue && item.CtlID == ID_CLOSE));
    bool hover = !disabled && hot == item.hwndItem;
    COLORREF bg = primary ? color.accent : danger ? color.dangerBg : color.card;
    COLORREF fg = disabled ? color.dim : primary ? color.onAccent : danger ? color.danger : color.text;
    auto dc = item.hDC;
    RECT r = item.rcItem;
    FillRect(dc, &r, backdrop);
    if (item.itemState & ODS_SELECTED) InflateRect(&r,-1,-1);
    if (item.CtlID==ID_GITHUB) {
        if (hover) rounded(dc,r,color.selection,color.line,8);
        int size=px(20);
        DrawIconEx(dc,(r.right-size)/2,(r.bottom-size)/2,mark,size,size,0,nullptr,DI_NORMAL);
        if (item.itemState&ODS_FOCUS) DrawFocusRect(dc,&r);
        return;
    }
    rounded(dc,r,bg, hover ? (danger ? color.danger : color.accent) : primary || danger ? bg : color.line,8);
    wchar_t caption[64];
    GetWindowTextW(item.hwndItem,caption,_countof(caption));
    text(dc,r,caption,fg, primary || hover ? bold : body,DT_CENTER);
    if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT) &&
        (GetKeyState(VK_TAB)<0 || !(SendMessageW(item.hwndItem,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS))) {
        InflateRect(&r,-4,-4);
        DrawFocusRect(dc,&r);
    }
}
inline LRESULT CALLBACK hoverButton(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (msg==WM_SETCURSOR && GetDlgCtrlID(h)==ID_GITHUB) {
        SetCursor(LoadCursorW(nullptr,IDC_HAND));
        return TRUE;
    }
    if (msg == WM_MOUSEMOVE && hot != h) {
        hot = h;
        TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,h,0};
        TrackMouseEvent(&tracking);
        InvalidateRect(h,nullptr,FALSE);
    }
    if (msg == WM_MOUSELEAVE && hot == h) { hot = nullptr; InvalidateRect(h,nullptr,FALSE); }
    return DefSubclassProc(h,msg,w,l);
}
inline void drawEmpty(DRAWITEMSTRUCT& item) {
    auto dc = item.hDC;
    auto r = item.rcItem;
    FillRect(dc,&r,surface);
    int x=(r.right+r.left)/2, y=(r.top+r.bottom)/2 - px(14);
    RECT halo{x-px(22),y-px(22),x+px(22),y+px(22)};
    rounded(dc,halo,color.selection,color.selection,44);
    auto pen = CreatePen(PS_SOLID, px(2), color.accent);
    auto old = SelectObject(dc,pen);
    auto brush = SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
    Ellipse(dc,x-px(10),y-px(10),x+px(6),y+px(6));
    MoveToEx(dc,x+px(4),y+px(4),nullptr);
    LineTo(dc,x+px(10),y+px(10));
    SelectObject(dc,brush);
    SelectObject(dc,old);
    DeleteObject(pen);
    wchar_t caption[256];
    GetWindowTextW(item.hwndItem,caption,_countof(caption));
    r.top = y+px(26);
    r.bottom = r.top + px(26);
    text(dc,r,caption,color.muted,body,DT_CENTER);
}

inline const wchar_t* heading(int col) {
    const wchar_t* names[]={tr(L"文件名",L"Name"),tr(L"所在文件夹",L"Folder"),
        tr(L"占用进程",L"Process"),L"PID",tr(L"状态",L"Status")};
    return names[col];
}
inline int widths[5];
// Keep column starts stable. The client rect already excludes a visible
// scrollbar, so the status column can reach the last clickable pixel.
inline void fitStatusColumn() {
    RECT client{};
    GetClientRect(list,&client);
    int width=client.right-widths[0]-widths[1]-widths[2]-widths[3];
    if (width<=0 || width==widths[4]) return;
    widths[4]=width;
    ListView_SetColumnWidth(list,4,width);
    InvalidateRect(GetDlgItem(window,ID_COLUMNS),nullptr,FALSE);
    InvalidateRect(list,nullptr,FALSE);
}
inline void separator(HDC dc,RECT r) {
    r.top=r.bottom-1;
    SetDCBrushColor(dc,color.line);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
inline void check(HDC dc,int mid,int state) {
    int x=px(16), half=px(7);
    RECT box{x-half,mid-half,x+half,mid+half};
    rounded(dc,box,state?color.accent:color.card,state?color.accent:color.dim,6);
    if (!state) return;
    auto pen=CreatePen(PS_SOLID,px(2),color.onAccent);
    auto old=SelectObject(dc,pen);
    MoveToEx(dc,x-px(4),mid,nullptr);
    if (state==1) LineTo(dc,x-px(1),mid+px(3));
    LineTo(dc,x+px(4),mid-(state==1?px(3):0));
    SelectObject(dc,old);
    DeleteObject(pen);
}
inline void header(DRAWITEMSTRUCT& item) {
    auto dc=item.hDC;
    RECT r=item.rcItem;
    FillRect(dc,&r,backdrop);
    separator(dc,r);
    if (item.CtlID==ID_TOGGLE) {
        check(dc,r.bottom/2,checkState);
        if (item.itemState&ODS_FOCUS) { InflateRect(&r,-2,-2); DrawFocusRect(dc,&r); }
        return;
    }
    int x=queue?-px(32):0;
    for(int i=0;i<5;++i) {
        r.left=x+px(i==0 && queue?34:10);
        x+=widths[i];
        r.right=x-px(4);
        text(dc,r,heading(i),color.muted,body);
    }
}
inline bool notify(NMHDR* hdr,const FileLine* line) {
    if (hdr->code==LVN_GETDISPINFOW && line) {
        auto& item=reinterpret_cast<NMLVDISPINFOW*>(hdr)->item;
        if ((item.mask&LVIF_TEXT) && item.iSubItem>=0 && item.iSubItem<5 && item.pszText && item.cchTextMax>0)
            wcsncpy_s(item.pszText,item.cchTextMax,line->cells[item.iSubItem].c_str(),_TRUNCATE);
        return true;
    }
    if (hdr->code==LVN_GETINFOTIPW && line) {
        auto& tip=*reinterpret_cast<NMLVGETINFOTIPW*>(hdr);
        wcsncpy_s(tip.pszText,tip.cchTextMax,line->details().c_str(),_TRUNCATE);
        return true;
    }
    if (hdr->code!=NM_CUSTOMDRAW) return false;
    auto& draw=reinterpret_cast<NMLVCUSTOMDRAW*>(hdr)->nmcd;
    if (draw.dwDrawStage==CDDS_PREPAINT) {
        SetWindowLongPtrW(window,DWLP_MSGRESULT,CDRF_NOTIFYITEMDRAW);
        return true;
    }
    if (draw.dwDrawStage!=CDDS_ITEMPREPAINT || !line) return false;
    RECT r{},client{};
    ListView_GetItemRect(list,static_cast<int>(draw.dwItemSpec),&r,LVIR_BOUNDS);
    GetClientRect(list,&client);
    r.right=client.right;
    auto dc=draw.hdc;
    bool selected=ListView_GetItemState(list,static_cast<int>(draw.dwItemSpec),LVIS_SELECTED)!=0;
    SetDCBrushColor(dc,selected?color.selection:color.card);
    FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    separator(dc,r);
    if (queue && r.bottom>r.top) check(dc,(r.top+r.bottom)/2,line->checked);
    int x=0;
    for(int i=0;i<5;++i) {
        auto cell=r;
        cell.left=x+px(i==0 && queue?34:10);
        x+=widths[i];
        cell.right=x-px(5);
        auto fg=i==4?(line->restricted?color.muted:line->conflict?color.warning:color.accent):
                i==1?color.muted:color.text;
        if (i==2 && (line->owners.size()>1 || (queue && !line->owners.empty() && !line->restricted))) {
            auto more=cell;
            cell.right-=px(20);
            more.left=cell.right;
            text(dc,more,L"▾",color.accent,body,DT_CENTER);
        }
        text(dc,cell,line->cells[i].c_str(),fg,body,i==1?DT_PATH_ELLIPSIS:0);
    }
    if ((draw.uItemState&CDIS_FOCUS) && GetFocus()==list) {
        RECT edge{0,r.top,px(2),r.bottom-1};
        SetDCBrushColor(dc,color.accent);
        FillRect(dc,&edge,(HBRUSH)GetStockObject(DC_BRUSH));
    }
    SetWindowLongPtrW(window,DWLP_MSGRESULT,CDRF_SKIPDEFAULT);
    return true;
}
inline int index(NMHDR* hdr) {
    switch(hdr->code) {
    case LVN_GETDISPINFOW: return reinterpret_cast<NMLVDISPINFOW*>(hdr)->item.iItem;
    case LVN_GETINFOTIPW: return reinterpret_cast<NMLVGETINFOTIPW*>(hdr)->iItem;
    case NM_CUSTOMDRAW: return static_cast<int>(reinterpret_cast<NMCUSTOMDRAW*>(hdr)->dwItemSpec);
    default: return -1;
    }
}
inline void resize() {
    if (!window || !body || IsIconic(window)) return;
    RECT rc{};
    GetClientRect(window,&rc);
    int w=rc.right, h=rc.bottom, m=px(14), gap=px(7), bh=px(29);
    int top=px(queue?77:79), head=px(30), tail=h-px(queue?100:75);
    const bool visible=(GetWindowLongPtrW(list,GWL_STYLE)&WS_VISIBLE)!=0;
    if (visible) SendMessageW(list,WM_SETREDRAW,FALSE,0);
    auto place=[](int id,int x,int y,int width,int height) {
        if (auto child=GetDlgItem(window,id)) MoveWindow(child,x,y,width,height,TRUE);
    };
    place(ID_GITHUB,w-m-bh,px(7),bh,bh);
    if (!queue) {
        place(ID_PATH,m+px(8),px(14),w-2*m-px(286),px(18));
        place(ID_FILE,w-m-px(263),px(8),px(66),bh);
        place(ID_DIR,w-m-px(190),px(8),px(79),bh);
        place(ID_SCAN,w-m-px(104),px(8),px(68),bh);
    }
    place(ID_INFO,m,px(queue?14:52),w-2*m-px(40),px(22));
    if (queue) {
        place(ID_FIND_LABEL,m,px(48),px(106),px(22));
        place(ID_FIND,m+px(108),px(46),w-2*m-px(491),px(23));
        place(ID_CONFLICTS,w-m-px(376),px(43),px(114),bh);
        place(ID_NEXT,w-m-px(255),px(43),px(77),bh);
        place(ID_REFRESH,w-m-px(171),px(43),px(75),bh);
        place(ID_FULL,w-m-px(89),px(43),px(89),bh);
    }
    int indent=queue?px(32):0;
    place(ID_TOGGLE,m,top,indent,head);
    place(ID_COLUMNS,m+indent,top,w-2*m-indent,head);
    place(ID_LIST,m,top+head,w-2*m,tail-top-head);
    place(ID_EMPTY,m,top+head,w-2*m,tail-top-head);
    place(ID_SELECTED,m,tail+px(6),w-2*m,px(19));
    if (queue) {
        place(ID_SELECTED,m,tail+px(6),w-2*m-px(94),px(19));
        place(ID_RESULTS,w-m-px(87),tail+px(2),px(87),px(24));
    }
    int right=w-m;
    auto action=[&](int id,int width) {
        right-=px(width);
        place(id,right,h-px(40),px(width),bh);
        right-=gap;
    };
    action(ID_FORCE,queue?(chinese?158:208):96);
    action(ID_CLOSE,queue?(chinese?100:143):96);
    if (queue) {
        action(ID_NORMAL,chinese?96:109);
        action(ID_ABORT,chinese?84:110);
    }
    place(ID_HINT,m,h-px(queue?67:34),queue?w-2*m:right-m,px(21));
    int available=w-2*m-GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(window));
    widths[4]=px(chinese?102:121);
    widths[3]=px(116);
    int flex=available-widths[3]-widths[4];
    widths[0]=flex*35/100;
    widths[1]=flex*35/100;
    widths[2]=flex-widths[0]-widths[1];
    for (int i=0;i<5;++i) ListView_SetColumnWidth(list,i,widths[i]);
    if (visible) {
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        fitStatusColumn();
        RedrawWindow(list,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME);
    }
    InvalidateRect(GetDlgItem(window,ID_COLUMNS),nullptr,FALSE);
    InvalidateRect(window,nullptr,TRUE);
}
inline void layout() {
    LOGFONTW lf{};
    lf.lfHeight=-px(14);
    lf.lfQuality=CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName,tr(L"Microsoft YaHei UI",L"Segoe UI"));
    auto priorBody=body,priorBold=bold,priorTitle=title;
    body=CreateFontIndirectW(&lf);
    lf.lfWeight=chinese?FW_MEDIUM:FW_SEMIBOLD;
    bold=CreateFontIndirectW(&lf);
    lf.lfHeight=-px(16);
    title=CreateFontIndirectW(&lf);
    for (int id=ID_PATH;id<=ID_FIND_LABEL;++id)
        if (GetDlgItem(window,id)) SendDlgItemMessageW(window,id,WM_SETFONT,(WPARAM)(id==ID_INFO?bold:body),TRUE);
    for (auto font:{priorBody,priorBold,priorTitle}) if(font) DeleteObject(font);
    auto prior=spacer;
    spacer=ImageList_Create(1,px(29),ILC_COLOR32,1,1);
    ListView_SetImageList(list,spacer,LVSIL_SMALL);
    if (prior) ImageList_Destroy(prior);
    resize();
    refresh();
}
inline void init(HWND h,HWND lv,bool review=false) {
    window=h;
    list=lv;
    queue=review;
    themeScrollbar(list);
    ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_INFOTIP);
    for (int i=0;i<5;++i) {
        LVCOLUMNW col{};
        col.mask=LVCF_TEXT;
        col.pszText=const_cast<wchar_t*>(heading(i));
        ListView_InsertColumn(list,i,&col);
    }
    for (int id:{ID_FILE,ID_DIR,ID_SCAN,ID_CLOSE,ID_FORCE,ID_ABORT,ID_GITHUB,ID_NORMAL,ID_CONFLICTS,ID_NEXT,ID_FULL,ID_RESULTS,ID_REFRESH})
        if (auto child=GetDlgItem(h,id)) SetWindowSubclass(child,hoverButton,1,0);
    layout();
}
inline void copyText(const wstring& text) {
    if (text.empty() || !OpenClipboard(window)) return;
    size_t bytes=(text.size()+1)*sizeof(wchar_t);
    HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (block) {
        if (auto data=GlobalLock(block)) {
            memcpy(data,text.c_str(),bytes);
            GlobalUnlock(block);
            if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,block)) block=nullptr;
        }
        if (block) GlobalFree(block);
    }
    CloseClipboard();
}
constexpr int rescan=1,copy=2,firstOwner=10;
inline int menu(const FileLine* line,const vector<bool>* chosen=nullptr,bool editable=true) {
    HMENU popup=CreatePopupMenu();
    if (!popup) return 0;
    if (line) {
        int id=firstOwner;
        for (const auto& o:line->owners) {
            auto index=id-firstOwner;
            bool tick=chosen?(*chosen)[index]:index==line->current;
            wstring name=L"PID "+std::to_wstring(o.pid)+L"   "+o.image;
            if (!o.allowed) name+=tr(L"  (受保护)",L"  (protected)");
            AppendMenuW(popup,MF_STRING|(tick?MF_CHECKED:0)|(!editable || (chosen && !o.allowed)?MF_GRAYED:0),id++,name.c_str());
        }
        if (!line->owners.empty()) AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
        AppendMenuW(popup,MF_STRING,copy,tr(L"复制文件和进程信息\tCtrl+C",L"Copy file and process details\tCtrl+C"));
    }
    AppendMenuW(popup,MF_STRING,rescan,tr(L"刷新\tF5",L"Rescan\tF5"));
    POINT pos{};
    GetCursorPos(&pos);
    RECT bounds{};
    GetWindowRect(list,&bounds);
    if (!PtInRect(&bounds,pos)) {
        int i=ListView_GetNextItem(list,-1,LVNI_FOCUSED);
        RECT r{};
        if (i>=0) ListView_GetItemRect(list,i,&r,LVIR_BOUNDS);
        pos={bounds.left+widths[0]+widths[1],bounds.top+r.bottom};
    }
    int action=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_RIGHTBUTTON,pos.x,pos.y,0,window,nullptr);
    DestroyMenu(popup);
    if (action==copy && line) copyText(line->details());
    return action;
}
inline void minimum(LPARAM l) {
    reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={px(720),px(queue?375:330)};
}
inline void release() {
    for(auto font:{title,body,bold}) if (font) DeleteObject(font);
    if (backdrop) DeleteObject(backdrop);
    if (surface) DeleteObject(surface);
    if (mark) DestroyIcon(mark);
    if (spacer) ImageList_Destroy(spacer);
}
}
