; Vfolio 帆页 NSIS installer script (NSIS 3.10, Unicode)
; Build with build_installer.ps1 or:
;   third_party\nsis\makensis.exe /DROOT=<project root> /DOUTDIR=<output dir> installer\vfolio.nsi

Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "WordFunc.nsh"

!ifndef APP_VERSION
!define APP_VERSION "1.1.0"
!endif
!ifndef ROOT
!define ROOT ".."
!endif
!ifndef OUTDIR
!define OUTDIR "${ROOT}\dist"
!endif

!define APP_NAME "Vfolio 帆页"
!define APP_EXE "vfolio.exe"
!define APP_PUBLISHER "Vfolio Project"
!define APP_REGKEY "Software\Vfolio"
!define APP_UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vfolio"
!define VFOLIO_PROGID "Vfolio.PDF"

Name "${APP_NAME} ${APP_VERSION}"
Caption "$(APP_CAPTION)"
OutFile "${OUTDIR}\Vfolio-Setup-${APP_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\Vfolio"
InstallDirRegKey HKCU "${APP_REGKEY}" "InstallDir"
RequestExecutionLevel user
BrandingText "Vfolio 帆页"
SetCompressor /SOLID lzma
SetCompressorDictSize 32

Icon "${ROOT}\assets\vfolio.ico"
UninstallIcon "${ROOT}\assets\vfolio.ico"

VIProductVersion "${APP_VERSION}.0"
VIAddVersionKey /LANG=1033 "ProductName" "Vfolio"
VIAddVersionKey /LANG=1033 "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=1033 "FileVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=1033 "FileDescription" "Vfolio Setup"
VIAddVersionKey /LANG=1033 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "PDFium BSD-3-Clause; Vela Apache-2.0; see THIRD_PARTY_NOTICES.md"
VIAddVersionKey /LANG=2052 "ProductName" "Vfolio 帆页"
VIAddVersionKey /LANG=2052 "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "FileVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=2052 "FileDescription" "Vfolio 帆页 安装程序"
VIAddVersionKey /LANG=2052 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=2052 "LegalCopyright" "PDFium BSD-3-Clause；Vela Apache-2.0；详见 THIRD_PARTY_NOTICES.md"
VIAddVersionKey /LANG=1028 "ProductName" "Vfolio 帆頁"
VIAddVersionKey /LANG=1028 "ProductVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=1028 "FileVersion" "${APP_VERSION}"
VIAddVersionKey /LANG=1028 "FileDescription" "Vfolio 帆頁 安裝程式"
VIAddVersionKey /LANG=1028 "CompanyName" "${APP_PUBLISHER}"
VIAddVersionKey /LANG=1028 "LegalCopyright" "PDFium BSD-3-Clause；Vela Apache-2.0；詳見 THIRD_PARTY_NOTICES.md"

; Language selection dialog before installation: English / Simplified / Traditional Chinese.
!define MUI_LANGDLL_ALLLANGUAGES
!define MUI_LANGDLL_ALWAYSSHOW
!define MUI_LANGDLL_REGISTRY_ROOT "HKCU"
!define MUI_LANGDLL_REGISTRY_KEY "${APP_REGKEY}"
!define MUI_LANGDLL_REGISTRY_VALUENAME "InstallerLanguage"

!define MUI_ABORTWARNING
!define MUI_ICON "${ROOT}\assets\vfolio.ico"
!define MUI_UNICON "${ROOT}\assets\vfolio.ico"
!define MUI_WELCOMEPAGE_TITLE "$(WELCOME_TITLE)"
!define MUI_WELCOMEPAGE_TEXT "$(WELCOME_TEXT)"
!define MUI_DIRECTORYPAGE_TEXT_TOP "$(DIR_TEXT_TOP)"
!define MUI_FINISHPAGE_TITLE "$(FINISH_TITLE)"
!define MUI_FINISHPAGE_TEXT "$(FINISH_TEXT)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "$(FINISH_RUN_TEXT)"
!define MUI_FINISHPAGE_SHOWREADME "ms-settings:defaultapps"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(FINISH_SETTINGS_TEXT)"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${ROOT}\installer\LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

; The first language is the fallback; the installer asks the user before setup.
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "TradChinese"

