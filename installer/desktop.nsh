!include "Win\COM.nsh"
Var DesktopTarget
Var DesktopDir
Var DesktopPeer
Var DesktopWanted
Var DesktopProblem
Var PreviousDesktop

; Read the Shell Link without resolving or launching it. Preserve unrelated
; same-named desktop items during installation, migration and uninstall.
!macro desktopFunctions prefix
Function ${prefix}ReadDesktop
  StrCpy $DesktopTarget ""
  IfFileExists "$DESKTOP\${PRODUCT}.lnk" 0 done
  StrCpy $DesktopTarget "?"
  Push $0
  Push $1
  Push $2
  Push $3
  !insertmacro ComHlpr_CreateInProcInstance ${CLSID_ShellLink} ${IID_IShellLink} r0 ""
  ${If} $0 P<> 0
    ${IUnknown::QueryInterface} $0 '("${IID_IPersistFile}",.r1)'
    ${If} $1 P<> 0
      ${IPersistFile::Load} $1 '("$DESKTOP\${PRODUCT}.lnk",0).r2'
      ${If} $2 = 0
        ${IShellLink::GetPath} $0 '(.r3,${NSIS_MAX_STRLEN},0,4).r2'
        ${If} $2 = 0
        ${AndIf} $3 != ""
          StrCpy $DesktopTarget $3
        ${EndIf}
      ${EndIf}
      ${IUnknown::Release} $1 ""
    ${EndIf}
    ${IUnknown::Release} $0 ""
  ${EndIf}
  Pop $3
  Pop $2
  Pop $1
  Pop $0
done:
FunctionEnd

Function ${prefix}SyncDesktop
  StrCpy $DesktopProblem ""
  Call ${prefix}ReadDesktop
  ${If} $DesktopTarget != ""
  ${AndIf} $DesktopTarget != "$DesktopDir\${APP}"
  ${AndIf} $DesktopTarget != "$DesktopPeer\${APP}"
    ${If} $DesktopWanted == 1
      StrCpy $DesktopProblem "$(DesktopConflict)"
    ${EndIf}
    Return
  ${EndIf}
  ClearErrors
  ${If} $DesktopWanted == 1
    StrCmp $DesktopTarget "$DesktopDir\${APP}" done
    CreateShortcut "$DESKTOP\${PRODUCT}.lnk" "$DesktopDir\${APP}"
  ${ElseIf} $DesktopTarget != ""
    Delete "$DESKTOP\${PRODUCT}.lnk"
  ${EndIf}
  ${If} ${Errors}
    StrCpy $DesktopProblem "$(DesktopFailure)"
  ${EndIf}
done:
FunctionEnd
!macroend
!insertmacro desktopFunctions ""
!insertmacro desktopFunctions "un."
