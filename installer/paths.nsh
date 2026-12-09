; InstallLocation is the commit point for a move. The previous copy stays intact
; until the new files, preferences, shortcut and startup choice are in place.
!define MOVEFILE "AirHandFrameKeeper.move.ini"
Var OldDir
Var PreviousLogin
Var RestartOld
Var MoveFrom
Var MoveTo
Var ActiveDir
Var RetireDir
Var PathProblem

!macro ownedFiles operation
  !insertmacro ${operation} "Uninstall.exe"
  !insertmacro ${operation} "${APP}"
  !insertmacro ${operation} "AirHandFrameKeeper.ini"
  !insertmacro ${operation} "AirHandFrameKeeper.next.exe"
  !insertmacro ${operation} "AirHandFrameKeeper.update.exe"
  !insertmacro ${operation} "LICENSE.txt"
!macroend
!macro rejectCollision name
  IfFileExists "$INSTDIR\${name}" occupied
!macroend

Function CheckDestination
  StrCpy $PathProblem ""
  System::Call 'shlwapi::PathIsRelativeW(w "$INSTDIR") i.r0'
  StrCmp $0 0 +2
    Goto invalid
  ; Unlike the NSIS GetFullPathName instruction, the Win32 API accepts a folder
  ; that will be created by setup. Normalize before comparing or journaling it.
  System::Call 'kernel32::GetFullPathNameW(w "$INSTDIR", i ${NSIS_MAX_STRLEN}, w .r1, p 0) i.r0'
  ${If} $0 = 0
  ${OrIf} $0 >= ${NSIS_MAX_STRLEN}
    Goto invalid
  ${EndIf}
  StrCpy $INSTDIR "$1"
  System::Call 'shlwapi::PathIsRootW(w "$INSTDIR") i.r0'
  StrCmp $0 0 +2
    Goto invalid
  StrCmp $INSTDIR "" invalid
  StrCpy $0 "$INSTDIR" 1 -1
  ${If} $0 == "\"
    StrCpy $INSTDIR "$INSTDIR" -1
  ${EndIf}
  StrCmp $INSTDIR $OldDir done
  !insertmacro ownedFiles rejectCollision
  IfFileExists "$INSTDIR\${MOVEFILE}" occupied
  Goto done
invalid:
  StrCpy $PathProblem "$(InvalidFolder)"
  Return
occupied:
  StrCpy $PathProblem "$(OccupiedFolder)"
done:
FunctionEnd

Function DirectoryLeave
  Call CheckDestination
  ${If} $PathProblem != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$PathProblem"
    Abort
  ${EndIf}
FunctionEnd

!macro writePaths dir
  WriteRegStr HKCU "${ARP}" "DisplayIcon" '"${dir}\${APP}",0'
  WriteRegStr HKCU "${ARP}" "UninstallString" '"${dir}\Uninstall.exe"'
  WriteRegStr HKCU "${ARP}" "QuietUninstallString" '"${dir}\Uninstall.exe" /S'
  CreateShortcut "$SMPROGRAMS\${PRODUCT}.lnk" "${dir}\${APP}"
!macroend

Function BeginMove
  IfFileExists "$OldDir\${MOVEFILE}" failed
  IfFileExists "$OldDir\${APP}" +2
    Goto failed
  ReadRegStr $0 HKCU "${ARP}" "UninstallString"
  StrCmp $0 '"$OldDir\Uninstall.exe"' +2
    Goto failed
  ReadRegStr $1 HKCU "${ARP}" "DisplayVersion"
  ClearErrors
  ; Reserve both paths before creating markers. No payload is staged until both
  ; markers exist, so an interruption during preparation only needs marker cleanup.
  WriteRegStr HKCU "${ARP}" "MoveTo" "$INSTDIR"
  WriteRegStr HKCU "${ARP}" "MoveFrom" "$OldDir"
  IfErrors cancelMove
  WriteINIStr "$OldDir\${MOVEFILE}" "move" "version" "$1"
  WriteINIStr "$OldDir\${MOVEFILE}" "move" "login" "$PreviousLogin"
  WriteINIStr "$OldDir\${MOVEFILE}" "move" "desktop" "$PreviousDesktop"
  WriteINIStr "$OldDir\${MOVEFILE}" "move" "to" "$INSTDIR"
  IfErrors cancelMove
  WriteINIStr "$INSTDIR\${MOVEFILE}" "move" "from" "$OldDir"
  IfErrors cancelMove
  Return
cancelMove:
  Delete "$OldDir\${MOVEFILE}"
  Delete "$INSTDIR\${MOVEFILE}"
  DeleteRegValue HKCU "${ARP}" "MoveFrom"
  DeleteRegValue HKCU "${ARP}" "MoveTo"
  RMDir "$INSTDIR"