; ---------------- Localized strings ----------------
LangString APP_CAPTION 1033 "Vfolio ${APP_VERSION} Setup"
LangString APP_CAPTION 2052 "Vfolio 帆页 ${APP_VERSION} 安装"
LangString APP_CAPTION 1028 "Vfolio 帆頁 ${APP_VERSION} 安裝"
LangString WELCOME_TITLE 1033 "Install Vfolio"
LangString WELCOME_TITLE 2052 "安装 Vfolio 帆页"
LangString WELCOME_TITLE 1028 "安裝 Vfolio 帆頁"
LangString WELCOME_TEXT 1033 "Vfolio 帆页 is a lightweight Windows PDF reader built with Vela.$\r$\n$\r$\nPowered by PDFium native rendering, with page navigation, zoom, fit width / fit page, scrolling, fullscreen and a frosted control bar.$\r$\n$\r$\nClick Next to continue."
LangString WELCOME_TEXT 2052 "Vfolio 帆页是一款用 Vela 编写的轻量 Windows PDF 阅读器。$\r$\n$\r$\n基于 PDFium 原生渲染，支持翻页、缩放、适宽 / 整页、页内滚动、全屏与磨砂控制栏。$\r$\n$\r$\n点击“下一步”继续安装。"
LangString WELCOME_TEXT 1028 "Vfolio 帆頁是一款以 Vela 編寫的輕巧 Windows PDF 閱讀器。$\r$\n$\r$\n基於 PDFium 原生渲染，支援翻頁、縮放、適寬 / 整頁、頁內捲動、全螢幕與磨砂控制列。$\r$\n$\r$\n按「下一步」繼續安裝。"
LangString DIR_TEXT_TOP 1033 "Choose the folder in which to install Vfolio:"
LangString DIR_TEXT_TOP 2052 "选择 Vfolio 帆页的安装位置："
LangString DIR_TEXT_TOP 1028 "選擇 Vfolio 帆頁的安裝位置："
LangString FINISH_TITLE 1033 "Vfolio installation complete"
LangString FINISH_TITLE 2052 "Vfolio 帆页安装完成"
LangString FINISH_TITLE 1028 "Vfolio 帆頁安裝完成"
LangString FINISH_TEXT 1033 "Vfolio has been installed on your computer.$\r$\n$\r$\nClick Finish to complete setup. Check the option below to launch Vfolio immediately."
LangString FINISH_TEXT 2052 "Vfolio 帆页已安装到你的电脑。$\r$\n$\r$\n点击“完成”结束安装；可勾选下方选项立即运行 Vfolio 帆页。"
LangString FINISH_TEXT 1028 "Vfolio 帆頁已安裝到您的電腦。$\r$\n$\r$\n按「完成」結束安裝；可勾選下方選項立即啟動 Vfolio 帆頁。"
LangString FINISH_RUN_TEXT 1033 "Run Vfolio now"
LangString FINISH_RUN_TEXT 2052 "立即运行 Vfolio 帆页"
LangString FINISH_RUN_TEXT 1028 "立即執行 Vfolio 帆頁"
LangString FINISH_SETTINGS_TEXT 1033 "Open Windows Default Apps settings"
LangString FINISH_SETTINGS_TEXT 2052 "打开 Windows 默认应用设置"
LangString FINISH_SETTINGS_TEXT 1028 "開啟 Windows 預設應用程式設定"
LangString SEC_MAIN 1033 "Vfolio reader (required)"
LangString SEC_MAIN 2052 "Vfolio 帆页阅读器（必需）"
LangString SEC_MAIN 1028 "Vfolio 帆頁閱讀器（必要）"
LangString SEC_DESKTOP 1033 "Desktop shortcut"
LangString SEC_DESKTOP 2052 "桌面快捷方式"
LangString SEC_DESKTOP 1028 "桌面捷徑"
LangString SEC_CONTEXT 1033 "Add Open with Vfolio to the PDF context menu"
LangString SEC_CONTEXT 2052 "右键菜单添加“用 Vfolio 打开 PDF”"
LangString SEC_CONTEXT 1028 "在 PDF 右鍵選單加入「用 Vfolio 開啟」"
LangString SEC_DEFAULT 1033 "Set Vfolio as the default PDF reader"
LangString SEC_DEFAULT 2052 "将 Vfolio 设为系统默认 PDF 阅读器"
LangString SEC_DEFAULT 1028 "將 Vfolio 設為系統預設 PDF 閱讀器"
LangString DESC_MAIN 1033 "Vfolio reader, PDFium rendering engine, Vela runtime, documentation and uninstaller."
LangString DESC_MAIN 2052 "Vfolio 帆页阅读器主程序、PDFium 渲染引擎、Vela 运行时与帮助文档。"
LangString DESC_MAIN 1028 "Vfolio 帆頁閱讀器主程式、PDFium 渲染引擎、Vela 執行階段與說明文件。"
LangString DESC_DESKTOP 1033 "Create a Vfolio shortcut on the desktop."
LangString DESC_DESKTOP 2052 "在桌面创建 Vfolio 快捷方式。"
LangString DESC_DESKTOP 1028 "在桌面建立 Vfolio 捷徑。"
LangString DESC_CONTEXT 1033 "Add 'Open with Vfolio' to PDF files in the context menu. Does not change the default reader."
LangString DESC_CONTEXT 2052 "在 PDF 文件的右键菜单添加“用 Vfolio 打开”。不会修改默认阅读器。"
LangString DESC_CONTEXT 1028 "在 PDF 檔案的右鍵選單加入「用 Vfolio 開啟」。不會修改預設閱讀器。"
LangString DESC_DEFAULT 1033 "Register Vfolio as the default PDF reader. Windows 10/11 may still ask you to confirm in Default Apps settings."
LangString DESC_DEFAULT 2052 "把 PDF 文件默认关联到 Vfolio 帆页；Windows 10/11 可能还需要在默认应用设置中确认一次。"
LangString DESC_DEFAULT 1028 "把 PDF 檔案預設關聯到 Vfolio 帆頁；Windows 10/11 可能還需要在預設應用程式設定中確認一次。"
LangString CONTEXT_OPEN_WITH 1033 "Open with Vfolio"
LangString CONTEXT_OPEN_WITH 2052 "用 Vfolio 打开"
LangString CONTEXT_OPEN_WITH 1028 "用 Vfolio 開啟"
LangString PROGID_DESC 1033 "Vfolio PDF Document"
LangString PROGID_DESC 2052 "Vfolio 帆页 PDF 文档"
LangString PROGID_DESC 1028 "Vfolio 帆頁 PDF 文件"
LangString CAPABILITY_DESC 1033 "Lightweight PDF reader"
LangString CAPABILITY_DESC 2052 "轻量 PDF 阅读器"
LangString CAPABILITY_DESC 1028 "輕巧 PDF 閱讀器"
LangString UNINSTALL_LINK 1033 "Uninstall Vfolio"
LangString UNINSTALL_LINK 2052 "卸载 Vfolio 帆页"
LangString UNINSTALL_LINK 1028 "解除安裝 Vfolio 帆頁"
LangString UPDATE_CONFIRM_TEXT 1033 "An older version of ${APP_NAME} is already installed.$\r$\n$\r$\nThis installer is version ${APP_VERSION}. Click OK to update and overwrite the installed version, or Cancel to exit."
LangString UPDATE_CONFIRM_TEXT 2052 "本机已安装旧版本的 ${APP_NAME}。$\r$\n$\r$\n当前安装程序版本为 ${APP_VERSION}。点击“确定”立即更新并覆盖已安装版本；点击“取消”退出。"
LangString UPDATE_CONFIRM_TEXT 1028 "本機已安裝舊版的 ${APP_NAME}。$\r$\n$\r$\n目前安裝程式版本為 ${APP_VERSION}。按「確定」立即更新並覆寫已安裝版本；按「取消」結束。"

