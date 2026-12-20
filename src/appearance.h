#pragma once
#include "app.h"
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
inline bool highContrast=false;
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
    DrawTextW(dc,s,-1,&r,DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS | align);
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
        color = {hex(0x10181f), hex(0x19242e), hex(0x334450), hex(0xf0f6fb), hex(0xb0c1ce),
            hex(0x5ae2cf), hex(0x092d30), hex(0x163f42), hex(0x81939f),
            hex(0xffa9a4), hex(0x40292e), hex(0xfdd28e), hex(0x473522)};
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
    ListView_SetBkColor(list, color.card);
    ListView_SetTextBkColor(list, color.card);
    ListView_SetTextColor(list, color.text);
    RedrawWindow(window,nullptr,nullptr,RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

inline void paintBackground(HDC dc) {
    RECT bounds;
    GetClientRect(window,&bounds);
    FillRect(dc,&bounds,backdrop);
    auto path = box(ID_PATH);
    auto file = box(ID_FILE);
    path.left = box(ID_INFO).left - 1;
    path.right = file.left - px(8);
    path.top = file.top;
    path.bottom = file.bottom-1;
    rounded(dc,path,color.card,GetFocus()==GetDlgItem(window,ID_PATH)?color.accent:color.line,14);
    RECT card = box(ID_COLUMNS);
    card.bottom = box(ID_MATCH).bottom + px(12);
    InflateRect(&card,2,px(5));
    rounded(dc,card,color.card,color.line,20);
    RECT sep = box(ID_LIST);
    sep.top = sep.bottom;
    sep.bottom += 1;
    rounded(dc,sep,color.line,color.line,0);
}
inline void drawButton(DRAWITEMSTRUCT& item) {
    bool disabled = (item.itemState & ODS_DISABLED) != 0;
    bool primary = !disabled && (item.CtlID == ID_SCAN || item.CtlID == ID_CLOSE);
    bool danger = !disabled && item.CtlID == ID_FORCE;
    bool hover = !disabled && hot == item.hwndItem;
    COLORREF bg = primary ? color.accent : danger ? color.dangerBg : color.card;
    COLORREF fg = disabled ? color.dim : primary ? color.onAccent : danger ? color.danger : color.text;
    auto dc = item.hDC;
    RECT r = item.rcItem;
    FillRect(dc, &r, backdrop);
    if (item.itemState & ODS_SELECTED) InflateRect(&r,-1,-1);
    rounded(dc,r,bg, hover ? (danger ? color.danger : color.accent) : primary || danger ? bg : color.line,14);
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
    if (msg == WM_MOUSEMOVE && hot != h) {
        hot = h;
        TRACKMOUSEEVENT tracking{sizeof(tracking),TME_LEAVE,h,0};
        TrackMouseEvent(&tracking);
        InvalidateRect(h,nullptr,FALSE);
    }
    if (msg == WM_MOUSELEAVE && hot == h) { hot = nullptr; InvalidateRect(h,nullptr,FALSE); }
    return DefSubclassProc(h,msg,w,l);
}
inline void drawHeader(DRAWITEMSTRUCT& item) {
    FillRect(item.hDC,&item.rcItem,surface);
    int i=0, x=0;
    for (auto name : {tr(L"进程名称",L"Process"), L"PID", tr(L"项目数",L"Items"), tr(L"文件状态",L"File status")}) {
        auto r = item.rcItem;
        r.left = x + px(16);
        x += ListView_GetColumnWidth(list,i++);
        r.right = x;
        text(item.hDC,r,name,color.muted,bold);
    }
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
inline void drawRow(NMLVCUSTOMDRAW& paint, bool conflict) {
    auto dc = paint.nmcd.hdc;
    int index = static_cast<int>(paint.nmcd.dwItemSpec);
    RECT row{};
    ListView_GetItemRect(list,index,&row,LVIR_BOUNDS);
    RECT client{};
    GetClientRect(list,&client);
    row.right = client.right;
    bool selected = (ListView_GetItemState(list,index,LVIS_SELECTED) != 0);
    FillRect(dc,&row,surface);
    if (selected) {
        auto bg = row;
        InflateRect(&bg,-px(5),-px(1));
        rounded(dc,bg,color.selection,color.selection,12);
        RECT marker{bg.left,bg.top+px(8),bg.left+px(3),bg.bottom-px(8)};
        rounded(dc,marker,color.accent,color.accent,3);
    }
    int x = row.left;
    for (int i=0; i<4; ++i) {
        auto r = row;
        r.left = x + px(16);
        x += ListView_GetColumnWidth(list,i);
        r.right = x - px(4);
        wchar_t value[512]{};
        ListView_GetItemText(list,index,i,value,_countof(value));
        if (i == 3) {
            auto pill = r;
            pill.left -= px(9);
            pill.right = std::min<LONG>(r.right,pill.left+px(chinese ? 80 : 92));
            pill.top += (r.bottom-r.top-px(25))/2;
            pill.bottom = pill.top+px(25);
            auto bg = conflict ? color.warningBg : color.page;
            rounded(dc,pill,bg,bg,24);
            text(dc,pill,value,conflict?color.warning:color.muted,body,DT_CENTER);
        } else {
            text(dc,r,value,color.text,i==0?bold:body);
        }
    }
    if ((paint.nmcd.uItemState & CDIS_FOCUS) && GetFocus()==list) {
        InflateRect(&row,-px(5),-1);
        DrawFocusRect(dc,&row);
    }
}
inline void layout() {
    LOGFONTW lf{};
    lf.lfHeight = -px(14);
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName, tr(L"Microsoft YaHei UI", L"Segoe UI"));
    auto oldBody = body, oldTitle = title, oldBold = bold;
    body = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_SEMIBOLD;
    bold = CreateFontIndirectW(&lf);
    lf.lfHeight = -px(22);
    lf.lfWeight = FW_BOLD;
    title = CreateFontIndirectW(&lf);
    for (int id=ID_TITLE; id<=ID_ABORT; ++id)
        SendDlgItemMessageW(window,id,WM_SETFONT,(WPARAM)(id==ID_TITLE?title:id==ID_INFO?bold:body),TRUE);
    SendDlgItemMessageW(window,ID_USAGE,WM_SETFONT,(WPARAM)body,TRUE);
    for (auto font : {oldTitle,oldBody,oldBold}) if (font) DeleteObject(font);
    RECT rect{};
    GetClientRect(list,&rect);
    int width=rect.right-GetSystemMetricsForDpi(SM_CXVSCROLL,GetDpiForWindow(window))-2;
    int fraction[] = {43,17,16,24};
    for (int i=0; i<4; ++i) ListView_SetColumnWidth(list,i,width*fraction[i]/100);
    auto prior = spacer;
    spacer = ImageList_Create(1,px(43),ILC_COLOR32,1,1);
    ListView_SetImageList(list,spacer,LVSIL_SMALL);
    if (prior) ImageList_Destroy(prior);
    InvalidateRect(window,nullptr,TRUE);
}
inline void init(HWND h, HWND lv) {
    window = h;
    list = lv;
    themeScrollbar(list);
    for (int id : {ID_FILE,ID_DIR,ID_SCAN,ID_CLOSE,ID_FORCE,ID_USAGE})
        SetWindowSubclass(GetDlgItem(h,id),hoverButton,1,0);
    layout();
    refresh();
}
inline void release() {
    for (auto font : {title,body,bold}) if (font) DeleteObject(font);
    if (backdrop) DeleteObject(backdrop);
    if (surface) DeleteObject(surface);
    if (spacer) ImageList_Destroy(spacer);
}
}
