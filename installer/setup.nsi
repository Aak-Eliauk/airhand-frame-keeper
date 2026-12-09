Unicode true
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor /SOLID lzma
AllowSkipFiles off
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "Sections.nsh"
!include "FileFunc.nsh"
!include "x64.nsh"
!include "WinVer.nsh"

!define PRODUCT "AirHand Frame Keeper"
!define VERSION "0.2.0"
!define APP "AirHandFrameKeeper.exe"
!define ARP "Software\Microsoft\Windows\CurrentVersion\Uninstall\AirHandFrameKeeper"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define APPROVED "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"
!define HOMEURL "https://github.com/Aak-Eliauk/airhand-frame-keeper"
Name "${PRODUCT}"
OutFile "..\build\AirHandFrameKeeper-${VERSION}-windows-x64-setup.exe"
InstallDir "$LOCALAPPDATA\Programs\AirHandFrameKeeper"
VIProductVersion "0.2.0.0"
VIAddVersionKey /LANG=1033 "ProductName" "${PRODUCT}"
VIAddVersionKey /LANG=1033 "FileDescription" "${PRODUCT} Setup"
VIAddVersionKey /LANG=1033 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Copyright (c) 2026 AirHand Frame Keeper contributors"
!define MUI_ICON "..\keeper.ico"
!define MUI_UNICON "..\keeper.ico"
!define MUI_COMPONENTSPAGE_NODESC
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"
LangString AppTitle ${LANG_ENGLISH} "Frame Keeper tray application"
LangString AppTitle ${LANG_SIMPCHINESE} "Frame Keeper 托盘程序"
LangString LoginTitle ${LANG_ENGLISH} "Start in the tray when I sign in to Windows"
LangString LoginTitle ${LANG_SIMPCHINESE} "登录 Windows 时在系统托盘待命"
LangString NeedOS ${LANG_ENGLISH} "This release requires 64-bit Windows 10 or 11."
LangString NeedOS ${LANG_SIMPCHINESE} "此版本适用于 64 位 Windows 10 或 11。"
LangString Busy ${LANG_ENGLISH} "Another Frame Keeper installation or uninstall is running."
LangString Busy ${LANG_SIMPCHINESE} "另一个 Frame Keeper 安装或卸载程序正在运行。"
LangString CloseFirst ${LANG_ENGLISH} "Exit Frame Keeper from its tray icon, then run setup again."
LangString CloseFirst ${LANG_SIMPCHINESE} "请从托盘退出 Frame Keeper，再运行安装或卸载程序。"
LangString Failed ${LANG_ENGLISH} "Setup could not update the Frame Keeper files or settings. Check the installation details."
LangString Failed ${LANG_SIMPCHINESE} "未能更新 Frame Keeper 的文件或设置。请查看安装详情。"

!macro setupContext
  SetShellVarContext current
  SetRegView 64
  StrCpy $INSTDIR "$LOCALAPPDATA\Programs\AirHandFrameKeeper"
  System::Call 'kernel32::CreateMutexW(p 0, i 0, w "Local\AirHandFrameKeeper.Setup") p.r0 ?e'
  Pop $1
  ${If} $0 P= 0
  ${OrIf} $1 = 183
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(Busy)" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
!macroend

Section "$(AppTitle)" AppFiles
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "/oname=AirHandFrameKeeper.next.exe" "..\build\${APP}"
  ClearErrors
  ExecWait '"$INSTDIR\AirHandFrameKeeper.next.exe" --prepare-upgrade' $2
  IfErrors closeFailed
  ${If} $2 != 0
  ${AndIf} $2 != 10
    Goto closeFailed
  ${EndIf}
  ; Replace on the same volume after the previous resident has exited.
  System::Call 'kernel32::MoveFileExW(w "$INSTDIR\AirHandFrameKeeper.next.exe", w "$INSTDIR\${APP}", i 9) i.r0'
  ${If} $0 = 0
    Delete "$INSTDIR\AirHandFrameKeeper.next.exe"
    ${If} $2 = 10
      Exec '"$INSTDIR\${APP}" --background'
    ${EndIf}
    Goto installFailed
  ${EndIf}
  File "/oname=LICENSE.txt" "..\LICENSE"
  ClearErrors
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "${ARP}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKCU "${ARP}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${ARP}" "Publisher" "AirHand Frame Keeper contributors"
  WriteRegStr HKCU "${ARP}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${ARP}" "DisplayIcon" "$INSTDIR\${APP},0"
  WriteRegStr HKCU "${ARP}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${ARP}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegStr HKCU "${ARP}" "URLInfoAbout" "${HOMEURL}"
  WriteRegDWORD HKCU "${ARP}" "NoModify" 1
  WriteRegDWORD HKCU "${ARP}" "NoRepair" 1
  CreateShortcut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\${APP}"
  IfErrors installFailed
  Goto done
