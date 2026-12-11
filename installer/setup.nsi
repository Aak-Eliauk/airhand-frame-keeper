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
!define VERSION "0.5.0-preview.4"
!define APP "AirHandFrameKeeper.exe"
!define ARP "Software\Microsoft\Windows\CurrentVersion\Uninstall\AirHandFrameKeeper"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
!define APPROVED "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run"
!define HOMEURL "https://github.com/Aak-Eliauk/airhand-frame-keeper"
Name "${PRODUCT} ${VERSION}"
OutFile "..\build\AirHandFrameKeeper-${VERSION}-windows-x64-setup.exe"
; An empty default lets .onInit distinguish an explicit /D= from an ordinary upgrade.
InstallDir ""
VIProductVersion "0.5.0.4"
VIAddVersionKey /LANG=1033 "ProductName" "${PRODUCT}"
VIAddVersionKey /LANG=1033 "FileDescription" "${PRODUCT} Setup"
VIAddVersionKey /LANG=1033 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Copyright (c) 2026 AirHand Frame Keeper contributors"
!define MUI_ICON "..\keeper.ico"
!define MUI_UNICON "..\keeper.ico"
!define MUI_COMPONENTSPAGE_NODESC
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE DirectoryLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"
LangString AppTitle ${LANG_ENGLISH} "Frame Keeper application"
LangString AppTitle ${LANG_SIMPCHINESE} "Frame Keeper 应用程序"
LangString DesktopTitle ${LANG_ENGLISH} "Create a desktop shortcut"
LangString DesktopTitle ${LANG_SIMPCHINESE} "创建桌面快捷方式"
LangString DesktopConflict ${LANG_ENGLISH} "A different desktop item has the same name. Rename it or clear the desktop shortcut option."
LangString DesktopConflict ${LANG_SIMPCHINESE} "桌面已有其他同名文件。请重命名该文件，或取消勾选桌面快捷方式。"
LangString DesktopFailure ${LANG_ENGLISH} "Unable to update the Frame Keeper desktop shortcut."
LangString DesktopFailure ${LANG_SIMPCHINESE} "无法更新 Frame Keeper 的桌面快捷方式。"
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
LangString InvalidFolder ${LANG_ENGLISH} "Choose a writable folder using an absolute path with a directory below the drive root."
LangString InvalidFolder ${LANG_SIMPCHINESE} "请选择当前账户可写的文件夹，并使用包含子目录的完整路径。"
LangString OccupiedFolder ${LANG_ENGLISH} "This folder already contains files with the same names as Frame Keeper's installation files. Choose another folder."
LangString OccupiedFolder ${LANG_SIMPCHINESE} "该目录已有与安装文件同名的文件。请选择其他文件夹。"
LangString MoveFailed ${LANG_ENGLISH} "Setup could not finish moving Frame Keeper. Close any programs using its files and run setup again."
LangString MoveFailed ${LANG_SIMPCHINESE} "未能完成 Frame Keeper 的目录迁移。请关闭占用其文件的程序后重新运行安装包。"
LangString WrongUninstaller ${LANG_ENGLISH} "Open the uninstaller in the registered installation folder or use Windows Installed apps."
LangString WrongUninstaller ${LANG_SIMPCHINESE} "请从当前安装目录或 Windows 的“已安装的应用”运行卸载程序。"
!include "desktop.nsh"
!include "paths.nsh"

!macro setupContext
  SetShellVarContext current
  SetRegView 64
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
  Call CheckDesktopChoice
  Call CheckDestination
  ${If} $PathProblem != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$PathProblem" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
  ClearErrors
  SetOutPath "$INSTDIR"
  IfErrors installFailed
  GetTempFileName $0 "$INSTDIR"
  IfErrors notWritable
  Delete "$0"
  IfErrors notWritable
  ${If} $OldDir != ""
  ${AndIf} $OldDir != $INSTDIR
    Call BeginMove
  ${EndIf}
  File "/oname=AirHandFrameKeeper.next.exe" "..\build\${APP}"
  ClearErrors
  ${If} $OldDir != ""
  ${AndIf} $OldDir != $INSTDIR
    ExecWait '"$OldDir\${APP}" --prepare-upgrade' $2
  ${Else}
    ExecWait '"$INSTDIR\AirHandFrameKeeper.next.exe" --prepare-upgrade' $2
  ${EndIf}
  IfErrors closeFailed
  ${If} $2 != 0
  ${AndIf} $2 != 10
    Goto closeFailed
  ${EndIf}
  ${If} $2 = 10
    StrCpy $RestartOld "$OldDir"
  ${EndIf}
  ${If} $OldDir != ""
  ${AndIf} $OldDir != $INSTDIR
  ${AndIf} ${FileExists} "$OldDir\AirHandFrameKeeper.ini"
    System::Call 'kernel32::CopyFileW(w "$OldDir\AirHandFrameKeeper.ini", w "$INSTDIR\AirHandFrameKeeper.ini", i 1) i.r0'
    StrCmp $0 0 installFailed
  ${EndIf}
  ; Replace on the same volume after the previous resident has exited.
  System::Call 'kernel32::MoveFileExW(w "$INSTDIR\AirHandFrameKeeper.next.exe", w "$INSTDIR\${APP}", i 9) i.r0'
  ${If} $0 = 0
    Delete "$INSTDIR\AirHandFrameKeeper.next.exe"
    Goto installFailed
  ${EndIf}
  File "/oname=LICENSE.txt" "..\LICENSE"
  ClearErrors
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "${ARP}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKCU "${ARP}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${ARP}" "Publisher" "AirHand Frame Keeper contributors"
  !insertmacro writePaths "$INSTDIR"
  WriteRegStr HKCU "${ARP}" "URLInfoAbout" "${HOMEURL}"
  WriteRegDWORD HKCU "${ARP}" "NoModify" 1
  WriteRegDWORD HKCU "${ARP}" "NoRepair" 1
  IfErrors installFailed
  Goto done
