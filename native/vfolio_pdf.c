/*
 * Vfolio (帆页) native PDF bridge.
 *
 * Vela shell -> _cabi -> this module -> PDFium C API (pdfium.dll)
 * + Win32 GDI/GDI+ window, frosted control bar, zoom/scroll/page navigation.
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* ---------- minimal GDI+ flat declarations (C, no C++ headers) ---------- */
typedef void VgpGraphics;
typedef void VgpBrush;
typedef void VgpPen;
typedef void VgpPath;
typedef void VgpLineGradient;
typedef struct { INT X, Y; } VgpPointI;
typedef struct { float X, Y; } VgpPointF;
typedef struct { UINT32 GdiplusVersion; void *DebugEventCallback; BOOL SuppressBackgroundThread; BOOL SuppressExternalCodecs; } VgpStartupInput;
extern int GdiplusStartup(ULONG_PTR *token, const VgpStartupInput *input, void *output);
extern int GdipCreateFromHDC(HDC hdc, VgpGraphics **graphics);
extern int GdipDeleteGraphics(VgpGraphics *graphics);
extern int GdipSetSmoothingMode(VgpGraphics *graphics, int mode);
extern int GdipSetPixelOffsetMode(VgpGraphics *graphics, int mode);
extern int GdipCreateSolidFill(DWORD color, VgpBrush **brush);
extern int GdipDeleteBrush(VgpBrush *brush);
extern int GdipFillRectangleI(VgpGraphics *graphics, VgpBrush *brush, INT x, INT y, INT width, INT height);
extern int GdipFillEllipseI(VgpGraphics *graphics, VgpBrush *brush, INT x, INT y, INT width, INT height);
extern int GdipFillPolygonI(VgpGraphics *graphics, VgpBrush *brush, const VgpPointI *points, INT count, int fillMode);
extern int GdipCreatePath(int fillMode, VgpPath **path);
extern int GdipDeletePath(VgpPath *path);
extern int GdipAddPathArcI(VgpPath *path, INT x, INT y, INT width, INT height, float startAngle, float sweepAngle);
extern int GdipClosePathFigure(VgpPath *path);
extern int GdipFillPath(VgpGraphics *graphics, VgpBrush *brush, VgpPath *path);
extern int GdipDrawPath(VgpGraphics *graphics, VgpPen *pen, VgpPath *path);
extern int GdipCreatePen1(DWORD color, float width, int unit, VgpPen **pen);
extern int GdipDeletePen(VgpPen *pen);
extern int GdipSetClipPath(VgpGraphics *graphics, VgpPath *path, int combineMode);
extern int GdipResetClip(VgpGraphics *graphics);
extern int GdipDrawLine(VgpGraphics *graphics, VgpPen *pen, float x1, float y1, float x2, float y2);
extern int GdipDrawArc(VgpGraphics *graphics, VgpPen *pen, float x, float y, float width, float height, float startAngle, float sweepAngle);
extern int GdipCreateLineBrush(VgpPointF *point1, VgpPointF *point2, DWORD color1, DWORD color2, int wrapMode, VgpLineGradient **lineGradient);

#define VGP_ARGB(a, r, g, b) ((DWORD)(((DWORD)(a) << 24) | ((DWORD)(r) << 16) | ((DWORD)(g) << 8) | (DWORD)(b)))

/* ---------- PDFium dynamic API ---------- */
typedef void *FpdfDocument;
typedef void *FpdfPage;
typedef void *FpdfBitmap;
static HMODULE pdf_lib = NULL;
static void (*p_InitLibrary)(void) = NULL;
static FpdfDocument (*p_LoadMemDocument)(const void *, int, const char *) = NULL;
static int (*p_GetLastError)(void) = NULL;
static int (*p_GetPageCount)(FpdfDocument) = NULL;
static FpdfPage (*p_LoadPage)(FpdfDocument, int) = NULL;
static void (*p_ClosePage)(FpdfPage) = NULL;
static void (*p_CloseDocument)(FpdfDocument) = NULL;
static double (*p_GetPageWidth)(FpdfPage) = NULL;
static double (*p_GetPageHeight)(FpdfPage) = NULL;
static FpdfBitmap (*p_Bitmap_CreateEx)(int, int, int, void *, int) = NULL;
static int (*p_Bitmap_FillRect)(FpdfBitmap, int, int, int, int, unsigned long) = NULL;
static void *(*p_Bitmap_GetBuffer)(FpdfBitmap) = NULL;
static int (*p_Bitmap_GetStride)(FpdfBitmap) = NULL;
static void (*p_Bitmap_Destroy)(FpdfBitmap) = NULL;
static void (*p_RenderPageBitmap)(FpdfBitmap, FpdfPage, int, int, int, int, int, int) = NULL;

#define VF_BAR_H 50
#define VF_PAGE_MARGIN 24
#define VF_MIN_ZOOM 25.0
#define VF_MAX_ZOOM 400.0
#define VF_PATH_MAX 4096
#define VF_SIDEBAR_W 236
#define VF_SIDEBAR_GAP 18
#define VF_THUMB_MAX_W 104
#define VF_THUMB_MAX_H 142
#define VF_THUMB_ROW_H 176
#define VF_THUMB_CACHE_LIMIT 160
#define VF_HOME_W 640
#define VF_HOME_H 448
#define VF_VIEW_CLASS L"VfolioViewWindow"
#define VF_HOME_CLASS L"VfolioHomeWindow"

typedef struct {
    FpdfBitmap bitmap;
    int w, h, stride;
    int state;      /* 0 = not rendered, 1 = ready */
    int last_used;
} VfThumb;

typedef struct {
    char path[VF_PATH_MAX];
    char pending_path[VF_PATH_MAX];
    char out_path[VF_PATH_MAX];

    FpdfDocument doc;
    void *doc_mem;
    int page_count;
    int page_index;
    double page_w_pt, page_h_pt;
    FpdfBitmap bitmap;
    int bmp_w, bmp_h, bmp_stride;

    int fit_mode;          /* 0 fit width, 1 fit page, 2 custom */
    double zoom_pct;       /* used for fit_mode 2; 100% = 96 dpi */
    double scale;          /* pixels per PDF point */
    int client_w, client_h;
    int disp_w, disp_h;
    int page_x, page_y;
    int scroll_x, scroll_y;
    int max_scroll_x, max_scroll_y;
    int dirty_layout;
    int need_render;
    int pending_open;

    HWND hwnd;
    int fullscreen;
    RECT saved_rect;
    LONG saved_style;
    volatile LONG cmd_quit;
    volatile LONG cmd_fullscreen;

    HDC back_dc;
    HBITMAP back_bmp;
    HBITMAP back_old;
    int back_w, back_h;
    HDC blur_dc1, blur_dc2;
    HBITMAP blur_bmp1, blur_bmp2;
    HBITMAP blur_old1, blur_old2;
    int blur_w1, blur_h1, blur_w2, blur_h2;
    HFONT ui_font;
    HFONT ui_font_bold;
    float btn_hover[9];
    int hot_btn;
    int mouse_x, mouse_y;
    int dragging, sb_dragging;
    int drag_x, drag_y;
    int click_btn;
    int64_t last_anim_tick;
    int ui_dirty;
    int frames_rendered;

    VfThumb *thumbs;
    int thumbs_count;
    int thumbs_ready;
    int tick_counter;
    int sidebar_open;
    int sidebar_scroll;
    int sidebar_hot_page;
    int sidebar_close_hot;
    int sidebar_dragging;
    int sidebar_drag_y;
    int sidebar_drag_scroll;
} Vfolio;

static Vfolio P;
static int gdiplus_ready = 0;
static ULONG_PTR gdiplus_token = 0;
static int view_class_registered = 0;
static char last_error[1024] = "";

static void vf_error(const char *fmt, ...);
static void vf_redraw(void);
static void vf_compose(HDC dc, int cw, int ch);
static void vf_blit(HDC hdc);
static void vf_recalc_layout(int cw, int ch);
static int vf_render_page(void);
static void vf_goto_page(int idx);
static void vf_zoom_step(double factor);
static void vf_set_fit(int mode);
static void vf_open_doc_from_path(const char *utf8_path);
static void vf_sidebar_reveal(int idx);

static int64_t vf_now_ms(void)
{
    return (int64_t)GetTickCount64();
}

static void vf_logf(const char *fmt, ...)
{
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    wchar_t path[1024];
    GetModuleFileNameW(NULL, path, 1024);
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) wcscpy(slash + 1, L"vfolio.log");
    else wcscpy(path, L"vfolio.log");
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        SetFilePointer(h, 0, NULL, FILE_END);
        DWORD written = 0;
        WriteFile(h, msg, (DWORD)strlen(msg), &written, NULL);
        CloseHandle(h);
    }
}

static void vf_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(last_error, sizeof(last_error), fmt, ap);
    va_end(ap);
    HANDLE eh = GetStdHandle(STD_ERROR_HANDLE);
    if (eh && eh != INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Vfolio: %s\n", last_error);
        fflush(stderr);
    }
    vf_logf("ERROR: %s\n", last_error);
}

static int utf8_to_wide(const char *in, wchar_t *out, size_t outchars)
{
    return MultiByteToWideChar(CP_UTF8, 0, in, -1, out, (int)outchars) > 0;
}

static int ansi_path_to_utf8(const char *in, char *out, size_t outsz)
{
    int wlen = MultiByteToWideChar(CP_ACP, 0, in, -1, NULL, 0);
    if (wlen <= 0)
        return 0;
    wchar_t *w = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!w)
        return 0;
    MultiByteToWideChar(CP_ACP, 0, in, -1, w, wlen);
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)outsz, NULL, NULL);
    free(w);
    return n > 0 ? 1 : 0;
}

static int wide_path_to_utf8(const wchar_t *in, char *out, size_t outsz)
{
    return WideCharToMultiByte(CP_UTF8, 0, in, -1, out, (int)outsz, NULL, NULL) > 0;
}

static HICON vf_load_icon_file(int small)
{
    wchar_t path[1024];
    DWORD n = GetModuleFileNameW(NULL, path, 1024);
    if (n > 0 && n < 1024) {
        wchar_t *slash = wcsrchr(path, L'\\');
        if (slash) {
            wcscpy(slash + 1, L"vfolio.ico");
            int cx = GetSystemMetrics(small ? SM_CXSMICON : SM_CXICON);
            int cy = GetSystemMetrics(small ? SM_CYSMICON : SM_CYICON);
            HICON h = (HICON)LoadImageW(NULL, path, IMAGE_ICON, cx, cy, LR_LOADFROMFILE);
            if (h)
                return h;
        }
    }
    {
        int cx = GetSystemMetrics(small ? SM_CXSMICON : SM_CXICON);
        int cy = GetSystemMetrics(small ? SM_CYSMICON : SM_CYICON);
        HICON h = (HICON)LoadImageW(GetModuleHandleW(NULL), (LPCWSTR)(ULONG_PTR)1,
                                    IMAGE_ICON, cx, cy, 0);
        if (h)
            return h;
    }
    return LoadIconW(NULL, (LPCWSTR)(ULONG_PTR)IDI_APPLICATION);
}

/* ---------- GDI helpers ---------- */
static float vf_absf(float x) { return x < 0.0f ? -x : x; }

static DWORD vf_argb(int a, int r, int g, int b)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return VGP_ARGB(a, r, g, b);
}

static void vf_fill_rgb(HDC dc, int l, int t, int r, int b, COLORREF col)
{
    if (r <= l || b <= t) return;
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    HBRUSH br = CreateSolidBrush(col);
    FillRect(dc, &rc, br);
    DeleteObject(br);
}