; ---------------- Init ----------------
Function .onInit
    ReadRegStr $R0 HKCU "${APP_REGKEY}" "InstallerLanguage"
    StrCmp $R0 "1033" VfolioUpdateLang
    StrCmp $R0 "2052" VfolioUpdateLang
    StrCmp $R0 "1028" VfolioUpdateLang
    Goto VfolioUpdateLangDone
VfolioUpdateLang:
    StrCpy $LANGUAGE $R0
VfolioUpdateLangDone:
    ReadRegStr $R9 HKCU "${APP_UNINSTKEY}" "DisplayVersion"
    StrCmp $R9 "" 0 VfolioUpdateHaveVersion
    ReadRegStr $R9 HKLM "${APP_UNINSTKEY}" "DisplayVersion"
VfolioUpdateHaveVersion:
    StrCmp $R9 "" VfolioUpdateNormal
    ${VersionCompare} "$R9" "${APP_VERSION}" $R8
    StrCmp $R8 "2" 0 VfolioUpdateNormal
    MessageBox MB_OKCANCEL|MB_ICONQUESTION "$(UPDATE_CONFIRM_TEXT)" /SD IDOK IDOK VfolioUpdateAuto
    Quit
VfolioUpdateAuto:
    ReadRegStr $R0 HKCU "${APP_REGKEY}" "InstallDir"
    StrCmp $R0 "" 0 VfolioUpdateHaveDir
    ReadRegStr $R0 HKCU "${APP_UNINSTKEY}" "InstallLocation"
    StrCmp $R0 "" 0 VfolioUpdateHaveDir
    ReadRegStr $R0 HKLM "${APP_UNINSTKEY}" "InstallLocation"