closeFailed:
  Delete "$INSTDIR\AirHandFrameKeeper.next.exe"
  MessageBox MB_OK|MB_ICONEXCLAMATION "$(CloseFirst)" /SD IDOK
  SetErrorLevel 3
  Abort
installFailed:
  MessageBox MB_OK|MB_ICONSTOP "$(Failed)" /SD IDOK
  SetErrorLevel 4
  Abort
done:
SectionEnd

Section "$(LoginTitle)" Login
  DeleteRegValue HKCU "${APPROVED}" "AirHandFrameKeeper"
  ClearErrors
  WriteRegStr HKCU "${RUNKEY}" "AirHandFrameKeeper" '"$INSTDIR\${APP}" --background'
  IfErrors 0 +4
  MessageBox MB_OK|MB_ICONSTOP "$(Failed)" /SD IDOK
  SetErrorLevel 4
  Abort
SectionEnd

Section -Finish
  ${IfNot} ${SectionIsSelected} ${Login}
    DeleteRegValue HKCU "${RUNKEY}" "AirHandFrameKeeper"
    DeleteRegValue HKCU "${APPROVED}" "AirHandFrameKeeper"
  ${EndIf}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NOLAUNCH" $1
  ${If} ${Errors}
    Exec '"$INSTDIR\${APP}" --adopt'
  ${EndIf}
SectionEnd

Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin10}
    MessageBox MB_OK|MB_ICONSTOP "$(NeedOS)" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
  !insertmacro setupContext
  ReadRegStr $0 HKCU "${ARP}" "InstallLocation"
  ${If} $0 == $INSTDIR
    ReadRegStr $1 HKCU "${RUNKEY}" "AirHandFrameKeeper"
    ${If} $1 == ""
      !insertmacro UnselectSection ${Login}
    ${Else}
      ; Task Manager uses a REG_BINARY record. Odd state values disable the entry.
      System::Alloc 32
      Pop $2
      System::Call 'advapi32::RegGetValueW(p 0x80000001, w "${APPROVED}", w "AirHandFrameKeeper", i 0x10008, p 0, p r2, *i 32) i.r3'
      ${If} $3 = 0
        System::Call '*$2(&i1 .r3)'
        IntOp $3 $3 & 1
        ${If} $3 = 1
          !insertmacro UnselectSection ${Login}
        ${EndIf}
      ${EndIf}
      System::Free $2
    ${EndIf}
  ${EndIf}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NOSTARTUP" $1
  ${IfNot} ${Errors}
    !insertmacro UnselectSection ${Login}
  ${EndIf}
FunctionEnd

Function un.onInit
  !insertmacro setupContext
FunctionEnd

Section "Uninstall"
  IfFileExists "$INSTDIR\${APP}" 0 remove
  ClearErrors
  ExecWait '"$INSTDIR\${APP}" --quit' $0
  ${If} ${Errors}
  ${OrIf} $0 != 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(CloseFirst)" /SD IDOK
    SetErrorLevel 3
    Abort
  ${EndIf}
  ClearErrors
  Delete "$INSTDIR\${APP}"
  IfErrors 0 remove
  MessageBox MB_OK|MB_ICONSTOP "$(Failed)" /SD IDOK
  SetErrorLevel 4
  Abort
remove:
  DeleteRegValue HKCU "${RUNKEY}" "AirHandFrameKeeper"
  DeleteRegValue HKCU "${APPROVED}" "AirHandFrameKeeper"
  Delete "$SMPROGRAMS\${PRODUCT}.lnk"
  Delete "$INSTDIR\AirHandFrameKeeper.ini"
  Delete "$INSTDIR\AirHandFrameKeeper.next.exe"
  Delete "$INSTDIR\LICENSE.txt"
  ClearErrors
  Delete "$INSTDIR\AirHandFrameKeeper.update.exe"
  IfFileExists "$INSTDIR\AirHandFrameKeeper.update.exe" cleanupFailed
  IfFileExists "$INSTDIR\AirHandFrameKeeper.ini" cleanupFailed
  IfFileExists "$INSTDIR\AirHandFrameKeeper.next.exe" cleanupFailed
  IfFileExists "$INSTDIR\LICENSE.txt" cleanupFailed
  IfFileExists "$SMPROGRAMS\${PRODUCT}.lnk" cleanupFailed
  ClearErrors
  ReadRegStr $0 HKCU "${RUNKEY}" "AirHandFrameKeeper"
  IfErrors +2 0
  Goto cleanupFailed
  Delete "$INSTDIR\Uninstall.exe"
  IfFileExists "$INSTDIR\Uninstall.exe" cleanupFailed
  DeleteRegKey HKCU "${ARP}"
  RMDir "$INSTDIR"
  Goto finishUninstall
cleanupFailed:
  MessageBox MB_OK|MB_ICONSTOP "$(Failed)" /SD IDOK
  SetErrorLevel 4
  Abort
finishUninstall:
SectionEnd