static VgpPath *vf_gp_round_path(int x, int y, int w, int h, int r)
{
    if (w <= 0 || h <= 0) return NULL;
    if (r < 1) r = 1;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    VgpPath *p = NULL;
    if (GdipCreatePath(1, &p) != 0 || !p) return NULL;
    int d = r * 2;
    GdipAddPathArcI(p, x, y, d, d, 180.0f, 90.0f);
    GdipAddPathArcI(p, x + w - d, y, d, d, 270.0f, 90.0f);
    GdipAddPathArcI(p, x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    GdipAddPathArcI(p, x, y + h - d, d, d, 90.0f, 90.0f);
    GdipClosePathFigure(p);
    return p;
}

static void vf_gp_fill_round(VgpGraphics *g, int x, int y, int w, int h, int r, DWORD col)
{
    VgpPath *p = vf_gp_round_path(x, y, w, h, r);
    if (!p) return;
    VgpBrush *br = NULL;
    if (GdipCreateSolidFill(col, &br) == 0 && br) {
        GdipFillPath(g, br, p);
        GdipDeleteBrush(br);
    }
    GdipDeletePath(p);
}

static void vf_gp_fill_round_grad(VgpGraphics *g, int x, int y, int w, int h, int r, DWORD c1, DWORD c2)
{
    VgpPath *p = vf_gp_round_path(x, y, w, h, r);
    if (!p) return;
    VgpPointF p1, p2;
    p1.X = (float)x; p1.Y = (float)y;
    p2.X = (float)x; p2.Y = (float)(y + h);
    VgpLineGradient *lg = NULL;
    if (GdipCreateLineBrush(&p1, &p2, c1, c2, 0, &lg) == 0 && lg) {
        GdipFillPath(g, (VgpBrush *)lg, p);
        GdipDeleteBrush((VgpBrush *)lg);
    } else {
        VgpBrush *br = NULL;
        if (GdipCreateSolidFill(c1, &br) == 0 && br) {
            GdipFillPath(g, br, p);
            GdipDeleteBrush(br);
        }
    }
    GdipDeletePath(p);
}

static void vf_gp_stroke_round(VgpGraphics *g, int x, int y, int w, int h, int r, DWORD col, float width)
{
    VgpPath *p = vf_gp_round_path(x, y, w, h, r);
    if (!p) return;
    VgpPen *pen = NULL;
    if (GdipCreatePen1(col, width, 2, &pen) == 0 && pen) {
        GdipDrawPath(g, pen, p);
        GdipDeletePen(pen);
    }
    GdipDeletePath(p);
}

static void vf_gp_line(VgpGraphics *g, float x1, float y1, float x2, float y2, DWORD col, float width)
{
    VgpPen *pen = NULL;
    if (GdipCreatePen1(col, width, 2, &pen) == 0 && pen) {
        GdipDrawLine(g, pen, x1, y1, x2, y2);
        GdipDeletePen(pen);
    }
}

/* ---------- PDFium loader / document ---------- */
static int vf_pdfium_load(void)
{
    if (pdf_lib)
        return 1;
    wchar_t path[1024];
    DWORD n = GetModuleFileNameW(NULL, path, 1024);
    if (n > 0 && n < 1024) {
        wchar_t *slash = wcsrchr(path, L'\\');
        if (slash) {
            wcscpy(slash + 1, L"pdfium.dll");
            pdf_lib = LoadLibraryW(path);
        }
    }
    if (!pdf_lib)
        pdf_lib = LoadLibraryA("pdfium.dll");
    if (!pdf_lib) {
        vf_error("无法加载 pdfium.dll（请确认它与 vfolio.exe 在同一目录）");
        return 0;
    }
#define VF_LOAD_PROC(var, name) \
    var = (void *)GetProcAddress(pdf_lib, name); \
    if (!var) { vf_error("pdfium.dll 缺少导出函数 %s", name); return 0; }
    VF_LOAD_PROC(p_InitLibrary, "FPDF_InitLibrary")
    VF_LOAD_PROC(p_LoadMemDocument, "FPDF_LoadMemDocument")
    VF_LOAD_PROC(p_GetLastError, "FPDF_GetLastError")
    VF_LOAD_PROC(p_GetPageCount, "FPDF_GetPageCount")
    VF_LOAD_PROC(p_LoadPage, "FPDF_LoadPage")
    VF_LOAD_PROC(p_ClosePage, "FPDF_ClosePage")
    VF_LOAD_PROC(p_CloseDocument, "FPDF_CloseDocument")
    VF_LOAD_PROC(p_GetPageWidth, "FPDF_GetPageWidth")
    VF_LOAD_PROC(p_GetPageHeight, "FPDF_GetPageHeight")
    VF_LOAD_PROC(p_Bitmap_CreateEx, "FPDFBitmap_CreateEx")
    VF_LOAD_PROC(p_Bitmap_FillRect, "FPDFBitmap_FillRect")
    VF_LOAD_PROC(p_Bitmap_GetBuffer, "FPDFBitmap_GetBuffer")
    VF_LOAD_PROC(p_Bitmap_GetStride, "FPDFBitmap_GetStride")
    VF_LOAD_PROC(p_Bitmap_Destroy, "FPDFBitmap_Destroy")
    VF_LOAD_PROC(p_RenderPageBitmap, "FPDF_RenderPageBitmap")
#undef VF_LOAD_PROC
    p_InitLibrary();
    return 1;
}

static const char *vf_pdf_err_text(int code)
{
    switch (code) {
    case 2: return "文件不存在或无法打开";
    case 3: return "文件不是有效的 PDF 或已损坏";
    case 4: return "PDF 受密码保护（当前版本暂不支持加密 PDF）";
    case 5: return "不支持的 PDF 安全方案";
    case 6: return "PDF 页面错误";
    default: return "PDFium 无法解析该文件";
    }
}

static void vf_close_bitmap(void)
{
    if (P.bitmap && p_Bitmap_Destroy) {
        p_Bitmap_Destroy(P.bitmap);
    }
    P.bitmap = NULL;
    P.bmp_w = P.bmp_h = P.bmp_stride = 0;
}

static void vf_thumb_free_all(void)
{
    if (P.thumbs) {
        for (int i = 0; i < P.thumbs_count; i++) {
            if (P.thumbs[i].bitmap && p_Bitmap_Destroy)
                p_Bitmap_Destroy(P.thumbs[i].bitmap);
        }
        free(P.thumbs);
    }
    P.thumbs = NULL;
    P.thumbs_count = 0;
    P.thumbs_ready = 0;
    P.sidebar_hot_page = -1;
    P.sidebar_scroll = 0;
    P.sidebar_dragging = 0;
}

static int vf_thumb_alloc(int count)
{
    vf_thumb_free_all();
    if (count <= 0)
        return 0;
    P.thumbs = (VfThumb *)calloc((size_t)count, sizeof(VfThumb));
    if (!P.thumbs) {
        vf_error("内存不足，无法创建页面预览列表");
        return 0;
    }
    P.thumbs_count = count;
    return 1;
}

static void vf_close_doc(void)
{
    vf_close_bitmap();
    vf_thumb_free_all();
    if (P.doc && p_CloseDocument)
        p_CloseDocument(P.doc);
    P.doc = NULL;
    if (P.doc_mem) {
        free(P.doc_mem);
        P.doc_mem = NULL;
    }
    P.page_count = 0;
    P.page_index = 0;
    P.page_w_pt = P.page_h_pt = 0.0;
}

static int vf_load_page_metrics(int idx)
{
    if (!P.doc) return 0;
    if (idx < 0) idx = 0;
    if (idx >= P.page_count) idx = P.page_count - 1;
    FpdfPage page = p_LoadPage(P.doc, idx);
    if (!page) {
        vf_error("无法加载 PDF 第 %d 页（错误码 %d）", idx + 1, p_GetLastError());
        return 0;
    }
    P.page_w_pt = p_GetPageWidth(page);
    P.page_h_pt = p_GetPageHeight(page);
    if (P.page_w_pt <= 0.0 || P.page_h_pt <= 0.0) {
        P.page_w_pt = 595.0;
        P.page_h_pt = 842.0;
    }
    p_ClosePage(page);
    P.page_index = idx;
    return 1;
}

static int vf_open_doc(const char *utf8_path)
{
    if (!p_LoadMemDocument)
        return 0;
    /* Read the file ourselves through Win32 wide APIs, then load from memory:
       this keeps Unicode paths working regardless of the PDFium DLL's path ABI. */
    wchar_t wpath[1024];
    if (!utf8_to_wide(utf8_path, wpath, 1024)) {
        vf_error("无效的文件路径");
        return 0;
    }
    HANDLE hf = CreateFileW(wpath, GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) {
        vf_error("文件不存在或无法打开（错误码 2）");
        return 0;
    }
    LARGE_INTEGER fsize;
    if (!GetFileSizeEx(hf, &fsize) || fsize.QuadPart <= 0 || fsize.QuadPart > 0x7fffffffLL) {
        CloseHandle(hf);
        vf_error("文件为空或过大（超过 2 GB）");
        return 0;
    }
    void *buf = malloc((size_t)fsize.QuadPart);
    if (!buf) {
        CloseHandle(hf);
        vf_error("内存不足，无法读取 PDF 文件");
        return 0;
    }
    DWORD got = 0;
    BOOL read_ok = ReadFile(hf, buf, (DWORD)fsize.QuadPart, &got, NULL);
    CloseHandle(hf);
    if (!read_ok || got != (DWORD)fsize.QuadPart) {
        free(buf);
        vf_error("无法完整读取 PDF 文件");
        return 0;
    }
    FpdfDocument doc = p_LoadMemDocument(buf, (int)got, NULL);
    if (!doc) {
        int code = p_GetLastError();
        free(buf);
        vf_error("%s（错误码 %d）", vf_pdf_err_text(code), code);
        return 0;
    }
    int count = p_GetPageCount(doc);
    if (count <= 0) {
        vf_error("PDF 没有可显示的页面");
        p_CloseDocument(doc);
        free(buf);
        return 0;
    }
    /* Keep the old document intact if the new file failed to load. */
    vf_close_doc();
    P.doc = doc;
    P.doc_mem = buf;
    P.page_count = count;
    vf_thumb_alloc(count);
    P.sidebar_scroll = 0;
    P.sidebar_hot_page = -1;
    P.fit_mode = 0;
    P.zoom_pct = 0.0;
    P.scroll_x = P.scroll_y = 0;
    P.dirty_layout = 1;
    P.need_render = 1;
    if (!vf_load_page_metrics(0)) {
        vf_close_doc();
        return 0;
    }
    return 1;
}

/* compute page placement for the current fit mode / zoom */
static void vf_recalc_layout(int cw, int ch)
{
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    P.client_w = cw;
    P.client_h = ch;
    int bar_top = ch - 10 - VF_BAR_H;
    int view_h = bar_top - 8;
    if (view_h < 100) view_h = 100;
    int view_left = P.sidebar_open ? (VF_SIDEBAR_W + VF_SIDEBAR_GAP) : 0;
    double avail_w = (double)(cw - view_left) - 2.0 * VF_PAGE_MARGIN;
    double avail_h = (double)view_h - 2.0 * VF_PAGE_MARGIN;
    if (avail_w < 80.0) avail_w = 80.0;
    if (avail_h < 80.0) avail_h = 80.0;
    double s = 1.0;
    if (P.page_w_pt > 0.0 && P.page_h_pt > 0.0) {
        if (P.fit_mode == 0)
            s = avail_w / P.page_w_pt;
        else if (P.fit_mode == 1)
            s = avail_w / P.page_w_pt < avail_h / P.page_h_pt ? avail_w / P.page_w_pt : avail_h / P.page_h_pt;
        else
            s = P.zoom_pct / 75.0;
        if (s < 0.1) s = 0.1;
        if (s > 8.0) s = 8.0;
    }
    P.scale = s;
    P.disp_w = (int)(P.page_w_pt * s + 0.5);
    P.disp_h = (int)(P.page_h_pt * s + 0.5);
    if (P.disp_w < 1) P.disp_w = 1;
    if (P.disp_h < 1) P.disp_h = 1;
    int m = VF_PAGE_MARGIN;
    if (P.disp_h <= view_h - 2 * m) {
        P.page_y = (view_h - P.disp_h) / 2;
        P.max_scroll_y = 0;
        P.scroll_y = 0;
    } else {
        P.max_scroll_y = P.disp_h + 2 * m - view_h;
        if (P.scroll_y < 0) P.scroll_y = 0;
        if (P.scroll_y > P.max_scroll_y) P.scroll_y = P.max_scroll_y;
        P.page_y = m - P.scroll_y;
    }
    if (P.disp_w <= cw - view_left - 2 * m) {
        P.page_x = view_left + (cw - view_left - P.disp_w) / 2;
        P.max_scroll_x = 0;
        P.scroll_x = 0;
    } else {
        P.max_scroll_x = P.disp_w + 2 * m - (cw - view_left);
        if (P.scroll_x < 0) P.scroll_x = 0;
        if (P.scroll_x > P.max_scroll_x) P.scroll_x = P.max_scroll_x;
        P.page_x = view_left + m - P.scroll_x;
    }
}

static int vf_render_page(void)
{
    if (!P.doc || P.page_count <= 0)
        return 0;
    if (P.page_index < 0) P.page_index = 0;
    if (P.page_index >= P.page_count) P.page_index = P.page_count - 1;
    FpdfPage page = p_LoadPage(P.doc, P.page_index);
    if (!page) {
        vf_error("无法渲染 PDF 第 %d 页（错误码 %d）", P.page_index + 1, p_GetLastError());
        return 0;
    }
    double pw = p_GetPageWidth(page);
    double ph = p_GetPageHeight(page);
    if (pw <= 0.0 || ph <= 0.0) { pw = 595.0; ph = 842.0; }
    P.page_w_pt = pw;
    P.page_h_pt = ph;
    double rs = P.scale * 2.0;
    if (rs <= 0.0) rs = 1.0;
    double rw = pw * rs, rh = ph * rs;
    const double max_dim = 3600.0;
    const double max_area = 10.0e6;
    if (rw > max_dim) { double k = max_dim / rw; rw *= k; rh *= k; }
    if (rh > max_dim) { double k = max_dim / rh; rw *= k; rh *= k; }
    if (rw * rh > max_area) {
        double k = sqrt(max_area / (rw * rh));
        rw *= k; rh *= k;
    }
    int bw = (int)(rw + 0.5);
    int bh = (int)(rh + 0.5);
    if (bw < 1) bw = 1;
    if (bh < 1) bh = 1;
    vf_close_bitmap();
    FpdfBitmap bmp = p_Bitmap_CreateEx(bw, bh, 3 /* FPDFBitmap_BGRx */, NULL, 0);
    if (!bmp) {
        vf_error("PDFium 无法创建页面位图");
        p_ClosePage(page);
        return 0;
    }
    p_Bitmap_FillRect(bmp, 0, 0, bw, bh, 0xFFFFFFFFu);
    p_RenderPageBitmap(bmp, page, 0, 0, bw, bh, 0, 0x01 /* FPDF_ANNOT */);
    P.bitmap = bmp;
    P.bmp_w = bw;
    P.bmp_h = bh;
    P.bmp_stride = p_Bitmap_GetStride(bmp);
    p_ClosePage(page);
    P.frames_rendered++;
    return 1;
}

static void vf_goto_page(int idx)
{
    if (!P.doc || P.page_count <= 0)
        return;
    if (idx < 0) idx = 0;
    if (idx >= P.page_count) idx = P.page_count - 1;
    if (idx == P.page_index)
        return;
    if (!vf_load_page_metrics(idx))
        return;
    P.scroll_x = P.scroll_y = 0;
    vf_sidebar_reveal(idx);
    P.dirty_layout = 1;
    P.need_render = 1;
    P.ui_dirty = 1;
}

static void vf_zoom_step(double factor)
{
    double cur = P.scale * 75.0;
    if (cur < VF_MIN_ZOOM) cur = VF_MIN_ZOOM;
    double nz = cur * factor;
    if (P.fit_mode != 2) {
        /* zoom from the current fit-derived percentage */
        nz = (P.scale * 75.0) * factor;
    }
    if (nz < VF_MIN_ZOOM) nz = VF_MIN_ZOOM;
    if (nz > VF_MAX_ZOOM) nz = VF_MAX_ZOOM;
    P.fit_mode = 2;
    P.zoom_pct = nz;
    P.dirty_layout = 1;
    P.need_render = 1;
    P.ui_dirty = 1;
}

static void vf_set_fit(int mode)
{
    P.fit_mode = mode;
    P.dirty_layout = 1;
    P.need_render = 1;
    P.ui_dirty = 1;
}

static void vf_open_doc_from_path(const char *utf8_path)
{
    if (!utf8_path || !utf8_path[0])
        return;
    char old_path[VF_PATH_MAX];
    strncpy(old_path, P.path, sizeof(old_path) - 1);
    old_path[sizeof(old_path) - 1] = 0;
    strncpy(P.path, utf8_path, sizeof(P.path) - 1);
    P.path[sizeof(P.path) - 1] = 0;
    vf_logf("open path=%s\n", P.path);
    if (!vf_open_doc(P.path)) {
        strncpy(P.path, old_path, sizeof(P.path) - 1);
        P.path[sizeof(P.path) - 1] = 0;
        wchar_t wmsg[1200];
        char full[1300];
        snprintf(full, sizeof(full), "无法打开 PDF：\n%s", last_error);
        if (utf8_to_wide(full, wmsg, 1200))
            MessageBoxW(P.hwnd, wmsg, L"Vfolio 帆页", MB_OK | MB_ICONERROR);
        return;
    }
    if (P.hwnd) {
        const char *base = strrchr(P.path, '\\');
        const char *base2 = strrchr(P.path, '/');
        if (base2 > base) base = base2;
        base = base ? base + 1 : P.path;
        char title[1024];
        snprintf(title, sizeof(title), "Vfolio 帆页 - %s", base);
        wchar_t wtitle[1200];
        if (utf8_to_wide(title, wtitle, 1200))
            SetWindowTextW(P.hwnd, wtitle);
    }
    P.ui_dirty = 1;
}

/* ---------- per-view geometry ---------- */
typedef struct {
    RECT bar;
    RECT side, prev, next, page_label, zoom_out, zoom_label, zoom_in, fitw, fitp, open, full;
} VfLayout;

static void vf_ui_layout(int cw, int ch, VfLayout *L)
{
    memset(L, 0, sizeof(*L));
    int m = (cw < 320) ? 4 : 12;
    RECT bar;
    bar.left = m; bar.right = cw - m; bar.bottom = ch - 10; bar.top = bar.bottom - VF_BAR_H;
    L->bar = bar;
    int y = bar.top + 9;
    int h = 32;
    int x = bar.left + 10;
    L->side.left = x; L->side.right = x + 32; L->side.top = y; L->side.bottom = y + h;
    x += 32 + 8;
    L->prev.left = x; L->prev.right = x + 32; L->prev.top = y; L->prev.bottom = y + h;
    x += 32 + 2;
    L->next.left = x; L->next.right = x + 32; L->next.top = y; L->next.bottom = y + h;
    x += 32 + 10;
    L->page_label.left = x; L->page_label.right = x + 80; L->page_label.top = y; L->page_label.bottom = y + h;
    x += 80 + 10;
    L->zoom_out.left = x; L->zoom_out.right = x + 28; L->zoom_out.top = y; L->zoom_out.bottom = y + h;
    x += 28 + 2;
    L->zoom_label.left = x; L->zoom_label.right = x + 50; L->zoom_label.top = y; L->zoom_label.bottom = y + h;
    x += 50 + 2;
    L->zoom_in.left = x; L->zoom_in.right = x + 28; L->zoom_in.top = y; L->zoom_in.bottom = y + h;
    x += 28 + 8;
    L->fitw.left = x; L->fitw.right = x + 46; L->fitw.top = y; L->fitw.bottom = y + h;
    x += 46 + 4;
    L->fitp.left = x; L->fitp.right = x + 46; L->fitp.top = y; L->fitp.bottom = y + h;
    L->full.right = bar.right - 10; L->full.left = L->full.right - 32; L->full.top = y; L->full.bottom = y + h;
    L->open.right = L->full.left - 6; L->open.left = L->open.right - 32; L->open.top = y; L->open.bottom = y + h;
}

static int vf_hit_btn(const VfLayout *L, int x, int y)
{
    POINT pt; pt.x = x; pt.y = y;
    if (PtInRect(&L->side, pt)) return 0;
    if (PtInRect(&L->prev, pt)) return 1;
    if (PtInRect(&L->next, pt)) return 2;
    if (PtInRect(&L->zoom_out, pt)) return 3;
    if (PtInRect(&L->zoom_in, pt)) return 4;
    if (PtInRect(&L->fitw, pt)) return 5;
    if (PtInRect(&L->fitp, pt)) return 6;
    if (PtInRect(&L->open, pt)) return 7;
    if (PtInRect(&L->full, pt)) return 8;
    return -1;
}

static void vf_toggle_fullscreen(void)
{
    if (!P.hwnd)
        return;
    if (!P.fullscreen) {
        GetWindowRect(P.hwnd, &P.saved_rect);
        P.saved_style = GetWindowLongA(P.hwnd, GWL_STYLE);
        HMONITOR mon = MonitorFromWindow(P.hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoA(mon, &mi)) {
            SetWindowLongA(P.hwnd, GWL_STYLE, P.saved_style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(P.hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
            P.fullscreen = 1;
            P.dirty_layout = 1;
            InvalidateRect(P.hwnd, NULL, FALSE);
        }
    } else {
        SetWindowLongA(P.hwnd, GWL_STYLE, P.saved_style);
        SetWindowPos(P.hwnd, NULL, P.saved_rect.left, P.saved_rect.top,
                     P.saved_rect.right - P.saved_rect.left,
                     P.saved_rect.bottom - P.saved_rect.top,
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        P.fullscreen = 0;
        P.dirty_layout = 1;
        InvalidateRect(P.hwnd, NULL, FALSE);
    }
}

static void vf_open_file_dialog(HWND owner)
{
    wchar_t file[2048];
    file[0] = 0;
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"PDF 文档 (*.pdf)\0*.pdf\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = 2048;
    ofn.lpstrTitle = L"打开 PDF";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (GetOpenFileNameW(&ofn)) {
        char utf8[VF_PATH_MAX];
        if (wide_path_to_utf8(file, utf8, sizeof(utf8))) {
            strncpy(P.pending_path, utf8, sizeof(P.pending_path) - 1);
            P.pending_path[sizeof(P.pending_path) - 1] = 0;
            P.pending_open = 1;
        }
    }
}

/* ---------- backbuffer / blur ---------- */
static void vf_release_blur(void)
{
    if (P.blur_dc1) {
        if (P.blur_old1) SelectObject(P.blur_dc1, P.blur_old1);
        DeleteDC(P.blur_dc1);
        P.blur_dc1 = NULL;
    }
    if (P.blur_bmp1) { DeleteObject(P.blur_bmp1); P.blur_bmp1 = NULL; }
    if (P.blur_dc2) {
        if (P.blur_old2) SelectObject(P.blur_dc2, P.blur_old2);
        DeleteDC(P.blur_dc2);
        P.blur_dc2 = NULL;
    }
    if (P.blur_bmp2) { DeleteObject(P.blur_bmp2); P.blur_bmp2 = NULL; }
    P.blur_old1 = P.blur_old2 = NULL;
    P.blur_w1 = P.blur_h1 = P.blur_w2 = P.blur_h2 = 0;
}

static int vf_ensure_blur(int sw, int sh, int dw, int dh)
{
    if (P.blur_dc1 && P.blur_dc2 && P.blur_w1 == sw && P.blur_h1 == sh &&
        P.blur_w2 == dw && P.blur_h2 == dh)
        return 1;
    vf_release_blur();
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0)
        return 0;
    HDC wdc = P.hwnd ? GetDC(P.hwnd) : GetDC(NULL);
    if (!wdc) return 0;
    P.blur_dc1 = CreateCompatibleDC(wdc);
    P.blur_bmp1 = CreateCompatibleBitmap(wdc, sw, sh);
    P.blur_dc2 = CreateCompatibleDC(wdc);
    P.blur_bmp2 = CreateCompatibleBitmap(wdc, dw, dh);
    if (P.hwnd) ReleaseDC(P.hwnd, wdc); else ReleaseDC(NULL, wdc);
    if (!P.blur_dc1 || !P.blur_bmp1 || !P.blur_dc2 || !P.blur_bmp2) {
        vf_release_blur();
        return 0;
    }
    P.blur_old1 = SelectObject(P.blur_dc1, P.blur_bmp1);
    P.blur_old2 = SelectObject(P.blur_dc2, P.blur_bmp2);
    P.blur_w1 = sw; P.blur_h1 = sh; P.blur_w2 = dw; P.blur_h2 = dh;
    return 1;
}

static void vf_release_backbuffer(void)
{
    vf_release_blur();
    if (P.back_dc) {
        if (P.back_old) SelectObject(P.back_dc, P.back_old);
        DeleteDC(P.back_dc);
        P.back_dc = NULL;
    }
    if (P.back_bmp) { DeleteObject(P.back_bmp); P.back_bmp = NULL; }
    P.back_old = NULL;
    P.back_w = P.back_h = 0;
}

static int vf_ensure_backbuffer(int w, int h)
{
    if (w <= 0 || h <= 0) return 0;
    if (P.back_dc && P.back_w == w && P.back_h == h) return 1;
    vf_release_backbuffer();
    HDC wdc = P.hwnd ? GetDC(P.hwnd) : GetDC(NULL);
    if (!wdc) return 0;
    P.back_dc = CreateCompatibleDC(wdc);
    P.back_bmp = CreateCompatibleBitmap(wdc, w, h);
    if (P.hwnd) ReleaseDC(P.hwnd, wdc); else ReleaseDC(NULL, wdc);
    if (!P.back_dc || !P.back_bmp) {
        vf_release_backbuffer();
        return 0;
    }
    P.back_old = SelectObject(P.back_dc, P.back_bmp);
    P.back_w = w; P.back_h = h;
    return 1;
}

/* ---------- drawing ---------- */
static void vf_draw_icon(VgpGraphics *g, int idx, RECT r)
{
    int cx = (r.left + r.right) / 2;
    int cy = (r.top + r.bottom) / 2;
    DWORD fg = vf_argb(240, 236, 242, 250);
    if (idx == 0) { /* sidebar / pages toggle */
        vf_gp_stroke_round(g, cx - 9, cy - 7, 18, 14, 3, fg, 1.8f);
        vf_gp_line(g, (float)(cx - 3), (float)(cy - 6), (float)(cx - 3), (float)(cy + 6), fg, 1.8f);
        vf_gp_fill_round(g, cx + 1, cy - 4, 5, 1, 0, fg);
        vf_gp_fill_round(g, cx + 1, cy - 1, 5, 1, 0, fg);
        vf_gp_fill_round(g, cx + 1, cy + 2, 4, 1, 0, fg);
    } else if (idx == 1) { /* prev chevron */
        vf_gp_line(g, (float)(cx + 4), (float)(cy - 8), (float)(cx - 4), (float)cy, fg, 2.4f);
        vf_gp_line(g, (float)(cx - 4), (float)cy, (float)(cx + 4), (float)(cy + 8), fg, 2.4f);
    } else if (idx == 2) { /* next chevron */
        vf_gp_line(g, (float)(cx - 4), (float)(cy - 8), (float)(cx + 4), (float)cy, fg, 2.4f);
        vf_gp_line(g, (float)(cx + 4), (float)cy, (float)(cx - 4), (float)(cy + 8), fg, 2.4f);
    } else if (idx == 3) { /* zoom out */
        vf_gp_fill_round(g, cx - 8, cy - 1, 16, 2, 1, fg);
    } else if (idx == 4) { /* zoom in */
        vf_gp_fill_round(g, cx - 8, cy - 1, 16, 2, 1, fg);
        vf_gp_fill_round(g, cx - 1, cy - 8, 2, 16, 1, fg);
    } else if (idx == 7) { /* open folder */
        vf_gp_stroke_round(g, cx - 10, cy - 5, 20, 12, 3, fg, 2.0f);
        vf_gp_fill_round(g, cx - 10, cy - 5, 9, 4, 2, fg);
    } else if (idx == 8) { /* fullscreen corners */
        int h = 7;
        vf_gp_fill_round(g, cx - h, cy - h, 7, 2, 1, fg);
        vf_gp_fill_round(g, cx - h, cy - h, 2, 7, 1, fg);
        vf_gp_fill_round(g, cx + h - 7, cy - h, 7, 2, 1, fg);
        vf_gp_fill_round(g, cx + h - 2, cy - h, 2, 7, 1, fg);
        vf_gp_fill_round(g, cx - h, cy + h - 2, 7, 2, 1, fg);
        vf_gp_fill_round(g, cx - h, cy + h - 7, 2, 7, 1, fg);
        vf_gp_fill_round(g, cx + h - 7, cy + h - 2, 7, 2, 1, fg);
        vf_gp_fill_round(g, cx + h - 2, cy + h - 7, 2, 7, 1, fg);
    }
}

/* ---------- page thumbnails sidebar ---------- */
typedef struct {
    RECT panel;
    RECT list;
    RECT close_btn;
} VfSideLayout;

static void vf_sidebar_layout(int cw, int ch, VfSideLayout *S)
{
    (void)cw;
    memset(S, 0, sizeof(*S));
    int bar_top = ch - 10 - VF_BAR_H;
    S->panel.left = 10;
    S->panel.right = 10 + VF_SIDEBAR_W;
    S->panel.top = 10;
    S->panel.bottom = bar_top - 10;
    if (S->panel.bottom < S->panel.top + 150)
        S->panel.bottom = S->panel.top + 150;
    if (S->panel.bottom > ch - 4)
        S->panel.bottom = ch - 4;
    S->list.left = S->panel.left + 10;
    S->list.right = S->panel.right - 10;
    S->list.top = S->panel.top + 54;
    S->list.bottom = S->panel.bottom - 10;
    S->close_btn.right = S->panel.right - 12;
    S->close_btn.left = S->close_btn.right - 24;
    S->close_btn.top = S->panel.top + 12;
    S->close_btn.bottom = S->close_btn.top + 24;
}

static int vf_sidebar_list_height(void)
{
    VfSideLayout S;
    vf_sidebar_layout(P.client_w, P.client_h, &S);
    int h = S.list.bottom - S.list.top;
    return h > 0 ? h : 0;
}

static int vf_sidebar_max_scroll(void)
{
    int h = vf_sidebar_list_height();
    int total = P.page_count * VF_THUMB_ROW_H;
    int m = total - h;
    return m > 0 ? m : 0;
}

static void vf_sidebar_clamp(void)
{
    int m = vf_sidebar_max_scroll();
    if (P.sidebar_scroll < 0) P.sidebar_scroll = 0;
    if (P.sidebar_scroll > m) P.sidebar_scroll = m;
}

static void vf_sidebar_toggle(void)
{
    if (!P.doc) return;
    P.sidebar_open = !P.sidebar_open;
    P.sidebar_hot_page = -1;
    P.sidebar_close_hot = 0;
    P.sidebar_dragging = 0;
    P.dirty_layout = 1;
    P.need_render = 1;
    P.ui_dirty = 1;
}

static void vf_sidebar_reveal(int idx)
{
    if (!P.sidebar_open || P.page_count <= 0) return;
    int list_h = vf_sidebar_list_height();
    if (list_h <= 0) return;
    int y = idx * VF_THUMB_ROW_H;
    if (y < P.sidebar_scroll)
        P.sidebar_scroll = y;
    else if (y + VF_THUMB_ROW_H > P.sidebar_scroll + list_h)
        P.sidebar_scroll = y + VF_THUMB_ROW_H - list_h;
    vf_sidebar_clamp();
}

static void vf_thumb_evict_one(void)
{
    if (!P.thumbs) return;
    int victim = -1;
    int oldest = 0x7fffffff;
    for (int i = 0; i < P.thumbs_count; i++) {
        VfThumb *t = &P.thumbs[i];
        if (t->state == 1 && t->last_used < oldest) {
            oldest = t->last_used;
            victim = i;
        }
    }
    if (victim >= 0) {
        VfThumb *t = &P.thumbs[victim];
        if (t->bitmap && p_Bitmap_Destroy)
            p_Bitmap_Destroy(t->bitmap);
        t->bitmap = NULL;
        t->state = 0;
        t->w = t->h = t->stride = 0;
        if (P.thumbs_ready > 0) P.thumbs_ready--;
    }
}

static int vf_thumb_ensure(int idx)
{
    if (!P.doc || !P.thumbs || idx < 0 || idx >= P.thumbs_count)
        return 0;
    VfThumb *t = &P.thumbs[idx];
    if (t->state == 1) {
        t->last_used = ++P.tick_counter;
        return 1;
    }
    if (t->state != 0)
        return 0;
    if (P.thumbs_ready >= VF_THUMB_CACHE_LIMIT)
        vf_thumb_evict_one();
    FpdfPage page = p_LoadPage(P.doc, idx);
    if (!page) {
        t->state = 2;
        return 0;
    }
    double pw = p_GetPageWidth(page);
    double ph = p_GetPageHeight(page);
    if (pw <= 0.0 || ph <= 0.0) { pw = 595.0; ph = 842.0; }
    double s1 = (double)VF_THUMB_MAX_W / pw;
    double s2 = (double)VF_THUMB_MAX_H / ph;
    double s = s1 < s2 ? s1 : s2;
    int tw = (int)(pw * s + 0.5);
    int th = (int)(ph * s + 0.5);
    if (tw < 8) tw = 8;
    if (th < 8) th = 8;
    FpdfBitmap bmp = p_Bitmap_CreateEx(tw, th, 3, NULL, 0);
    if (!bmp) {
        p_ClosePage(page);
        t->state = 2;
        return 0;
    }
    p_Bitmap_FillRect(bmp, 0, 0, tw, th, 0xFFFFFFFFu);
    p_RenderPageBitmap(bmp, page, 0, 0, tw, th, 0, 0x01);
    p_ClosePage(page);
    t->bitmap = bmp;
    t->w = tw;
    t->h = th;
    t->stride = p_Bitmap_GetStride(bmp);
    t->state = 1;
    t->last_used = ++P.tick_counter;
    P.thumbs_ready++;
    return 1;
}

static void vf_sidebar_prefetch(void)
{
    if (!P.sidebar_open || !P.doc || !P.thumbs || P.page_count <= 0)
        return;
    if (P.client_w <= 0 || P.client_h <= 0)
        return;
    VfSideLayout S;
    vf_sidebar_layout(P.client_w, P.client_h, &S);
    int list_h = S.list.bottom - S.list.top;
    if (list_h <= 0) return;
    vf_sidebar_clamp();
    int first = P.sidebar_scroll / VF_THUMB_ROW_H;
    int last = (P.sidebar_scroll + list_h - 1) / VF_THUMB_ROW_H;
    if (first < 0) first = 0;
    if (last >= P.page_count) last = P.page_count - 1;
    int budget = 3;
    for (int i = first; i <= last && budget > 0; i++) {
        VfThumb *t = &P.thumbs[i];
        if (t->state == 0) {
            vf_thumb_ensure(i);
            P.ui_dirty = 1;
            budget--;
        } else if (t->state == 1) {
            t->last_used = ++P.tick_counter;
        }
    }
    /* Gently prefetch the next few rows so short scrolling feels instant. */
    for (int i = last + 1; i < P.page_count && i <= last + 5 && budget > 0; i++) {
        if (P.thumbs[i].state == 0) {
            vf_thumb_ensure(i);
            P.ui_dirty = 1;
            budget--;
        }
    }
}

static void vf_sidebar_draw(HDC dc, int cw, int ch)
{
    if (!P.sidebar_open || P.page_count <= 0)
        return;
    VfSideLayout S;
    vf_sidebar_layout(cw, ch, &S);
    int panel_w = S.panel.right - S.panel.left;
    int panel_h = S.panel.bottom - S.panel.top;
    int list_h = S.list.bottom - S.list.top;
    if (panel_w <= 0 || panel_h <= 0 || list_h <= 0)
        return;
    vf_sidebar_clamp();

    /* shadow + light frosted glass panel */
    VgpGraphics *g = NULL;
    if (gdiplus_ready && GdipCreateFromHDC(dc, &g) == 0 && g) {
        GdipSetSmoothingMode(g, 4);
        GdipSetPixelOffsetMode(g, 2);
        for (int k = 4; k >= 1; k--) {
            int ex = k * 3;
            vf_gp_fill_round(g, S.panel.left - ex, S.panel.top - ex + 5,
                             panel_w + ex * 2, panel_h + ex * 2, 22 + ex,
                             vf_argb(8, 10, 28, 44));
        }
        vf_gp_fill_round_grad(g, S.panel.left, S.panel.top, panel_w, panel_h, 22,
                              vf_argb(246, 251, 253, 255), vf_argb(236, 239, 247, 252));
        vf_gp_stroke_round(g, S.panel.left, S.panel.top, panel_w, panel_h, 22,
                           vf_argb(210, 255, 255, 255), 1.0f);
        vf_gp_line(g, (float)S.list.left, (float)(S.list.top - 10),
                   (float)S.list.right, (float)(S.list.top - 10),
                   vf_argb(30, 40, 74, 96), 1.0f);
        if (P.sidebar_close_hot)
            vf_gp_fill_round(g, S.close_btn.left, S.close_btn.top, 24, 24, 10,
                             vf_argb(34, 20, 90, 112));
        GdipDeleteGraphics(g);
    }

    int saved = SaveDC(dc);
    IntersectClipRect(dc, S.list.left, S.list.top, S.list.right, S.list.bottom);
    int first = P.sidebar_scroll / VF_THUMB_ROW_H;
    int last = (P.sidebar_scroll + list_h - 1) / VF_THUMB_ROW_H;
    if (first < 0) first = 0;
    if (last >= P.page_count) last = P.page_count - 1;

    /* row backgrounds, placeholders and thumbnail shadows */
    if (gdiplus_ready && GdipCreateFromHDC(dc, &g) == 0 && g) {
        GdipSetSmoothingMode(g, 4);
        GdipSetPixelOffsetMode(g, 2);
        for (int i = first; i <= last; i++) {
            int row_top = S.list.top - P.sidebar_scroll + i * VF_THUMB_ROW_H;
            int item_l = S.panel.left + 8;
            int item_r = S.panel.right - 8;
            int item_t = row_top + 4;
            int item_b = row_top + VF_THUMB_ROW_H - 4;
            if (i == P.page_index) {
                vf_gp_fill_round(g, item_l, item_t, item_r - item_l, item_b - item_t, 12,
                                 vf_argb(48, 28, 140, 162));
                vf_gp_fill_round(g, item_l + 1, item_t + 12, 3, (item_b - item_t) - 24, 1,
                                 vf_argb(235, 20, 134, 156));
            } else if (i == P.sidebar_hot_page) {
                vf_gp_fill_round(g, item_l, item_t, item_r - item_l, item_b - item_t, 12,
                                 vf_argb(28, 70, 104, 132));
            }
            int box_x = S.panel.left + 18;
            int box_y = row_top + 10;
            VfThumb *t = (P.thumbs && i < P.thumbs_count) ? &P.thumbs[i] : NULL;
            if (t && t->state == 1) {
                int tx = box_x + (VF_THUMB_MAX_W - t->w) / 2;
                int ty = box_y + (VF_THUMB_MAX_H - t->h) / 2;
                vf_gp_fill_round(g, tx + 2, ty + 4, t->w, t->h, 5, vf_argb(34, 16, 32, 54));
            } else {
                vf_gp_fill_round(g, box_x, box_y, VF_THUMB_MAX_W, VF_THUMB_MAX_H, 8,
                                 vf_argb(140, 224, 231, 238));
                vf_gp_stroke_round(g, box_x, box_y, VF_THUMB_MAX_W, VF_THUMB_MAX_H, 8,
                                   vf_argb(120, 255, 255, 255), 1.0f);
            }
        }
        GdipDeleteGraphics(g);
    }

    /* thumbnails */
    for (int i = first; i <= last; i++) {
        if (!P.thumbs || i >= P.thumbs_count) continue;
        VfThumb *t = &P.thumbs[i];
        if (t->state != 1 || !t->bitmap) continue;
        int row_top = S.list.top - P.sidebar_scroll + i * VF_THUMB_ROW_H;
        int box_x = S.panel.left + 18;
        int box_y = row_top + 10;
        int tx = box_x + (VF_THUMB_MAX_W - t->w) / 2;
        int ty = box_y + (VF_THUMB_MAX_H - t->h) / 2;
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = t->w;
        bmi.bmiHeader.biHeight = -t->h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        StretchDIBits(dc, tx, ty, t->w, t->h, 0, 0, t->w, t->h,
                      p_Bitmap_GetBuffer(t->bitmap), &bmi, DIB_RGB_COLORS, SRCCOPY);
    }

    /* thumbnail borders and page labels */
    if (gdiplus_ready && GdipCreateFromHDC(dc, &g) == 0 && g) {
        GdipSetSmoothingMode(g, 4);
        for (int i = first; i <= last; i++) {
            if (!P.thumbs || i >= P.thumbs_count) continue;
            VfThumb *t = &P.thumbs[i];
            if (t->state != 1) continue;
            int row_top = S.list.top - P.sidebar_scroll + i * VF_THUMB_ROW_H;
            int tx = S.panel.left + 18 + (VF_THUMB_MAX_W - t->w) / 2;
            int ty = row_top + 10 + (VF_THUMB_MAX_H - t->h) / 2;
            vf_gp_stroke_round(g, tx, ty, t->w, t->h, 4,
                               vf_argb(70, 26, 52, 80), 1.0f);
        }
        GdipDeleteGraphics(g);
    }

    if (!P.ui_font) {
        P.ui_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        P.ui_font_bold = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                     DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    }
    HFONT oldf = P.ui_font ? (HFONT)SelectObject(dc, P.ui_font_bold ? P.ui_font_bold : P.ui_font) : NULL;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(34, 56, 72));
    for (int i = first; i <= last; i++) {
        RECT nr;
        nr.left = S.panel.left + 144;
        nr.right = S.panel.right - 20;
        nr.top = S.list.top - P.sidebar_scroll + i * VF_THUMB_ROW_H + 14;
        nr.bottom = nr.top + 26;
        wchar_t num[32];
        swprintf(num, 32, L"%d", i + 1);
        DrawTextW(dc, num, -1, &nr, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (oldf) SelectObject(dc, oldf);
    RestoreDC(dc, saved);

    /* header text + close glyph + scrollbar */
    oldf = P.ui_font ? (HFONT)SelectObject(dc, P.ui_font_bold ? P.ui_font_bold : P.ui_font) : NULL;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(32, 56, 72));
    RECT hr;
    hr.left = S.panel.left + 16; hr.right = S.close_btn.left - 6;
    hr.top = S.panel.top + 13; hr.bottom = hr.top + 26;
    DrawTextW(dc, L"页面", -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (oldf) SelectObject(dc, oldf);
    wchar_t count_txt[64];
    swprintf(count_txt, 64, L"%d 页", P.page_count);
    oldf = P.ui_font ? (HFONT)SelectObject(dc, P.ui_font) : NULL;
    SetTextColor(dc, RGB(92, 111, 128));
    RECT crt;
    crt.left = S.panel.left + 100; crt.right = S.close_btn.left - 8;
    crt.top = hr.top + 2; crt.bottom = crt.top + 22;
    DrawTextW(dc, count_txt, -1, &crt, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (oldf) SelectObject(dc, oldf);

    int maxs = vf_sidebar_max_scroll();
    if (gdiplus_ready && GdipCreateFromHDC(dc, &g) == 0 && g) {
        GdipSetSmoothingMode(g, 4);
        int cx = (S.close_btn.left + S.close_btn.right) / 2;
        int cy = (S.close_btn.top + S.close_btn.bottom) / 2;
        vf_gp_line(g, (float)(cx - 5), (float)(cy - 5), (float)(cx + 5), (float)(cy + 5),
                   vf_argb(200, 42, 66, 82), 1.8f);
        vf_gp_line(g, (float)(cx + 5), (float)(cy - 5), (float)(cx - 5), (float)(cy + 5),
                   vf_argb(200, 42, 66, 82), 1.8f);
        if (maxs > 0) {
            int track_x = S.panel.right - 10;
            int track_h = list_h;
            int total = P.page_count * VF_THUMB_ROW_H;
            int thumb_h = (int)((double)track_h * (double)list_h / (double)total);
            if (thumb_h < 30) thumb_h = 30;
            if (thumb_h > track_h) thumb_h = track_h;
            int thumb_y = S.list.top + (int)((double)(track_h - thumb_h) * P.sidebar_scroll / maxs);
            vf_gp_fill_round(g, track_x, S.list.top, 4, track_h, 2, vf_argb(26, 60, 90, 110));
            vf_gp_fill_round(g, track_x, thumb_y, 4, thumb_h, 2, vf_argb(110, 63, 110, 132));
        }
        GdipDeleteGraphics(g);
    }
}

static void vf_paint_all(HDC dc, int cw, int ch)
{
    VfLayout L;
    vf_ui_layout(cw, ch, &L);
    /* reading canvas */
    vf_fill_rgb(dc, 0, 0, cw, ch, RGB(233, 237, 244));
    int view_h = L.bar.top - 8;
    if (view_h > P.client_h) view_h = P.client_h;

    if (P.bitmap && P.bmp_w > 0 && P.disp_w > 0 && P.disp_h > 0) {
        /* page drop shadow via GDI+ rounded layers */
        VgpGraphics *g0 = NULL;
        if (gdiplus_ready && GdipCreateFromHDC(dc, &g0) == 0 && g0) {
            GdipSetSmoothingMode(g0, 4);
            VgpPath *sh = vf_gp_round_path(P.page_x + 4, P.page_y + 7, P.disp_w, P.disp_h, 6);
            if (sh) {
                VgpBrush *br = NULL;
                if (GdipCreateSolidFill(vf_argb(26, 0, 0, 0), &br) == 0 && br) {
                    GdipFillPath(g0, br, sh);
                    GdipDeleteBrush(br);
                }
                GdipDeletePath(sh);
            }
            GdipDeleteGraphics(g0);
        }
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = P.bmp_w;
        bmi.bmiHeader.biHeight = -P.bmp_h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void *buf = p_Bitmap_GetBuffer(P.bitmap);
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchDIBits(dc, P.page_x, P.page_y, P.disp_w, P.disp_h,
                      0, 0, P.bmp_w, P.bmp_h, buf, &bmi, DIB_RGB_COLORS, SRCCOPY);
        /* thin page border */
        VgpGraphics *gb = NULL;
        if (gdiplus_ready && GdipCreateFromHDC(dc, &gb) == 0 && gb) {
            vf_gp_stroke_round(gb, P.page_x, P.page_y, P.disp_w, P.disp_h, 4,
                               vf_argb(55, 20, 32, 52), 1.0f);
            GdipDeleteGraphics(gb);
        }
    } else {
        wchar_t wmsg[128] = L"正在加载 PDF...";
        SetTextColor(dc, RGB(70, 84, 108));
        SetBkMode(dc, TRANSPARENT);
        RECT cr = { 0, 0, cw, view_h };
        DrawTextW(dc, wmsg, -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* scrollbar (right edge, only when vertical overflow) */
    if (P.max_scroll_y > 0) {
        int track_x = cw - 14;
        int track_top = 10;
        int track_bot = view_h - 8;
        int track_h = track_bot - track_top;
        if (track_h > 20) {
            int thumb_h = (int)((double)track_h * (double)view_h / ((double)P.disp_h + 2.0 * VF_PAGE_MARGIN));
            if (thumb_h < 28) thumb_h = 28;
            if (thumb_h > track_h) thumb_h = track_h;
            int thumb_y = track_top + (int)((double)(track_h - thumb_h) * P.scroll_y / P.max_scroll_y);
            VgpGraphics *gs = NULL;
            if (gdiplus_ready && GdipCreateFromHDC(dc, &gs) == 0 && gs) {
                GdipSetSmoothingMode(gs, 4);
                vf_gp_fill_round(gs, track_x, track_top, 6, track_h, 3, vf_argb(22, 80, 96, 124));
                vf_gp_fill_round(gs, track_x, thumb_y, 6, thumb_h, 3, vf_argb(120, 120, 142, 176));
                GdipDeleteGraphics(gs);
            }
        }
    }

    vf_sidebar_draw(dc, cw, ch);

    /* frosted bottom bar */
    int bw = L.bar.right - L.bar.left;
    int bh = L.bar.bottom - L.bar.top;
    if (bw > 0 && bh > 0) {
        int sw = bw / 14; if (sw < 4) sw = 4; if (sw > bw) sw = bw;
        int sh = bh / 4; if (sh < 4) sh = 4; if (sh > bh) sh = bh;
        if (vf_ensure_blur(sw, sh, bw, bh)) {
            SetStretchBltMode(P.blur_dc1, HALFTONE);
            SetBrushOrgEx(P.blur_dc1, 0, 0, NULL);
            StretchBlt(P.blur_dc1, 0, 0, sw, sh, dc, L.bar.left, L.bar.top, bw, bh, SRCCOPY);
            SetStretchBltMode(P.blur_dc2, HALFTONE);
            SetBrushOrgEx(P.blur_dc2, 0, 0, NULL);
            StretchBlt(P.blur_dc2, 0, 0, bw, bh, P.blur_dc1, 0, 0, sw, sh, SRCCOPY);
            HRGN rgn = CreateRoundRectRgn(L.bar.left, L.bar.top, L.bar.right + 1, L.bar.bottom + 1, 30, 30);
            int saved = SaveDC(dc);
            SelectClipRgn(dc, rgn);
            BLENDFUNCTION bf;
            bf.BlendOp = AC_SRC_OVER;
            bf.BlendFlags = 0;
            bf.SourceConstantAlpha = 235;
            bf.AlphaFormat = 0;
            AlphaBlend(dc, L.bar.left, L.bar.top, bw, bh, P.blur_dc2, 0, 0, bw, bh, bf);
            RestoreDC(dc, saved);
            DeleteObject(rgn);
        }
        VgpGraphics *g = NULL;
        if (gdiplus_ready && GdipCreateFromHDC(dc, &g) == 0 && g) {
            GdipSetSmoothingMode(g, 4);
            GdipSetPixelOffsetMode(g, 2);
            vf_gp_fill_round_grad(g, L.bar.left, L.bar.top, bw, bh, 15,
                                  vf_argb(200, 34, 38, 52), vf_argb(170, 13, 15, 24));
            vf_gp_stroke_round(g, L.bar.left, L.bar.top, bw, bh, 15,
                               vf_argb(55, 255, 255, 255), 1.0f);
            RECT brs[9];
            brs[0] = L.side; brs[1] = L.prev; brs[2] = L.next; brs[3] = L.zoom_out; brs[4] = L.zoom_in;
            brs[5] = L.fitw; brs[6] = L.fitp; brs[7] = L.open; brs[8] = L.full;
            for (int i = 0; i < 9; i++) {
                float hov = P.btn_hover[i];
                if (hov > 0.01f) {
                    int a1 = (int)(hov * 95.0f), a2 = (int)(hov * 40.0f);
                    vf_gp_fill_round_grad(g, brs[i].left + 1, brs[i].top + 1,
                                          brs[i].right - brs[i].left - 2, brs[i].bottom - brs[i].top - 2,
                                          10, vf_argb(a1, 120, 170, 255), vf_argb(a2, 80, 120, 220));
                }
                if (i == 5 || i == 6) continue; /* text buttons drawn with GDI */
                vf_draw_icon(g, i, brs[i]);
            }
            GdipDeleteGraphics(g);
        }
        if (!P.ui_font)
            P.ui_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                    DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        if (!P.ui_font_bold)
            P.ui_font_bold = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                         DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        HFONT oldf = NULL;
        if (P.ui_font)
            oldf = (HFONT)SelectObject(dc, P.ui_font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(232, 238, 248));
        wchar_t tbuf[64];
        swprintf(tbuf, 64, L"%d / %d", P.page_index + 1, P.page_count > 0 ? P.page_count : 0);
        RECT pr = L.page_label;
        DrawTextW(dc, tbuf, -1, &pr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        swprintf(tbuf, 64, L"%d%%", (int)(P.scale * 75.0 + 0.5));
        RECT zr = L.zoom_label;
        DrawTextW(dc, tbuf, -1, &zr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT fwr = L.fitw;
        DrawTextW(dc, L"适宽", -1, &fwr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT fpr = L.fitp;
        DrawTextW(dc, L"整页", -1, &fpr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        if (oldf)
            SelectObject(dc, oldf);
    }
}

static void vf_compose(HDC dc, int cw, int ch)
{
    vf_paint_all(dc, cw, ch);
}

static void vf_blit(HDC hdc)
{
    if (!P.hwnd) return;
    RECT rc;
    GetClientRect(P.hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    if (!vf_ensure_backbuffer(cw, ch))
        return;
    vf_compose(P.back_dc, cw, ch);
    BitBlt(hdc, 0, 0, cw, ch, P.back_dc, 0, 0, SRCCOPY);
}

static void vf_redraw(void)
{
    if (!P.hwnd) return;
    RECT rc;
    GetClientRect(P.hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    if (!vf_ensure_backbuffer(cw, ch)) return;
    vf_compose(P.back_dc, cw, ch);
    HDC hdc = GetDC(P.hwnd);
    if (hdc) {
        BitBlt(hdc, 0, 0, cw, ch, P.back_dc, 0, 0, SRCCOPY);
        ReleaseDC(P.hwnd, hdc);
    }
    P.ui_dirty = 0;
}

/* ---------- view window ---------- */
static void vf_handle_click(int mx, int my)
{
    if (!P.hwnd) return;
    RECT rc;
    GetClientRect(P.hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    VfLayout L;
    vf_ui_layout(cw, ch, &L);
    POINT pt; pt.x = mx; pt.y = my;
    if (PtInRect(&L.bar, pt)) {
        int btn = vf_hit_btn(&L, mx, my);
        if (btn == 0) vf_sidebar_toggle();
        else if (btn == 1) vf_goto_page(P.page_index - 1);
        else if (btn == 2) vf_goto_page(P.page_index + 1);
        else if (btn == 3) vf_zoom_step(1.0 / 1.1);
        else if (btn == 4) vf_zoom_step(1.1);
        else if (btn == 5) vf_set_fit(0);
        else if (btn == 6) vf_set_fit(1);
        else if (btn == 7) vf_open_file_dialog(P.hwnd);
        else if (btn == 8) InterlockedExchange(&P.cmd_fullscreen, 1);
        return;
    }
    if (P.sidebar_open) {
        VfSideLayout S;
        vf_sidebar_layout(cw, ch, &S);
        if (PtInRect(&S.panel, pt)) {
            if (PtInRect(&S.close_btn, pt)) {
                P.sidebar_open = 0;
                P.sidebar_hot_page = -1;
                P.sidebar_close_hot = 0;
                P.sidebar_dragging = 0;
                P.dirty_layout = 1;
                P.need_render = 1;
                P.ui_dirty = 1;
                return;
            }
            if (PtInRect(&S.list, pt)) {
                vf_sidebar_clamp();
                int maxs = vf_sidebar_max_scroll();
                int track_x = S.panel.right - 10;
                if (maxs > 0 && mx >= track_x - 8 && mx <= track_x + 8) {
                    int list_h = S.list.bottom - S.list.top;
                    double f = list_h > 0 ? (double)(my - S.list.top) / (double)list_h : 0.0;
                    if (f < 0) f = 0;
                    if (f > 1) f = 1;
                    P.sidebar_scroll = (int)(f * maxs + 0.5);
                    P.sidebar_dragging = 1;
                    P.sidebar_drag_y = my;
                    P.sidebar_drag_scroll = P.sidebar_scroll;
                    SetCapture(P.hwnd);
                    P.ui_dirty = 1;
                    return;
                }
                int row = (P.sidebar_scroll + (my - S.list.top)) / VF_THUMB_ROW_H;
                if (row >= 0 && row < P.page_count)
                    vf_goto_page(row);
                P.ui_dirty = 1;
                return;
            }
            return;
        }
    }
    /* scrollbar drag hit */
    if (P.max_scroll_y > 0) {
        RECT sb;
        sb.left = cw - 22; sb.right = cw - 4; sb.top = 4; sb.bottom = L.bar.top - 4;
        if (PtInRect(&sb, pt)) {
            P.sb_dragging = 1;
            int track_top = 10, track_bot = L.bar.top - 16;
            int th = track_bot - track_top;
            if (th < 1) th = 1;
            double f = (double)(my - track_top) / (double)th;
            if (f < 0) f = 0;
            if (f > 1) f = 1;
            P.scroll_y = (int)(f * P.max_scroll_y + 0.5);
            SetCapture(P.hwnd);
            P.dirty_layout = 1;
            P.ui_dirty = 1;
            return;
        }
    }
    P.dragging = 1;
    P.drag_x = mx;
    P.drag_y = my;
    SetCapture(P.hwnd);
}

static LRESULT CALLBACK vf_view_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CLOSE:
    case WM_DESTROY:
        InterlockedExchange(&P.cmd_quit, 1);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) vf_blit(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT cp;
            GetCursorPos(&cp);
            ScreenToClient(hwnd, &cp);
            RECT rc;
            GetClientRect(hwnd, &rc);
            int hand = 0;
            VfLayout L;
            vf_ui_layout(rc.right, rc.bottom, &L);
            if (PtInRect(&L.bar, cp) && vf_hit_btn(&L, cp.x, cp.y) >= 0)
                hand = 1;
            if (P.sidebar_open) {
                VfSideLayout S;
                vf_sidebar_layout(rc.right, rc.bottom, &S);
                if (PtInRect(&S.close_btn, cp) || PtInRect(&S.list, cp))
                    hand = 1;
            }
            SetCursor(LoadCursorW(NULL, (LPCWSTR)(ULONG_PTR)(hand ? IDC_HAND : IDC_ARROW)));
            return 1;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_SIZE:
        P.dirty_layout = 1;
        P.ui_dirty = 1;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lp;
        mmi->ptMinTrackSize.x = 560;
        mmi->ptMinTrackSize.y = 400;
        return 0;
    }
    case WM_LBUTTONDOWN:
        vf_handle_click((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        return 0;
    case WM_MOUSEMOVE: {
        int mx = (int)(short)LOWORD(lp), my = (int)(short)HIWORD(lp);
        if (P.sidebar_dragging) {
            RECT rc; GetClientRect(hwnd, &rc);
            VfSideLayout S; vf_sidebar_layout(rc.right, rc.bottom, &S);
            int list_h = S.list.bottom - S.list.top;
            if (list_h < 1) list_h = 1;
            double f = (double)(my - S.list.top) / (double)list_h;
            if (f < 0) f = 0;
            if (f > 1) f = 1;
            P.sidebar_scroll = (int)(f * vf_sidebar_max_scroll() + 0.5);
            vf_sidebar_clamp();
            P.ui_dirty = 1;
        } else if (P.sb_dragging) {
            RECT rc; GetClientRect(hwnd, &rc);
            VfLayout L; vf_ui_layout(rc.right, rc.bottom, &L);
            int track_top = 10, track_bot = L.bar.top - 16;
            int th = track_bot - track_top; if (th < 1) th = 1;
            double f = (double)(my - track_top) / (double)th;
            if (f < 0) f = 0;
            if (f > 1) f = 1;
            P.scroll_y = (int)(f * P.max_scroll_y + 0.5);
            P.page_y = VF_PAGE_MARGIN - P.scroll_y;
            P.ui_dirty = 1;
        } else if (P.dragging) {
            if (P.max_scroll_x > 0) {
                P.scroll_x -= (mx - P.drag_x);
                if (P.scroll_x < 0) P.scroll_x = 0;
                if (P.scroll_x > P.max_scroll_x) P.scroll_x = P.max_scroll_x;
                P.page_x = VF_PAGE_MARGIN - P.scroll_x;
            }
            if (P.max_scroll_y > 0) {
                P.scroll_y -= (my - P.drag_y);
                if (P.scroll_y < 0) P.scroll_y = 0;
                if (P.scroll_y > P.max_scroll_y) P.scroll_y = P.max_scroll_y;
                P.page_y = VF_PAGE_MARGIN - P.scroll_y;
            }
            P.drag_x = mx; P.drag_y = my;
            P.ui_dirty = 1;
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (P.sb_dragging || P.dragging || P.sidebar_dragging) {
            P.sb_dragging = 0;
            P.dragging = 0;
            P.sidebar_dragging = 0;
            ReleaseCapture();
            P.ui_dirty = 1;
        }
        return 0;
    case WM_CAPTURECHANGED:
        P.sb_dragging = 0;
        P.dragging = 0;
        P.sidebar_dragging = 0;
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = (int)(short)HIWORD(wp);
        if (P.sidebar_open) {
            POINT wpt;
            wpt.x = (short)LOWORD(lp);
            wpt.y = (short)HIWORD(lp);
            ScreenToClient(hwnd, &wpt);
            RECT rc; GetClientRect(hwnd, &rc);
            VfSideLayout S; vf_sidebar_layout(rc.right, rc.bottom, &S);
            if (PtInRect(&S.panel, wpt)) {
                int step = (delta / 120) * 140;
                if (step == 0) step = delta > 0 ? 70 : -70;
                P.sidebar_scroll -= step;
                vf_sidebar_clamp();
                P.ui_dirty = 1;
                return 0;
            }
        }
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (delta > 0) vf_zoom_step(1.1);
            else if (delta < 0) vf_zoom_step(1.0 / 1.1);
        } else {
            int step = (delta / 120) * 96;
            if (step == 0) step = delta > 0 ? 48 : -48;
            if (P.max_scroll_y > 0) {
                int ny = P.scroll_y - step;
                if (ny < 0) {
                    if (step > 0) { vf_goto_page(P.page_index - 1); }
                    else { P.scroll_y = 0; P.page_y = VF_PAGE_MARGIN - P.scroll_y; }
                } else if (ny > P.max_scroll_y) {
                    if (step < 0) { vf_goto_page(P.page_index + 1); }
                    else { P.scroll_y = P.max_scroll_y; P.page_y = VF_PAGE_MARGIN - P.scroll_y; }
                } else {
                    P.scroll_y = ny;
                    P.page_y = VF_PAGE_MARGIN - P.scroll_y;
                }
            } else {
                if (step > 0) vf_goto_page(P.page_index - 1);
                else vf_goto_page(P.page_index + 1);
            }
            P.ui_dirty = 1;
        }
        return 0;
    }
    case WM_KEYDOWN: {
        int vk = (int)(wp & 0xFF);
        int repeat = (lp & (1 << 30)) != 0;
        int ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        int shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        switch (vk) {
        case VK_ESCAPE:
            if (P.sidebar_open) {
                P.sidebar_open = 0;
                P.sidebar_hot_page = -1;
                P.sidebar_close_hot = 0;
                P.sidebar_dragging = 0;
                P.dirty_layout = 1;
                P.need_render = 1;
                P.ui_dirty = 1;
            }
            else if (P.fullscreen) InterlockedExchange(&P.cmd_fullscreen, 1);
            else InterlockedExchange(&P.cmd_quit, 1);
            return 0;
        case 'Q':
            InterlockedExchange(&P.cmd_quit, 1);
            return 0;
        case VK_LEFT:
        case VK_PRIOR:
            if (!repeat) vf_goto_page(P.page_index - 1);
            return 0;
        case VK_RIGHT:
        case VK_NEXT:
            if (!repeat) vf_goto_page(P.page_index + 1);
            return 0;
        case VK_SPACE:
            if (!repeat) {
                if (shift) vf_goto_page(P.page_index - 1);
                else {
                    if (P.max_scroll_y > 0 && P.scroll_y < P.max_scroll_y - 80) {
                        P.scroll_y += 80;
                        if (P.scroll_y > P.max_scroll_y) P.scroll_y = P.max_scroll_y;
                        P.page_y = VF_PAGE_MARGIN - P.scroll_y;
                        P.ui_dirty = 1;
                    } else if (!shift) {
                        vf_goto_page(P.page_index + 1);
                    }
                }
            }
            return 0;
        case VK_HOME:
            if (!repeat) vf_goto_page(0);
            return 0;
        case VK_END:
            if (!repeat) vf_goto_page(P.page_count - 1);
            return 0;
        case VK_UP:
            if (P.max_scroll_y > 0) {
                P.scroll_y -= 64; if (P.scroll_y < 0) P.scroll_y = 0;
                P.page_y = VF_PAGE_MARGIN - P.scroll_y; P.ui_dirty = 1;
            }
            return 0;
        case VK_DOWN:
            if (P.max_scroll_y > 0) {
                P.scroll_y += 64; if (P.scroll_y > P.max_scroll_y) P.scroll_y = P.max_scroll_y;
                P.page_y = VF_PAGE_MARGIN - P.scroll_y; P.ui_dirty = 1;
            }
            return 0;
        case VK_OEM_PLUS:
        case VK_ADD:
            vf_zoom_step(1.1);
            return 0;
        case VK_OEM_MINUS:
        case VK_SUBTRACT:
            vf_zoom_step(1.0 / 1.1);
            return 0;
        case '0':
            vf_set_fit(1);
            return 0;
        case '9':
            vf_set_fit(0);
            return 0;
        case 'B':
            if (!repeat) vf_sidebar_toggle();
            return 0;
        case 'F':
        case VK_F11:
            InterlockedExchange(&P.cmd_fullscreen, 1);
            return 0;
        case 'O':
            if (ctrl) vf_open_file_dialog(hwnd);
            return 0;
        default:
            return 0;
        }
    }
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static int vf_create_view_window(const char *title)
{
    if (!view_class_registered) {
        WNDCLASSEXW wc;
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = vf_view_wndproc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)(ULONG_PTR)IDC_ARROW);
        wc.hIcon = vf_load_icon_file(0);
        wc.hIconSm = vf_load_icon_file(1);
        wc.hbrBackground = NULL;
        wc.lpszClassName = VF_VIEW_CLASS;
        if (!RegisterClassExW(&wc)) {
            vf_error("RegisterClassExW(view) failed (%lu)", GetLastError());
            return 0;
        }
        view_class_registered = 1;
    }
    RECT wa;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = 1060, wh = 800;
    if (ww > wa.right - wa.left - 60) ww = wa.right - wa.left - 60;
    if (wh > wa.bottom - wa.top - 60) wh = wa.bottom - wa.top - 60;
    if (ww < 760) ww = 760;
    if (wh < 560) wh = 560;
    int x = wa.left + (wa.right - wa.left - ww) / 2;
    int y = wa.top + (wa.bottom - wa.top - wh) / 2;
    wchar_t wtitle[1200];
    if (!utf8_to_wide(title, wtitle, 1200))
        wcscpy(wtitle, L"Vfolio 帆页");
    HWND hwnd = CreateWindowExW(0, VF_VIEW_CLASS, wtitle, WS_OVERLAPPEDWINDOW,
                                x, y, ww, wh, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!hwnd) {
        vf_error("CreateWindowExA(view) failed (%lu)", GetLastError());
        return 0;
    }
    P.hwnd = hwnd;
    P.dirty_layout = 1;
    P.ui_dirty = 1;
    P.hot_btn = -1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetFocus(hwnd);
    return 1;
}

/* ---------- home window (custom-drawn rounded glass UI) ---------- */
static HWND home_hwnd = NULL;
static int home_class_registered = 0;
static int home_action = 0;
static HDC home_back_dc = NULL;
static HBITMAP home_back_bmp = NULL, home_back_old = NULL;
static int home_back_w = 0, home_back_h = 0;
static HFONT home_font_title = NULL;
static HFONT home_font_tag = NULL;
static HFONT home_font_body = NULL;
static HFONT home_font_small = NULL;
static HICON home_logo = NULL;
static float home_hover_open = 0.0f;
static float home_hover_close = 0.0f;
static int home_hot = 0; /* 0 none, 1 = open, 2 = close */
static int64_t home_last_tick = 0;

typedef struct {
    RECT card;
    RECT icon;
    RECT open_btn;
    RECT close_btn;
    RECT chips[4];
    int chip_w[4];
} VfHomeLayout;

static void vf_home_layout(int cw, int ch, VfHomeLayout *H)
{
    memset(H, 0, sizeof(*H));
    H->card.left = 20; H->card.top = 20; H->card.right = cw - 20; H->card.bottom = ch - 20;
    H->icon.left = 52; H->icon.top = 42; H->icon.right = 52 + 44; H->icon.bottom = 42 + 44;
    H->open_btn.left = 54; H->open_btn.top = 228; H->open_btn.right = cw - 54; H->open_btn.bottom = 228 + 54;
    H->close_btn.right = cw - 20; H->close_btn.left = H->close_btn.right - 32;
    H->close_btn.top = 28; H->close_btn.bottom = H->close_btn.top + 32;
    H->chip_w[0] = 104; H->chip_w[1] = 100; H->chip_w[2] = 116; H->chip_w[3] = 84;
    int cx = 54;
    for (int i = 0; i < 4; i++) {
        H->chips[i].left = cx;
        H->chips[i].right = cx + H->chip_w[i];
        H->chips[i].top = 336;
        H->chips[i].bottom = 336 + 28;
        cx += H->chip_w[i] + 8;
    }
}

static void vf_home_pick(HWND owner)
{
    wchar_t file[2048];
    file[0] = 0;
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"PDF 文档 (*.pdf)\0*.pdf\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = 2048;
    ofn.lpstrTitle = L"打开 PDF";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (GetOpenFileNameW(&ofn)) {
        char utf8[VF_PATH_MAX];
        if (wide_path_to_utf8(file, utf8, sizeof(utf8))) {
            strncpy(P.path, utf8, sizeof(P.path) - 1);
            P.path[sizeof(P.path) - 1] = 0;
            home_action = 2;
        }
    }
}

static void vf_home_init_assets(void)
{
    if (!home_font_title)
        home_font_title = CreateFontW(-34, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    if (!home_font_tag)
        home_font_tag = CreateFontW(-23, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                    DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    if (!home_font_body)
        home_font_body = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                     DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    if (!home_font_small)
        home_font_small = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
    if (!home_logo) {
        wchar_t path[1024];
        DWORD n = GetModuleFileNameW(NULL, path, 1024);
        if (n > 0 && n < 1024) {
            wchar_t *slash = wcsrchr(path, L'\\');
            if (slash) {
                wcscpy(slash + 1, L"vfolio.ico");
                home_logo = (HICON)LoadImageW(NULL, path, IMAGE_ICON, 48, 48, LR_LOADFROMFILE);
            }
        }
        if (!home_logo) home_logo = vf_load_icon_file(0);
    }
}

/* draw a soft low-alpha blob using nested ellipses (no external blur library) */
static void vf_gp_soft_blob(VgpGraphics *g, int cx, int cy, int radius, DWORD color, int steps)
{
    for (int i = steps; i >= 1; i--) {
        int rr = radius * i / steps;
        if (rr < 2) continue;
        VgpBrush *br = NULL;
        if (GdipCreateSolidFill(color, &br) == 0 && br) {
            GdipFillEllipseI(g, br, cx - rr, cy - rr, rr * 2, rr * 2);
            GdipDeleteBrush(br);
        }
    }
}

static void vf_home_paint(HDC dc, int cw, int ch)
{
    VfHomeLayout H;
    vf_home_layout(cw, ch, &H);
    int card_w = H.card.right - H.card.left;
    int card_h = H.card.bottom - H.card.top;
    int btn_w = H.open_btn.right - H.open_btn.left;

    if (gdiplus_ready) {
        VgpGraphics *g = NULL;
        if (GdipCreateFromHDC(dc, &g) == 0 && g) {
            GdipSetSmoothingMode(g, 4);
            GdipSetPixelOffsetMode(g, 2);

            vf_gp_fill_round_grad(g, 0, 0, cw, ch, 2,
                                  vf_argb(255, 247, 250, 252), vf_argb(255, 228, 239, 246));
            vf_gp_soft_blob(g, cw - 66, 44, 205, vf_argb(3, 74, 182, 198), 24);
            vf_gp_soft_blob(g, 44, ch - 18, 180, vf_argb(3, 86, 160, 218), 24);

            for (int k = 4; k >= 1; k--) {
                int ex = k * 3;
                vf_gp_fill_round(g, H.card.left - ex, H.card.top - ex + 5,
                                 card_w + ex * 2, card_h + ex * 2, 28 + ex,
                                 vf_argb(7, 25, 50, 68));
            }
            vf_gp_fill_round_grad(g, H.card.left, H.card.top, card_w, card_h, 30,
                                  vf_argb(192, 255, 255, 255), vf_argb(124, 241, 248, 252));
            vf_gp_stroke_round(g, H.card.left, H.card.top, card_w, card_h, 30,
                               vf_argb(218, 255, 255, 255), 1.0f);

            /* primary action: frosted rounded glass button */
            int ho = (int)(home_hover_open * 22.0f);
            vf_gp_fill_round(g, H.open_btn.left + 1, H.open_btn.top + 3, btn_w - 2, 52, 17,
                             vf_argb(16, 20, 55, 75));
            vf_gp_fill_round_grad(g, H.open_btn.left, H.open_btn.top, btn_w, 54, 17,
                                  vf_argb(208 + ho, 255, 255, 255),
                                  vf_argb(146 + ho, 224, 242, 249));
            vf_gp_stroke_round(g, H.open_btn.left, H.open_btn.top, btn_w, 54, 17,
                               vf_argb(238, 255, 255, 255), 1.2f);
            if (home_hover_open > 0.01f) {
                vf_gp_stroke_round(g, H.open_btn.left, H.open_btn.top, btn_w, 54, 17,
                                   vf_argb((int)(home_hover_open * 70.0f), 34, 148, 168), 1.0f);
            }
            /* small plus-in-circle icon inside the button */
            int bx = H.open_btn.left + 28;
            int by = (H.open_btn.top + H.open_btn.bottom) / 2;
            vf_gp_fill_round(g, bx - 11, by - 11, 22, 22, 11, vf_argb(40, 20, 126, 146));
            vf_gp_fill_round(g, bx - 6, by - 1, 12, 2, 1, vf_argb(225, 13, 91, 110));
            vf_gp_fill_round(g, bx - 1, by - 6, 2, 12, 1, vf_argb(225, 13, 91, 110));

            /* shortcut glass chips */
            for (int i = 0; i < 4; i++) {
                vf_gp_fill_round(g, H.chips[i].left, H.chips[i].top,
                                 H.chips[i].right - H.chips[i].left, 28, 14,
                                 vf_argb(106, 255, 255, 255));
                vf_gp_stroke_round(g, H.chips[i].left, H.chips[i].top,
                                   H.chips[i].right - H.chips[i].left, 28, 14,
                                   vf_argb(150, 255, 255, 255), 1.0f);
            }

            /* close button hover halo + glyph */
            if (home_hover_close > 0.01f)
                vf_gp_fill_round(g, H.close_btn.left, H.close_btn.top, 32, 32, 11,
                                 vf_argb((int)(home_hover_close * 48.0f), 28, 78, 96));
            int ccx = (H.close_btn.left + H.close_btn.right) / 2;
            int ccy = (H.close_btn.top + H.close_btn.bottom) / 2;
            DWORD xcol = vf_argb(190, 55, 85, 100);
            vf_gp_line(g, (float)(ccx - 6), (float)(ccy - 6), (float)(ccx + 6), (float)(ccy + 6), xcol, 1.8f);
            vf_gp_line(g, (float)(ccx + 6), (float)(ccy - 6), (float)(ccx - 6), (float)(ccy + 6), xcol, 1.8f);

            GdipDeleteGraphics(g);
        }
    }

    if (home_logo)
        DrawIconEx(dc, H.icon.left, H.icon.top, home_logo, 44, 44, 0, NULL, DI_NORMAL);

    int oldbm = SetBkMode(dc, TRANSPARENT);
    HFONT oldf = NULL;
    RECT tr;

    if (home_font_title) oldf = (HFONT)SelectObject(dc, home_font_title);
    SetTextColor(dc, RGB(24, 55, 69));
    tr.left = 108; tr.top = 40; tr.right = cw - 70; tr.bottom = 82;
    DrawTextW(dc, L"Vfolio", -1, &tr, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    if (home_font_small) oldf = (HFONT)SelectObject(dc, home_font_small);
    SetTextColor(dc, RGB(93, 119, 132));
    tr.left = 110; tr.top = 84; tr.right = cw - 70; tr.bottom = 106;
    DrawTextW(dc, L"帆页 · 轻量 PDF 阅读器", -1, &tr, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    if (home_font_tag) oldf = (HFONT)SelectObject(dc, home_font_tag);
    SetTextColor(dc, RGB(28, 60, 76));
    tr.left = 54; tr.top = 138; tr.right = cw - 54; tr.bottom = 178;
    DrawTextW(dc, L"把注意力，留给文字。", -1, &tr, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    if (home_font_small) oldf = (HFONT)SelectObject(dc, home_font_small);
    SetTextColor(dc, RGB(94, 116, 130));
    tr.left = 54; tr.top = 182; tr.right = cw - 54; tr.bottom = 204;
    DrawTextW(dc, L"本地、安静的 PDF 阅读器。没有弹窗，没有账号，没有联网。", -1, &tr,
              DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    if (home_font_body) oldf = (HFONT)SelectObject(dc, home_font_body);
    SetTextColor(dc, RGB(10, 83, 100));
    tr.left = H.open_btn.left + 50; tr.top = H.open_btn.top; tr.right = H.open_btn.right - 90; tr.bottom = H.open_btn.bottom;
    DrawTextW(dc, L"打开 PDF", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (home_font_small) oldf = (HFONT)SelectObject(dc, home_font_small);
    SetTextColor(dc, RGB(106, 134, 148));
    tr = H.open_btn; tr.right -= 20;
    DrawTextW(dc, L"Ctrl + O", -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(dc, RGB(108, 131, 145));
    tr.left = 54; tr.top = H.open_btn.bottom + 10; tr.right = cw - 54; tr.bottom = tr.top + 20;
    DrawTextW(dc, L"也可以把 PDF 文件拖进窗口，或按 Enter 选择文件", -1, &tr,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    const wchar_t *chip_text[4] = { L"← → 翻页", L"+ − 缩放", L"B 页面预览", L"F 全屏" };
    if (home_font_small) oldf = (HFONT)SelectObject(dc, home_font_small);
    SetTextColor(dc, RGB(86, 111, 124));
    for (int i = 0; i < 4; i++) {
        tr = H.chips[i];
        DrawTextW(dc, chip_text[i], -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    SetTextColor(dc, RGB(115, 136, 149));
    tr.left = 54; tr.top = ch - 49; tr.right = cw / 2; tr.bottom = ch - 27;
    DrawTextW(dc, L"Vfolio 帆页 · v1.1.0", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    tr.left = cw / 2; tr.right = cw - 54;
    DrawTextW(dc, L"本地 · 离线 · 无广告", -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (oldf) SelectObject(dc, oldf);
    SetBkMode(dc, oldbm);
}

static void vf_home_release_buffer(void)
{
    if (home_back_dc) {
        if (home_back_old) SelectObject(home_back_dc, home_back_old);
        DeleteDC(home_back_dc);
        home_back_dc = NULL;
    }
    if (home_back_bmp) { DeleteObject(home_back_bmp); home_back_bmp = NULL; }
    home_back_old = NULL;
    home_back_w = home_back_h = 0;
}

static int vf_home_ensure_buffer(int w, int h)
{
    if (w <= 0 || h <= 0) return 0;
    if (home_back_dc && home_back_w == w && home_back_h == h) return 1;
    vf_home_release_buffer();
    HDC scr = GetDC(NULL);
    home_back_dc = CreateCompatibleDC(scr);
    home_back_bmp = CreateCompatibleBitmap(scr, w, h);
    ReleaseDC(NULL, scr);
    if (!home_back_dc || !home_back_bmp) {
        vf_home_release_buffer();
        return 0;
    }
    home_back_old = SelectObject(home_back_dc, home_back_bmp);
    home_back_w = w; home_back_h = h;
    return 1;
}

static void vf_home_redraw(void)
{
    if (!home_hwnd) return;
    RECT rc;
    GetClientRect(home_hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    if (!vf_home_ensure_buffer(cw, ch)) return;
    vf_home_paint(home_back_dc, cw, ch);
    HDC hdc = GetDC(home_hwnd);
    if (hdc) {
        BitBlt(hdc, 0, 0, cw, ch, home_back_dc, 0, 0, SRCCOPY);
        ReleaseDC(home_hwnd, hdc);
    }
}

static void vf_home_blit(HDC hdc)
{
    if (!home_hwnd) return;
    RECT rc;
    GetClientRect(home_hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    if (!vf_home_ensure_buffer(cw, ch)) return;
    vf_home_paint(home_back_dc, cw, ch);
    BitBlt(hdc, 0, 0, cw, ch, home_back_dc, 0, 0, SRCCOPY);
}

static int vf_home_hit(int mx, int my)
{
    RECT rc;
    if (!home_hwnd) return 0;
    GetClientRect(home_hwnd, &rc);
    VfHomeLayout H;
    vf_home_layout(rc.right, rc.bottom, &H);
    POINT pt; pt.x = mx; pt.y = my;
    if (PtInRect(&H.open_btn, pt)) return 1;
    if (PtInRect(&H.close_btn, pt)) return 2;
    return 0;
}

static LRESULT CALLBACK vf_home_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_NCHITTEST: {
        POINT pt;
        pt.x = (short)LOWORD(lp);
        pt.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &pt);
        int hit = vf_home_hit(pt.x, pt.y);
        return hit ? HTCLIENT : HTCAPTION;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) vf_home_blit(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP hd = (HDROP)wp;
        wchar_t file[2048];
        if (DragQueryFileW(hd, 0, file, 2048) > 0) {
            if (wide_path_to_utf8(file, P.path, sizeof(P.path))) {
                P.path[sizeof(P.path) - 1] = 0;
                home_action = 2;
            }
        }
        DragFinish(hd);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int mx = (int)(short)LOWORD(lp), my = (int)(short)HIWORD(lp);
        int hit = vf_home_hit(mx, my);
        if (hit == 1) vf_home_pick(hwnd);
        else if (hit == 2) home_action = 1;
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT cp;
            GetCursorPos(&cp);
            ScreenToClient(hwnd, &cp);
            SetCursor(LoadCursorW(NULL, (LPCWSTR)(ULONG_PTR)(vf_home_hit(cp.x, cp.y) ? IDC_HAND : IDC_ARROW)));
            return 1;
        }
        break;
    case WM_KEYDOWN:
        if (wp == VK_RETURN) vf_home_pick(hwnd);
        else if (wp == VK_ESCAPE) home_action = 1;
        return 0;
    case WM_CLOSE:
        home_action = 1;
        return 0;
    case WM_DESTROY:
        home_hwnd = NULL;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int vf_home_open(void)
{
    if (home_hwnd) {
        ShowWindow(home_hwnd, SW_SHOW);
        SetForegroundWindow(home_hwnd);
        return 0;
    }
    vf_home_init_assets();
    if (!home_class_registered) {
        WNDCLASSEXW wc;
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = vf_home_wndproc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)(ULONG_PTR)IDC_ARROW);
        wc.hIcon = vf_load_icon_file(0);
        wc.hIconSm = vf_load_icon_file(1);
        wc.hbrBackground = NULL;
        wc.lpszClassName = VF_HOME_CLASS;
        if (!RegisterClassExW(&wc)) {
            vf_error("RegisterClassExW(home) failed (%lu)", GetLastError());
            return -1;
        }
        home_class_registered = 1;
    }
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = VF_HOME_W, wh = VF_HOME_H;
    int x = wa.left + (wa.right - wa.left - ww) / 2;
    int y = wa.top + (wa.bottom - wa.top - wh) / 2;
    home_action = 0;
    home_hot = 0;
    home_hover_open = home_hover_close = 0.0f;
    home_hwnd = CreateWindowExW(WS_EX_APPWINDOW, VF_HOME_CLASS, L"Vfolio 帆页",
                                WS_POPUP | WS_SYSMENU, x, y, ww, wh,
                                NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!home_hwnd) {
        vf_error("CreateWindowExW(home) failed (%lu)", GetLastError());
        return -1;
    }
    HRGN rgn = CreateRoundRectRgn(0, 0, ww + 1, wh + 1, 52, 52);
    if (rgn) SetWindowRgn(home_hwnd, rgn, TRUE);
    DragAcceptFiles(home_hwnd, TRUE);
    ShowWindow(home_hwnd, SW_SHOW);
    UpdateWindow(home_hwnd);
    SetForegroundWindow(home_hwnd);
    SetFocus(home_hwnd);
    home_last_tick = vf_now_ms();
    return 0;
}

static void vf_home_close(void)
{
    if (home_hwnd) {
        HWND h = home_hwnd;
        home_hwnd = NULL;
        DestroyWindow(h);
    }
    vf_home_release_buffer();
    home_hot = 0;
    home_hover_open = home_hover_close = 0.0f;
    home_action = 0;
}

/* ---------- view lifecycle / tick ---------- */
static void vf_reset_view_state(void)
{
    P.hwnd = NULL;
    P.fullscreen = 0;
    P.cmd_quit = 0;
    P.cmd_fullscreen = 0;
    P.dirty_layout = 1;
    P.need_render = 0;
    P.hot_btn = -1;
    P.dragging = P.sb_dragging = 0;
    P.client_w = P.client_h = 0;
    P.disp_w = P.disp_h = 0;
    P.page_x = P.page_y = 0;
    P.scroll_x = P.scroll_y = 0;
    P.max_scroll_x = P.max_scroll_y = 0;
    P.sidebar_open = 0;
    P.sidebar_scroll = 0;
    P.sidebar_hot_page = -1;
    P.sidebar_close_hot = 0;
    P.sidebar_dragging = 0;
    for (int i = 0; i < 9; i++) P.btn_hover[i] = 0.0f;
}

static void vf_close_view(void)
{
    vf_release_backbuffer();
    if (P.hwnd) {
        HWND h = P.hwnd;
        P.hwnd = NULL;
        DestroyWindow(h);
    }
    vf_close_doc();
    vf_reset_view_state();
    P.path[0] = 0;
    P.pending_open = 0;
    vf_logf("view closed\n");
}

static PyObject *m_view_open(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    /* Save the caller's path before vf_close_view() clears per-view state. */
    char initial_path[VF_PATH_MAX];
    strncpy(initial_path, P.path, sizeof(initial_path) - 1);
    initial_path[sizeof(initial_path) - 1] = 0;
    vf_close_view();
    strncpy(P.path, initial_path, sizeof(P.path) - 1);
    P.path[sizeof(P.path) - 1] = 0;
    vf_recalc_layout(1060, 800);
    if (!vf_open_doc(P.path)) {
        wchar_t wmsg[1200];
        char full[1300];
        snprintf(full, sizeof(full), "无法打开 PDF：\n%s", last_error);
        if (utf8_to_wide(full, wmsg, 1200))
            MessageBoxW(NULL, wmsg, L"Vfolio 帆页", MB_OK | MB_ICONERROR);
        vf_close_view();
        return PyLong_FromLongLong(-1);
    }
    const char *base = strrchr(P.path, '\\');
    const char *base2 = strrchr(P.path, '/');
    if (base2 > base) base = base2;
    base = base ? base + 1 : P.path;
    char title[1024];
    snprintf(title, sizeof(title), "Vfolio 帆页 - %s", base);
    if (!vf_create_view_window(title)) {
        vf_close_view();
        return PyLong_FromLongLong(-1);
    }
    P.last_anim_tick = vf_now_ms();
    vf_logf("view_open path=%s pages=%d\n", P.path, P.page_count);
    return PyLong_FromLongLong(0);
}

static PyObject *m_view_tick(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    if (!P.hwnd)
        return PyLong_FromLongLong(1);
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (P.cmd_quit)
        return PyLong_FromLongLong(1);
    if (InterlockedExchange(&P.cmd_fullscreen, 0))
        vf_toggle_fullscreen();
    if (P.pending_open) {
        P.pending_open = 0;
        vf_open_doc_from_path(P.pending_path);
    }
    RECT rc;
    GetClientRect(P.hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return PyLong_FromLongLong(0);
    if (cw != P.client_w || ch != P.client_h || P.dirty_layout) {
        vf_recalc_layout(cw, ch);
        P.dirty_layout = 0;
        P.need_render = 1;
    }
    if (P.need_render) {
        P.need_render = 0;
        vf_render_page();
        P.ui_dirty = 1;
    }
    P.tick_counter++;
    if (P.sidebar_open)
        vf_sidebar_prefetch();
    /* hover animation */
    int64_t now = vf_now_ms();
    int dt = (int)(now - P.last_anim_tick);
    if (dt < 0) dt = 0;
    if (dt > 50) dt = 50;
    P.last_anim_tick = now;
    POINT cp;
    GetCursorPos(&cp);
    ScreenToClient(P.hwnd, &cp);
    P.mouse_x = cp.x; P.mouse_y = cp.y;
    VfLayout L;
    vf_ui_layout(cw, ch, &L);
    int hot = vf_hit_btn(&L, cp.x, cp.y);
    if (hot != P.hot_btn) {
        P.hot_btn = hot;
        P.ui_dirty = 1;
    }
    if (P.sidebar_open) {
        VfSideLayout S;
        vf_sidebar_layout(cw, ch, &S);
        int closehot = PtInRect(&S.close_btn, cp) ? 1 : 0;
        if (closehot != P.sidebar_close_hot) {
            P.sidebar_close_hot = closehot;
            P.ui_dirty = 1;
        }
        int hp = -1;
        if (PtInRect(&S.list, cp)) {
            int row = (P.sidebar_scroll + (cp.y - S.list.top)) / VF_THUMB_ROW_H;
            if (row >= 0 && row < P.page_count)
                hp = row;
        }
        if (hp != P.sidebar_hot_page) {
            P.sidebar_hot_page = hp;
            P.ui_dirty = 1;
        }
    } else {
        if (P.sidebar_hot_page != -1) {
            P.sidebar_hot_page = -1;
            P.ui_dirty = 1;
        }
        if (P.sidebar_close_hot) {
            P.sidebar_close_hot = 0;
            P.ui_dirty = 1;
        }
    }
    for (int i = 0; i < 9; i++) {
        float target = (P.hot_btn == i) ? 1.0f : 0.0f;
        float step = (float)dt / 110.0f;
        if (step > 1.0f) step = 1.0f;
        float d = target - P.btn_hover[i];
        if (d > step) d = step;
        if (d < -step) d = -step;
        if (vf_absf(d) > 0.0001f) {
            P.btn_hover[i] += d;
            if (P.btn_hover[i] < 0) P.btn_hover[i] = 0;
            if (P.btn_hover[i] > 1) P.btn_hover[i] = 1;
            P.ui_dirty = 1;
        }
    }
    if (P.ui_dirty)
        vf_redraw();
    Sleep(3);
    return PyLong_FromLongLong(0);
}

static PyObject *m_view_close(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    vf_close_view();
    return PyLong_FromLongLong(0);
}

static PyObject *m_home_open(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    return PyLong_FromLongLong(vf_home_open() < 0 ? -1 : 0);
}

static PyObject *m_home_tick(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    if (!home_hwnd) return PyLong_FromLongLong(1);
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (home_action) {
        int act = home_action;
        home_action = 0;
        return PyLong_FromLongLong(act);
    }
    RECT rc;
    GetClientRect(home_hwnd, &rc);
    VfHomeLayout H;
    vf_home_layout(rc.right, rc.bottom, &H);
    POINT cp;
    GetCursorPos(&cp);
    ScreenToClient(home_hwnd, &cp);
    int hot = 0;
    if (PtInRect(&H.open_btn, cp)) hot = 1;
    else if (PtInRect(&H.close_btn, cp)) hot = 2;
    home_hot = hot;
    int64_t now = vf_now_ms();
    int dt = (int)(now - home_last_tick);
    if (dt < 0) dt = 0;
    if (dt > 50) dt = 50;
    home_last_tick = now;
    int changed = 0;
    float step = (float)dt / 120.0f;
    if (step > 1.0f) step = 1.0f;
    float to = (hot == 1) ? 1.0f : 0.0f;
    float d = to - home_hover_open;
    if (d > step) d = step;
    if (d < -step) d = -step;
    if (vf_absf(d) > 0.0001f) {
        home_hover_open += d;
        if (home_hover_open < 0) home_hover_open = 0;
        if (home_hover_open > 1) home_hover_open = 1;
        changed = 1;
    }
    to = (hot == 2) ? 1.0f : 0.0f;
    d = to - home_hover_close;
    if (d > step) d = step;
    if (d < -step) d = -step;
    if (vf_absf(d) > 0.0001f) {
        home_hover_close += d;
        if (home_hover_close < 0) home_hover_close = 0;
        if (home_hover_close > 1) home_hover_close = 1;
        changed = 1;
    }
    if (changed)
        vf_home_redraw();
    Sleep(8);
    return PyLong_FromLongLong(0);
}

static PyObject *m_home_close(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    vf_home_close();
    return PyLong_FromLongLong(0);
}

static PyObject *m_show_help(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    MessageBoxW(NULL,
        L"Vfolio 帆页 - 轻量 PDF 阅读器\n\n"
        L"用法：vfolio.exe [--probe] <文件.pdf>\n"
        L"双击 vfolio.exe 会打开首页。\n\n"
        L"翻页：←/→、PageUp/PageDown、空格/Shift+空格\n"
        L"滚动：滚轮 / ↑↓；拖动页面可平移\n"
        L"缩放：+/- 或 Ctrl+滚轮；9 适宽；0 整页\n"
        L"页面预览：B 或底栏最左按钮；Esc 先关闭侧栏\n"
        L"打开：Ctrl+O；全屏：F/F11；退出：Esc/Q",
        L"Vfolio 帮助", MB_OK | MB_ICONINFORMATION);
    return PyLong_FromLongLong(0);
}

static PyObject *m_probe(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    vf_close_doc();
    if (!vf_open_doc(P.path)) {
        vf_close_doc();
        return PyLong_FromLongLong(-1);
    }
    int pages = P.page_count;
    int rendered = 0;
    int nonwhite = 0;
    double first_w = 0, first_h = 0;
    int limit = pages;
    for (int i = 0; i < limit; i++) {
        FpdfPage page = p_LoadPage(P.doc, i);
        if (!page) continue;
        double pw = p_GetPageWidth(page), ph = p_GetPageHeight(page);
        if (i == 0) { first_w = pw; first_h = ph; }
        int bw = 420;
        int bh = (int)(420.0 * ph / (pw > 0 ? pw : 1.0) + 0.5);
        if (bh < 1) bh = 560;
        if (bh > 2400) bh = 2400;
        FpdfBitmap bmp = p_Bitmap_CreateEx(bw, bh, 3, NULL, 0);
        if (bmp) {
            p_Bitmap_FillRect(bmp, 0, 0, bw, bh, 0xFFFFFFFFu);
            p_RenderPageBitmap(bmp, page, 0, 0, bw, bh, 0, 0x01);
            int stride = p_Bitmap_GetStride(bmp);
            unsigned char *buf = (unsigned char *)p_Bitmap_GetBuffer(bmp);
            long long nw = 0;
            if (buf && stride > 0) {
                for (int yy = 0; yy < bh; yy += 2) {
                    unsigned char *row = buf + (size_t)yy * stride;
                    for (int xx = 0; xx < bw; xx += 2) {
                        if (row[xx * 4] != 255 || row[xx * 4 + 1] != 255 || row[xx * 4 + 2] != 255)
                            nw++;
                    }
                }
            }
            if (nw > 0) nonwhite++;
            rendered++;
            p_Bitmap_Destroy(bmp);
        }
        p_ClosePage(page);
    }
    HANDLE eh = GetStdHandle(STD_ERROR_HANDLE);
    if (eh && eh != INVALID_HANDLE_VALUE) {
        fprintf(stderr, "Vfolio probe: %s pages=%d %.2fx%.2fpt rendered=%d nonwhite_pages=%d\n",
                P.path, pages, first_w, first_h, rendered, nonwhite);
        fflush(stderr);
    }
    HANDLE oh = GetStdHandle(STD_OUTPUT_HANDLE);
    if (oh && oh != INVALID_HANDLE_VALUE) {
        printf("Vfolio probe pages: %d\n", pages);
        fflush(stdout);
    }
    vf_close_doc();
    return PyLong_FromLongLong(pages);
}

static int vf_save_bmp(const char *path, HBITMAP bmp, HDC dc, int w, int h)
{
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    DWORD size = (DWORD)(w * h * 4);
    unsigned char *pixels = (unsigned char *)malloc(size);
    if (!pixels) return 0;
    int got = GetDIBits(dc, bmp, 0, h, pixels, &bmi, DIB_RGB_COLORS);
    if (got <= 0) { free(pixels); return 0; }
    BITMAPFILEHEADER bfh;
    memset(&bfh, 0, sizeof(bfh));
    bfh.bfType = 0x4D42;
    bfh.bfOffBits = sizeof(bfh) + sizeof(BITMAPINFOHEADER);
    bfh.bfSize = bfh.bfOffBits + size;
    wchar_t wpath[1024];
    int ok = 0;
    if (utf8_to_wide(path, wpath, 1024)) {
        HANDLE f = CreateFileW(wpath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD wr = 0;
            WriteFile(f, &bfh, sizeof(bfh), &wr, NULL);
            WriteFile(f, &bmi.bmiHeader, sizeof(BITMAPINFOHEADER), &wr, NULL);
            WriteFile(f, pixels, size, &wr, NULL);
            CloseHandle(f);
            ok = 1;
        }
    }
    free(pixels);
    return ok;
}

static PyObject *m_out_chunk(PyObject *self, PyObject *args)
{
    (void)self;
    long long idx = 0, chunk = 0;
    if (!PyArg_ParseTuple(args, "LL", &idx, &chunk)) return NULL;
    if (idx < 0 || idx + 4 >= VF_PATH_MAX) return PyLong_FromLongLong(-1);
    unsigned long long u = (unsigned long long)chunk;
    for (int i = 0; i < 4; i++) P.out_path[idx + i] = (char)((u >> (8 * i)) & 0xFF);
    return PyLong_FromLongLong(0);
}

static PyObject *m_out_end(PyObject *self, PyObject *args)
{
    (void)self;
    long long n = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &n, &b)) return NULL;
    if (n < 0) n = 0;
    if (n >= VF_PATH_MAX) n = VF_PATH_MAX - 1;
    char raw[VF_PATH_MAX];
    memcpy(raw, P.out_path, (size_t)n);
    raw[n] = 0;
    if (!ansi_path_to_utf8(raw, P.out_path, sizeof(P.out_path))) {
        memcpy(P.out_path, raw, (size_t)n + 1);
    }
    return PyLong_FromLongLong((long long)strlen(P.out_path));
}

/* ---------- UI offscreen selftest: load PDF, render page + chrome into BMP ---------- */
static PyObject *m_ui_selftest(PyObject *self, PyObject *args)
{
    (void)self;
    long long wd = 900, hd = 640;
    if (!PyArg_ParseTuple(args, "LL", &wd, &hd)) return NULL;
    int cw = (int)wd, ch = (int)hd;
    if (cw < 400 || cw > 1600) cw = 900;
    if (ch < 300 || ch > 1200) ch = 640;
    vf_close_doc();
    if (!vf_open_doc(P.path)) return PyLong_FromLongLong(-1);
    P.fit_mode = 0;
    vf_recalc_layout(cw, ch);
    P.dirty_layout = 0;
    if (!vf_render_page()) { vf_close_doc(); return PyLong_FromLongLong(-1); }
    HDC scr = GetDC(NULL);
    HDC dc = CreateCompatibleDC(scr);
    HBITMAP bmp = CreateCompatibleBitmap(scr, cw, ch);
    HGDIOBJ old = SelectObject(dc, bmp);
    P.btn_hover[4] = 0.8f;
    P.hot_btn = 4;
    vf_paint_all(dc, cw, ch);
    SelectObject(dc, old);
    int ok = vf_save_bmp(P.out_path, bmp, dc, cw, ch);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, scr);
    vf_close_doc();
    P.btn_hover[4] = 0.0f;
    P.hot_btn = -1;
    return PyLong_FromLongLong(ok);
}

static PyObject *m_ui_selftest_sidebar(PyObject *self, PyObject *args)
{
    (void)self;
    long long wd = 1100, hd = 720;
    if (!PyArg_ParseTuple(args, "LL", &wd, &hd)) return NULL;
    int cw = (int)wd, ch = (int)hd;
    if (cw < 560 || cw > 1600) cw = 1100;
    if (ch < 420 || ch > 1200) ch = 720;
    vf_close_doc();
    if (!vf_open_doc(P.path)) return PyLong_FromLongLong(-1);
    P.sidebar_open = 1;
    P.fit_mode = 0;
    vf_recalc_layout(cw, ch);
    P.dirty_layout = 0;
    if (!vf_render_page()) { vf_close_doc(); return PyLong_FromLongLong(-1); }
    P.tick_counter++;
    for (int k = 0; k < 3; k++)
        vf_sidebar_prefetch();
    if (P.page_count > 1) P.sidebar_hot_page = 1;
    HDC scr = GetDC(NULL);
    HDC dc = CreateCompatibleDC(scr);
    HBITMAP bmp = CreateCompatibleBitmap(scr, cw, ch);
    HGDIOBJ old = SelectObject(dc, bmp);
    P.btn_hover[0] = 0.85f;
    P.hot_btn = 0;
    vf_paint_all(dc, cw, ch);
    SelectObject(dc, old);
    int ok = vf_save_bmp(P.out_path, bmp, dc, cw, ch);
    int ready = P.thumbs_ready;
    int pages = P.page_count;
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, scr);
    vf_close_doc();
    memset(P.btn_hover, 0, sizeof(P.btn_hover));
    P.hot_btn = -1;
    P.sidebar_open = 0;
    P.sidebar_hot_page = -1;
    fprintf(stderr, "Vfolio sidebar selftest: pages=%d thumbs_ready=%d saved=%d\n", pages, ready, ok);
    fflush(stderr);
    return PyLong_FromLongLong(ok);
}

static PyObject *m_ui_selftest_home(PyObject *self, PyObject *args)
{
    (void)self;
    long long wd = VF_HOME_W, hd = VF_HOME_H;
    if (!PyArg_ParseTuple(args, "LL", &wd, &hd)) return NULL;
    int cw = (int)wd, ch = (int)hd;
    if (cw < 480 || cw > 1400) cw = VF_HOME_W;
    if (ch < 360 || ch > 1000) ch = VF_HOME_H;
    vf_home_init_assets();
    HDC scr = GetDC(NULL);
    HDC dc = CreateCompatibleDC(scr);
    HBITMAP bmp = CreateCompatibleBitmap(scr, cw, ch);
    HGDIOBJ old = SelectObject(dc, bmp);
    home_hover_open = 0.65f;
    home_hover_close = 0.0f;
    vf_home_paint(dc, cw, ch);
    SelectObject(dc, old);
    int ok = vf_save_bmp(P.out_path, bmp, dc, cw, ch);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(NULL, scr);
    home_hover_open = 0.0f;
    home_hover_close = 0.0f;
    fprintf(stderr, "Vfolio home selftest: %dx%d saved=%d\n", cw, ch, ok);
    fflush(stderr);
    return PyLong_FromLongLong(ok);
}

/* ---------- module methods ---------- */
static PyObject *m_path_chunk(PyObject *self, PyObject *args)
{
    (void)self;
    long long idx = 0, chunk = 0;
    if (!PyArg_ParseTuple(args, "LL", &idx, &chunk)) return NULL;
    if (idx < 0 || idx + 4 >= VF_PATH_MAX) return PyLong_FromLongLong(-1);
    unsigned long long u = (unsigned long long)chunk;
    for (int i = 0; i < 4; i++) P.path[idx + i] = (char)((u >> (8 * i)) & 0xFF);
    return PyLong_FromLongLong(0);
}

static PyObject *m_path_end(PyObject *self, PyObject *args)
{
    (void)self;
    long long n = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &n, &b)) return NULL;
    if (n < 0) n = 0;
    if (n >= VF_PATH_MAX) n = VF_PATH_MAX - 1;
    char raw[VF_PATH_MAX];
    memcpy(raw, P.path, (size_t)n);
    raw[n] = 0;
    if (!ansi_path_to_utf8(raw, P.path, sizeof(P.path))) {
        memcpy(P.path, raw, (size_t)n + 1);
    }
    return PyLong_FromLongLong((long long)strlen(P.path));
}

static PyObject *m_console_attach(PyObject *self, PyObject *args)
{
    (void)self;
    long long a = 0, b = 0;
    if (!PyArg_ParseTuple(args, "LL", &a, &b)) return NULL;
    if (!GetConsoleWindow()) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            freopen("CONOUT$", "w", stdout);
            freopen("CONOUT$", "w", stderr);
        }
    }
    return PyLong_FromLongLong(0);
}

static PyMethodDef vf_methods[] = {
    {"path_chunk", m_path_chunk, METH_VARARGS, "set path chunk"},
    {"path_end", m_path_end, METH_VARARGS, "finish path"},
    {"out_chunk", m_out_chunk, METH_VARARGS, "set output path chunk"},
    {"out_end", m_out_end, METH_VARARGS, "finish output path"},
    {"home_open", m_home_open, METH_VARARGS, "open home window"},
    {"home_tick", m_home_tick, METH_VARARGS, "pump home messages"},
    {"home_close", m_home_close, METH_VARARGS, "close home window"},
    {"show_help", m_show_help, METH_VARARGS, "show help dialog"},
    {"view_open", m_view_open, METH_VARARGS, "open PDF reader window"},
    {"view_tick", m_view_tick, METH_VARARGS, "pump reader messages and redraw"},
    {"view_close", m_view_close, METH_VARARGS, "close reader window and document"},
    {"probe", m_probe, METH_VARARGS, "headless PDF render probe"},
    {"ui_selftest", m_ui_selftest, METH_VARARGS, "render reader UI to BMP without a window"},
    {"ui_selftest_sidebar", m_ui_selftest_sidebar, METH_VARARGS, "render reader + page sidebar to BMP"},
    {"ui_selftest_home", m_ui_selftest_home, METH_VARARGS, "render the glass home screen to BMP"},
    {"console_attach", m_console_attach, METH_VARARGS, "attach parent console if needed"},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef vf_module = {
    PyModuleDef_HEAD_INIT,
    "vfolio_pdf",
    "Vfolio PDFium + Win32 PDF reader bridge",
    -1,
    vf_methods,
    NULL, NULL, NULL, NULL
};

PyMODINIT_FUNC PyInit_vfolio_pdf(void)
{
    memset(&P, 0, sizeof(P));
    P.hot_btn = -1;
    SetProcessDPIAware();
    InitCommonControls();
    timeBeginPeriod(1);
    if (!gdiplus_ready) {
        VgpStartupInput si;
        memset(&si, 0, sizeof(si));
        si.GdiplusVersion = 1;
        if (GdiplusStartup(&gdiplus_token, &si, NULL) == 0)
            gdiplus_ready = 1;
    }
    vf_pdfium_load();
    return PyModule_Create(&vf_module);
}