VfolioUpdateHaveDir:
    StrCmp $R0 "" VfolioUpdateDirDone
    StrCpy $INSTDIR $R0
VfolioUpdateDirDone:
    SetSilent silent
    Return
VfolioUpdateNormal:
    !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Function un.onInit
    !insertmacro MUI_UNGETLANGUAGE
FunctionEnd

; ---------------- Helper macros ----------------
!macro ContextExt EXT
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\OpenWithVfolio" "" "$(CONTEXT_OPEN_WITH)"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\OpenWithVfolio" "Icon" "$INSTDIR\${APP_EXE},0"
    WriteRegStr HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\OpenWithVfolio\command" "" '"$INSTDIR\${APP_EXE}" "%1"'
!macroend
!macro UNContextExt EXT
    DeleteRegKey HKCU "Software\Classes\SystemFileAssociations\${EXT}\shell\OpenWithVfolio"
!macroend
!macro SupportedType EXT
    WriteRegStr HKCU "Software\Classes\Applications\${APP_EXE}\SupportedTypes" "${EXT}" ""
!macroend
!macro DefaultAssoc EXT
    WriteRegStr HKCU "Software\Classes\${EXT}" "" "${VFOLIO_PROGID}"
    WriteRegStr HKCU "Software\Classes\${EXT}\OpenWithProgids" "${VFOLIO_PROGID}" ""
    WriteRegStr HKCU "Software\Classes\Vfolio\Capabilities\FileAssociations" "${EXT}" "${VFOLIO_PROGID}"
!macroend
!macro UNDefaultAssoc EXT
    DeleteRegValue HKCU "Software\Classes\${EXT}\OpenWithProgids" "${VFOLIO_PROGID}"
    ReadRegStr $0 HKCU "Software\Classes\${EXT}" ""
    ${If} $0 == "${VFOLIO_PROGID}"
        DeleteRegValue HKCU "Software\Classes\${EXT}" ""
    ${EndIf}
    DeleteRegValue HKCU "Software\Classes\Vfolio\Capabilities\FileAssociations" "${EXT}"
!macroend

; ---------------- Sections ----------------
Section "$(SEC_MAIN)" SecMain
    SectionIn RO
    SetRegView 64
    SetOutPath "$INSTDIR"
    SetOverwrite on
    File "${ROOT}\dist\vfolio.exe"
    File "${ROOT}\dist\vfolio_cli.exe"
    File "${ROOT}\dist\vfolio_pdf.pyd"
    File "${ROOT}\dist\python315.dll"
    File "${ROOT}\dist\pdfium.dll"
    File "${ROOT}\dist\vfolio.ico"
    File /oname=README.md "${ROOT}\README.md"
    File /oname=THIRD_PARTY_NOTICES.md "${ROOT}\THIRD_PARTY_NOTICES.md"
    File /oname=LICENSE.txt "${ROOT}\LICENSE"
    File /oname=LICENSE-PDFIUM.txt "${ROOT}\third_party\pdfium\LICENSE.txt"
    File /oname=LICENSE-VELA-APACHE2.txt "${ROOT}\third_party\vela\LICENSE.txt"

    ; Application identity for "Open with"
    WriteRegStr HKCU "Software\Classes\Applications\${APP_EXE}" "FriendlyAppName" "${APP_NAME}"
    WriteRegStr HKCU "Software\Classes\Applications\${APP_EXE}\DefaultIcon" "" "$INSTDIR\${APP_EXE},0"
    WriteRegStr HKCU "Software\Classes\Applications\${APP_EXE}\shell\open\command" "" '"$INSTDIR\${APP_EXE}" "%1"'
    !insertmacro SupportedType .pdf

    ; Install metadata / uninstaller
    WriteRegStr HKCU "${APP_REGKEY}" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "${APP_UNINSTKEY}" "DisplayName" "${APP_NAME}"
    WriteRegStr HKCU "${APP_UNINSTKEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "${APP_UNINSTKEY}" "Publisher" "${APP_PUBLISHER}"
    WriteRegStr HKCU "${APP_UNINSTKEY}" "DisplayIcon" "$INSTDIR\${APP_EXE}"
    WriteRegStr HKCU "${APP_UNINSTKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${APP_UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${APP_UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${APP_UNINSTKEY}" "NoModify" 1
    WriteRegDWORD HKCU "${APP_UNINSTKEY}" "NoRepair" 1
    WriteRegDWORD HKCU "${APP_UNINSTKEY}" "EstimatedSize" 16000
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    ; Start menu
    CreateDirectory "$SMPROGRAMS\Vfolio"
    CreateShortCut "$SMPROGRAMS\Vfolio\Vfolio.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
    CreateShortCut "$SMPROGRAMS\Vfolio\$(UNINSTALL_LINK).lnk" "$INSTDIR\Uninstall.exe"
    CreateShortCut "$SMPROGRAMS\Vfolio\README.lnk" "$INSTDIR\README.md"