closeFailed:
  Delete "$INSTDIR\AirHandFrameKeeper.next.exe"
  MessageBox MB_OK|MB_ICONEXCLAMATION "$(CloseFirst)" /SD IDOK
  SetErrorLevel 3
  Abort
notWritable:
  MessageBox MB_OK|MB_ICONSTOP "$(InvalidFolder)" /SD IDOK
  SetErrorLevel 4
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

Section "$(DesktopTitle)" Desktop
  ; The finish section applies both the checked and unchecked choices.
SectionEnd

Section -Finish
  ${IfNot} ${SectionIsSelected} ${Login}
    DeleteRegValue HKCU "${RUNKEY}" "AirHandFrameKeeper"
    DeleteRegValue HKCU "${APPROVED}" "AirHandFrameKeeper"
  ${EndIf}
  StrCpy $DesktopDir "$INSTDIR"
  StrCpy $DesktopPeer "$OldDir"
  StrCpy $DesktopWanted 0
  ${If} ${SectionIsSelected} ${Desktop}
    StrCpy $DesktopWanted 1
  ${EndIf}
  Call SyncDesktop
  ${If} $DesktopProblem != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$DesktopProblem" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
  ClearErrors
  WriteRegStr HKCU "${ARP}" "InstallLocation" "$INSTDIR"
  ${If} ${Errors}
    MessageBox MB_OK|MB_ICONSTOP "$(Failed)" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
  StrCpy $RestartOld ""
  Call RecoverMove
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NOLAUNCH" $1
  ${If} ${Errors}
    ${If} ${Silent}
      Exec '"$INSTDIR\${APP}" --adopt'
    ${Else}
      Exec '"$INSTDIR\${APP}" --adopt-show'
    ${EndIf}
  ${EndIf}
  ${If} $PathProblem != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$PathProblem" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
SectionEnd

Function CheckDesktopChoice
  ${If} ${SectionIsSelected} ${Desktop}
    Call ReadDesktop
    ${If} $DesktopTarget != ""
    ${AndIf} $DesktopTarget != "$OldDir\${APP}"
    ${AndIf} $DesktopTarget != "$INSTDIR\${APP}"
      MessageBox MB_OK|MB_ICONEXCLAMATION "$(DesktopConflict)" /SD IDOK
      SetErrorLevel 4
      Abort
    ${EndIf}
  ${EndIf}
FunctionEnd

Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin10}
    MessageBox MB_OK|MB_ICONSTOP "$(NeedOS)" /SD IDOK
    SetErrorLevel 2
    Abort
  ${EndIf}
  !insertmacro setupContext
  Call RecoverMove
  ${If} $PathProblem != ""
    MessageBox MB_OK|MB_ICONSTOP "$PathProblem" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
  ReadRegStr $OldDir HKCU "${ARP}" "InstallLocation"
  ${If} $INSTDIR == ""
    StrCpy $INSTDIR "$OldDir"
    ${If} $INSTDIR == ""
      StrCpy $INSTDIR "$LOCALAPPDATA\Programs\AirHandFrameKeeper"
    ${EndIf}
  ${EndIf}
  ${If} $OldDir != ""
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
  StrCpy $PreviousLogin 0
  ${If} ${SectionIsSelected} ${Login}
    StrCpy $PreviousLogin 1
  ${EndIf}
  Call ReadDesktop
  StrCpy $PreviousDesktop 0
  ${If} $OldDir != ""
  ${AndIf} $DesktopTarget == "$OldDir\${APP}"
    StrCpy $PreviousDesktop 1
  ${ElseIf} $OldDir != ""
  ${OrIf} $DesktopTarget != ""
    !insertmacro UnselectSection ${Desktop}
  ${EndIf}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NOSTARTUP" $1
  ${IfNot} ${Errors}
    !insertmacro UnselectSection ${Login}
  ${EndIf}
  ClearErrors
  ${GetOptions} $0 "/DESKTOP" $1
  ${IfNot} ${Errors}
    !insertmacro SelectSection ${Desktop}
  ${EndIf}
  ClearErrors
  ${GetOptions} $0 "/NODESKTOP" $1
  ${IfNot} ${Errors}
    !insertmacro UnselectSection ${Desktop}
  ${EndIf}
FunctionEnd

Function .onInstFailed
  SetOutPath "$TEMP"
  Call RecoverMove
  ${If} $RestartOld != ""
    Exec '"$RestartOld\${APP}" --background'
  ${EndIf}
FunctionEnd

Function un.onInit
  !insertmacro setupContext
  ReadRegStr $OldDir HKCU "${ARP}" "InstallLocation"
  GetFullPathName $INSTDIR "$INSTDIR"
  ${If} $OldDir != $INSTDIR
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(WrongUninstaller)" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
  Call un.RecoverMove
  ${If} $PathProblem != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$PathProblem" /SD IDOK
    SetErrorLevel 4
    Abort
  ${EndIf}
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
  StrCpy $DesktopDir "$INSTDIR"
  StrCpy $DesktopPeer "$INSTDIR"
  StrCpy $DesktopWanted 0
  Call un.SyncDesktop
  StrCmp $DesktopProblem "" +2
    Goto cleanupFailed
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
