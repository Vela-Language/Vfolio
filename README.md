# Vfolio · 帆页

用 **Vela** 编写的轻量 Windows PDF 阅读器（v1.1.0）。外壳逻辑在 `vfolio.vl`，PDFium 渲染、页面缩略图侧栏、原生窗口与 GDI+ 圆角玻璃界面由一层薄 C 桥完成。

![Vfolio 首页（圆角玻璃）](assets/vfolio_home_preview.png)

![Vfolio 阅读器与页面缩略图侧栏](assets/vfolio_sidebar_preview.png)

## 运行

```powershell
# 双击或直接启动：打开首页（无黑色命令行窗口）
I:\Project\Vfolio\dist\vfolio.exe

# 直接打开指定 PDF（也可以在资源管理器里用 Vfolio 打开）
I:\Project\Vfolio\dist\vfolio.exe "I:\path\to\book.pdf"

# 控制台构建：无窗 PDFium 渲染自检
I:\Project\Vfolio\dist\vfolio_cli.exe --probe "I:\Project\Vfolio\samples\sample.pdf"
```

`dist\vfolio.exe` 必须与 `dist\` 里的 `pdfium.dll`、`python315.dll`、`vfolio_pdf.pyd`、`vfolio.ico` 放在一起。`vfolio.exe` 是 Windows GUI 子系统构建；`vfolio_cli.exe` 是控制台子系统构建，用于 `--probe` 与排障。首页支持把 PDF 拖进窗口、文件选择器、键盘 Enter/Esc。

## 操作方式

| 操作 | 键 / 鼠标 |
| --- | --- |
| 上一页 / 下一页 | ← / →、PageUp / PageDown、空格（Shift+空格 上一页） |
| 首页 / 末页 | Home / End |
| 当前页内滚动 | ↑ / ↓、鼠标滚轮 |
| 展开 / 收起页面缩略图侧栏 | `B`、底栏最左按钮、或侧栏右上角 × |
| 点击页面预览跳转 | 点击侧栏中的任意页面缩略图 |
| 侧栏滚动 | 鼠标位于侧栏上时滚轮滚动，或拖动侧栏右侧细滚动条 |
| 放大 / 缩小 | + / -、Ctrl+滚轮、底栏 − / + |
| 适合宽度 / 整页显示 | 9 / 0、底栏“适宽” / “整页” |
| 平移 | 放大后按住左键拖动页面 |
| 页面滚动条 | 右侧细滚动条，可点击 / 拖动 |
| 打开另一个 PDF | Ctrl+O、底栏打开按钮 |
| 全屏 | F / F11；Esc 先关闭侧栏或退出全屏 |
| 退出 | Esc（无侧栏、非全屏时）/ Q / 关闭窗口 |

底部悬浮磨砂控制栏包含：页面侧栏开关、上一页、下一页、`当前页 / 总页数`、缩小、缩放百分比、放大、适宽、整页、打开、全屏。鼠标悬停按钮有平滑高亮过渡（约 110 ms）。

## 当前能力

- 单页模式阅读，页面适合宽度 / 适合页面 / 自定义缩放（约 25%–400%）。
- PDFium 原生渲染：每页按显示尺寸 2× 超采样后高质量降采样，支持清晰文字与矢量图形。
- 页内纵向滚动；放大超出窗口后可水平/纵向拖动；右侧滚动条。
- **页面缩略图侧栏**：展开后列出整份 PDF 的所有页面；缩略图按可见区域懒加载渲染，带缓存（LRU，上限 160 页）；当前页高亮并自动定位到可见区域；点击缩略图跳页；支持滚轮、细滚动条与收起按钮。
- **默认首页**：无标准 Win32 控件的自定义圆角玻璃界面——柔光渐变背景、半透明玻璃卡片、圆角主按钮、简短快捷键提示、自绘关闭按钮；支持拖动窗口、点击/Enter 打开 PDF、拖放、Esc 关闭。
- 本地离线：没有账号、没有网络请求、没有遥测、没有广告。打开文件与渲染均在本地完成。
- 全屏模式、窗口尺寸变化后自动重排。
- 无密码 PDF；PDFium 当前支持标准 PDF 1.x 文档。

## 尚未支持（v1.1.0）

- 密码保护 / 加密 PDF（会给出明确错误提示，不崩溃）。
- 文本选择 / 复制 / 全文搜索 / 书签大纲 / 批注编辑。
- 连续滚动视图（目前是单页模式 + 页内滚动；滚到页末继续滚动会翻到下一页）。
- 打印、表单填写、数字签名、PDF 编辑与脱敏。
- 硬件 GPU 合成；当前是 CPU 渲染 + GDI 双缓冲。

## 项目结构

| 路径 | 作用 |
| --- | --- |
| `vfolio.vl` | Vela 主流程：参数解析、路径传递、首页循环、阅读器循环、自检入口 |
| `native/vfolio_pdf.c` | 原生 C 桥：动态加载 PDFium、逐页渲染、布局/缩放/滚动、缩略图侧栏、Win32 窗口、GDI+ 玻璃控制栏与圆角玻璃首页 |
| `native/python315.dll` | Vela 2.0 C ABI 兼容层（非 CPython） |
| `third_party/pdfium/` | PDFium DLL、头文件与 BSD-3 许可证 |
| `assets/` | Vfolio 帆页 Logo（ICO/PNG/SVG）与离屏 UI 预览图 |
| `samples/sample.pdf` | 3 页示例 PDF（中文/英文、矢量图、表格与快捷键说明） |
| `samples/encrypted.pdf` | 加密样本，用于验证明确的错误处理 |
| `build.ps1` | 一键构建：gcc 编译 `.pyd` → `vela build --boxed` → 嵌入图标 → GUI 子系统补丁 |
| `build_installer.ps1`、`installer/vfolio.nsi` | NSIS 3.10 一键打包安装器（三语言、右键菜单、可选默认 PDF 阅读器） |
| `third_party/nsis/` | 随项目携带的 NSIS 3.10 构建工具链（离线可用） |
| `tools/embed_icon.ps1` | 把 `assets/vfolio.ico` 作为 `RT_ICON` / `RT_GROUP_ICON` 写入 PE 资源 |

项目没有任何 `.py` 文件；构建脚本为 PowerShell。Vela 目前没有 PDFium 的直接 FFI，且 `_gfx` 是离屏帧缓冲，因此 PDFium、Win32 窗口与 GDI+ 绘制只能在最小 C 桥中实现；流程与生命周期都在 `vfolio.vl`。

## 重建

需要：`gcc`（PATH 中，MinGW-w64 UCRT）、`vela`（PATH 中，Vela 2.0.0-dev）、`H:\Python3.15.2\include\Python.h` 或 `C:\Python313\include\Python.h`。

```powershell
I:\Project\Vfolio\build.ps1
```

`build.ps1` 会：

1. 复制 `python315.dll`、`pdfium.dll`、`vfolio.ico` 到 `dist/`；
2. `gcc` 编译 `native/vfolio_pdf.c` → `dist/vfolio_pdf.pyd`；
3. `vela build vfolio.vl -o dist/vfolio.exe --boxed`（GUI 构建）与 `dist/vfolio_cli.exe`（CLI 构建）；
4. 用 `tools/embed_icon.ps1` 为两个 exe 嵌入 7 个图标资源；
5. 把 `vfolio.exe` 的 PE Subsystem 从 3 改为 2（Windows GUI），CLI 保持 3。

### 构建安装器

```powershell
# 重建应用 + 构建 NSIS 安装包（默认版本 1.1.0）
I:\Project\Vfolio\build_installer.ps1