SectionEnd

Section "$(SEC_DESKTOP)" SecDesktop
    CreateShortCut "$DESKTOP\Vfolio.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\${APP_EXE}" 0
SectionEnd

Section "$(SEC_CONTEXT)" SecContext
    SetRegView 64
    !insertmacro ContextExt .pdf
    System::Call 'shell32::SHChangeNotify(i 0x8000000, i 0, p 0, p 0)'
SectionEnd

Section /o "$(SEC_DEFAULT)" SecDefault
    SetRegView 64
    WriteRegStr HKCU "Software\Classes\${VFOLIO_PROGID}" "" "$(PROGID_DESC)"
    WriteRegStr HKCU "Software\Classes\${VFOLIO_PROGID}\DefaultIcon" "" "$INSTDIR\${APP_EXE},0"
    WriteRegStr HKCU "Software\Classes\${VFOLIO_PROGID}\shell" "" "open"
    WriteRegStr HKCU "Software\Classes\${VFOLIO_PROGID}\shell\open\command" "" '"$INSTDIR\${APP_EXE}" "%1"'
    WriteRegStr HKCU "Software\Classes\Vfolio\Capabilities" "ApplicationName" "${APP_NAME}"
    WriteRegStr HKCU "Software\Classes\Vfolio\Capabilities" "ApplicationDescription" "$(CAPABILITY_DESC)"
    WriteRegStr HKCU "Software\Classes\Vfolio\Capabilities" "ApplicationIcon" "$INSTDIR\${APP_EXE},0"
    WriteRegStr HKCU "Software\RegisteredApplications" "Vfolio" "Software\Classes\Vfolio\Capabilities"
    !insertmacro DefaultAssoc .pdf
    System::Call 'shell32::SHChangeNotify(i 0x8000000, i 0, p 0, p 0)'
SectionEnd

; --------------- Descriptions ----------------
!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
!insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "$(DESC_MAIN)"
!insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "$(DESC_DESKTOP)"
!insertmacro MUI_DESCRIPTION_TEXT ${SecContext} "$(DESC_CONTEXT)"
!insertmacro MUI_DESCRIPTION_TEXT ${SecDefault} "$(DESC_DEFAULT)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
    SetRegView 64
    DeleteRegKey HKCU "${APP_UNINSTKEY}"
    DeleteRegKey HKCU "${APP_REGKEY}"
    DeleteRegKey HKCU "Software\Classes\Applications\${APP_EXE}"
    DeleteRegKey HKCU "Software\Classes\${VFOLIO_PROGID}"
    DeleteRegValue HKCU "Software\RegisteredApplications" "Vfolio"
    !insertmacro UNDefaultAssoc .pdf
    DeleteRegKey HKCU "Software\Classes\Vfolio"
    !insertmacro UNContextExt .pdf

    Delete "$DESKTOP\Vfolio.lnk"
    Delete "$SMPROGRAMS\Vfolio\Vfolio.lnk"
    Delete "$SMPROGRAMS\Vfolio\$(UNINSTALL_LINK).lnk"
    Delete "$SMPROGRAMS\Vfolio\README.lnk"
    RMDir "$SMPROGRAMS\Vfolio"

    Delete "$INSTDIR\vfolio.exe"
    Delete "$INSTDIR\vfolio_cli.exe"
    Delete "$INSTDIR\vfolio_pdf.pyd"
    Delete "$INSTDIR\python315.dll"
    Delete "$INSTDIR\pdfium.dll"
    Delete "$INSTDIR\vfolio.ico"
    Delete "$INSTDIR\vfolio.log"
    Delete "$INSTDIR\README.md"
    Delete "$INSTDIR\THIRD_PARTY_NOTICES.md"
    Delete "$INSTDIR\LICENSE.txt"
    Delete "$INSTDIR\LICENSE-PDFIUM.txt"
    Delete "$INSTDIR\LICENSE-VELA-APACHE2.txt"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