failed:
  MessageBox MB_OK|MB_ICONSTOP "$(MoveFailed)" /SD IDOK
  SetErrorLevel 4
  Abort
FunctionEnd

!macro retireFile name
  ; On retry, leave any new file the user put under an already retired name.
  ReadINIStr $0 "$RetireDir\${MOVEFILE}" "removed" "${name}"
  ${If} $0 != 1
    Delete "$RetireDir\${name}"
    ${If} ${FileExists} "$RetireDir\${name}"
      StrCpy $PathProblem "$(MoveFailed)"
    ${Else}
      WriteINIStr "$RetireDir\${MOVEFILE}" "removed" "${name}" 1
    ${EndIf}
  ${EndIf}
!macroend

!macro recoverFunction prefix
Function ${prefix}RecoverMove
  StrCpy $PathProblem ""
  ReadRegStr $MoveFrom HKCU "${ARP}" "MoveFrom"
  ReadRegStr $MoveTo HKCU "${ARP}" "MoveTo"
  StrCmp $MoveTo "" done
  StrCmp $MoveFrom "" finish
  StrCmp $MoveFrom $MoveTo invalid
  ReadRegStr $ActiveDir HKCU "${ARP}" "InstallLocation"
  ${If} $ActiveDir != $MoveFrom
  ${AndIf} $ActiveDir != $MoveTo
    Goto invalid
  ${EndIf}
  ReadINIStr $1 "$MoveFrom\${MOVEFILE}" "move" "to"
  ${If} $1 != ""
  ${AndIf} $1 != $MoveTo
    Goto invalid
  ${EndIf}
  ReadINIStr $0 "$MoveTo\${MOVEFILE}" "move" "from"
  ${If} $0 == ""
    ; Before staging, or after the payload has already been retired.
    ${If} $ActiveDir == $MoveFrom
      Goto markers
    ${EndIf}
    IfFileExists "$MoveFrom\${MOVEFILE}" 0 markers
    ReadINIStr $1 "$MoveFrom\${MOVEFILE}" "move" "cleaned"
    StrCmp $1 1 markers invalid
  ${EndIf}
  StrCmp $0 $MoveFrom 0 invalid
  StrCmp $1 $MoveTo 0 invalid
  ${If} $ActiveDir == $MoveFrom
    StrCpy $RetireDir $MoveTo
    ReadINIStr $0 "$MoveFrom\${MOVEFILE}" "move" "version"
    ReadINIStr $1 "$MoveFrom\${MOVEFILE}" "move" "login"
    ClearErrors
    !insertmacro writePaths "$MoveFrom"
    WriteRegStr HKCU "${ARP}" "DisplayVersion" "$0"
    IfErrors invalid
    ${If} $1 == 1
      WriteRegStr HKCU "${RUNKEY}" "AirHandFrameKeeper" '"$MoveFrom\${APP}" --background'
      IfErrors invalid
    ${Else}
      DeleteRegValue HKCU "${RUNKEY}" "AirHandFrameKeeper"
    ${EndIf}
    ReadINIStr $DesktopWanted "$MoveFrom\${MOVEFILE}" "move" "desktop"
    ${If} $DesktopWanted != ""
      StrCpy $DesktopDir "$MoveFrom"
      StrCpy $DesktopPeer "$MoveTo"
      Call ${prefix}SyncDesktop
      StrCmp $DesktopProblem "" 0 invalid
    ${EndIf}
  ${ElseIf} $ActiveDir == $MoveTo
    StrCpy $RetireDir $MoveFrom
  ${Else}
    Goto invalid
  ${EndIf}
  !insertmacro ownedFiles retireFile
  StrCmp $PathProblem "" +2
    Return
  ClearErrors
  WriteINIStr "$MoveFrom\${MOVEFILE}" "move" "cleaned" 1
  IfErrors invalid
markers:
  Delete "$MoveTo\${MOVEFILE}"
  IfFileExists "$MoveTo\${MOVEFILE}" invalid
  Delete "$MoveFrom\${MOVEFILE}"
  IfFileExists "$MoveFrom\${MOVEFILE}" invalid
  ${If} $ActiveDir == $MoveFrom
    RMDir "$MoveTo"
  ${Else}
    RMDir "$MoveFrom"
  ${EndIf}
finish:
  DeleteRegValue HKCU "${ARP}" "MoveFrom"
  DeleteRegValue HKCU "${ARP}" "MoveTo"
done:
  Return
invalid:
  StrCpy $PathProblem "$(MoveFailed)"
FunctionEnd
!macroend
!insertmacro recoverFunction ""
!insertmacro recoverFunction "un."