# 只重打安装包，不重编 exe
I:\Project\Vfolio\build_installer.ps1 -Version 1.1.0 -SkipAppBuild
```

输出为 `dist\Vfolio-Setup-1.1.0.exe`。安装器与 Vedia 的安装器保持同一体系：

- **安装前语言选择**：English / 简体中文 / 繁体中文，启动时总是弹出语言选择框并可记住上次选择；
- **已装版本检测/自动更新**：读取 HKCU/HKLM 的 Uninstall `DisplayVersion`；若本机已装
  较旧版本，先弹出确认框，点“确定”后沿用已装目录并静默覆盖安装，点“取消”退出；
  未安装、同版或已装更新版本时按原向导流程；
- 每用户安装到 `%LOCALAPPDATA%\Programs\Vfolio`（`RequestExecutionLevel user`，无需管理员权限）；
- 组件页复选项：桌面快捷方式、PDF 右键菜单“用 Vfolio 打开”、**将 Vfolio 设为系统默认 PDF 阅读器**（默认未勾选）；
- 默认阅读器选项写入 `Vfolio.PDF` ProgID、`OpenWithProgids`、`Capabilities\FileAssociations`、`RegisteredApplications` 与 `.pdf` 默认值；Windows 10/11 的 UserChoice 保护可能仍要求在“默认应用”里确认一次；
- 完成页复选项：“立即运行 Vfolio 帆页”（默认勾选）、“打开 Windows 默认应用设置”（默认未勾选）；
- 写入卸载信息（HKCU），支持静默安装/卸载：`Vfolio-Setup-1.1.0.exe /S /D=<目录>`、`Uninstall.exe /S`；
- 卸载时清理安装目录、快捷方式、卸载项、右键菜单项与仍指向 Vfolio 的 `.pdf` 关联（不改动用户自行选择的默认阅读器）。

## 自检 / 验证（2027-01-01）

- `build.ps1`：成功；`vfolio.exe` = 193,024 字节，PE Subsystem=2；`vfolio_cli.exe` = 193,024 字节，Subsystem=3；两个 exe 资源表为 7×`RT_ICON` + 1×`RT_GROUP_ICON`。
- `vfolio_cli.exe --probe samples/sample.pdf`：`pages=3 595.00x842.00pt rendered=3 nonwhite_pages=3`，即 3 页全部真实渲染出非空白像素。
- 路径测试：带空格路径、纯中文路径、中文+空格路径（如 `Vfolio 帆页 测试.pdf`）均通过 `--probe`（3 页）与 `--selftest`。
- `vfolio_cli.exe --probe samples/encrypted.pdf`：PDFium 返回错误码 4，输出“PDF 受密码保护（当前版本暂不支持加密 PDF）”，退出码 0，无崩溃。
- 损坏输入：非 PDF 文本返回错误码 3；不存在文件返回错误码 2，均给出明确错误而不崩溃。
- `vfolio_cli.exe --selftest <out.bmp> samples/sample.pdf`：无窗口创建 900×640 内存 DC，渲染第 1 页并合成磨砂控制栏、按钮 hover、滚动条，保存 BMP；已检查预览图 `assets/vfolio_preview.png`。
- `vfolio_cli.exe --selftest-sidebar <out.bmp> samples/sample.pdf`：1100×720 离屏合成侧栏，3 页全部渲染出缩略图（`pages=3 thumbs_ready=3 saved=1`）；已检查 `assets/vfolio_sidebar_preview.png`。额外 24 页测试文档：`probe pages=24 rendered=24`、侧栏预取 `thumbs_ready=9`。
- `vfolio_cli.exe --selftest-home <out.bmp>`：640×448 离屏合成圆角玻璃首页，主按钮 hover 状态，保存成功；已检查 `assets/vfolio_home_preview.png`。
- 按仓库规矩，窗口进程与交互界面未由代理直接启动；请用户运行 `dist\vfolio.exe` 实测真实窗口、拖放、全屏与按钮点击。
- 图标修复：`assets/vfolio.ico` / `vfolio_logo_1024.png` 原先保存时丢掉了 alpha 通道（透明区域被合成为黑色）；现改为 RGBA 输出，7 个 ICO 尺寸的角像素 alpha 均为 0，并已重新嵌入 exe 与安装器。
- 安装器：NSIS 3.10 构建成功（3 个语言表、4 个 section）；默认安装/卸载与三语言右键菜单文案分别验证通过（`Open with Vfolio` / `用 Vfolio 打开` / `用 Vfolio 開啟`）；“设为默认 PDF 阅读器”分支临时开启测试后验证 `.pdf` 关联、ProgID、Capabilities、RegisteredApplications 写入与卸载清理成功，并已恢复测试前的 `.pdf` 关联（KWPS.PDF.9）。

## 已知技术说明

- PDFium 采用动态 `LoadLibrary` + `GetProcAddress` 加载，不静态依赖 `.lib`；缺失 `pdfium.dll` 或导出函数时会写入 `vfolio.log` 并报错，不会静默继续。
- PDF 文件先用 Win32 `CreateFileW` 读入内存，再交给 `FPDF_LoadMemDocument`（≤ 2 GB）；这样中文/空格路径不受 PDFium DLL 路径编码差异影响，文件内存缓冲会保留到 `FPDF_CloseDocument` 之后才释放。
- 页面位图由 `FPDFBitmap_CreateEx` 创建（`FPDFBitmap_BGRx`），每页渲染后立即关闭 `FPDF_PAGE`，仅保留当前页位图；切换页 / 缩放 / 窗口尺寸变化时重新渲染。
- 2× 超采样并在极端大尺寸时限制为最大边 3600 px、最大面积约 10 MP，避免 400% 缩放造成不可控内存占用。
- 侧栏缩略图单独用 `VfThumb` 缓存（目标框 104×142，BGRx）；可见页面由 `view_tick` 每帧按预算预取并重绘，切换文档/关闭阅读器时释放全部缩略图。
- 首页使用 `WS_POPUP` + `CreateRoundRectRgn` 圆角窗口区域与自绘 GDI+ 渐变/柔光/玻璃卡片；`WM_NCHITTEST` 将按钮区域保留为 HTCLIENT、其余区域作为 HTCAPTION 支持拖动。
- 错误日志写入 exe 同目录的 `vfolio.log`。

## 后续方向

- 连续滚动 / 双页视图 / 主页面缓存，减少翻页白屏。
- 密码输入对话框；文本层提取（选择、复制、搜索、高亮）。
- 书签大纲、记忆上次阅读页码、侧栏搜索/跳页输入。
- 键盘可访问性（首页按钮焦点态）与高 DPI 下圆角/尺寸适配。
