; MachoLike v1.0.1 installer (per user, no administrator rights)
Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "StrFunc.nsh"
${StrStr}
${UnStrStr}

Name "MachoLike"
OutFile "MachoLike-v1.0.1-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\MachoLike"
InstallDirRegKey HKCU "Software\MachoLike\Install" "Dir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "MachoLike v1.0.1 - Arizon Software"
VIProductVersion "1.0.1.0"
VIAddVersionKey "ProductName" "MachoLike"
VIAddVersionKey "FileDescription" "MachoLike Setup"
VIAddVersionKey "FileVersion" "v1.0.1"
VIAddVersionKey "CompanyName" "Arizon Software"
VIAddVersionKey "LegalCopyright" "(c) 2026 Arizon Software. MIT license. Based on FluidWin by Clooudy."

!define MUI_ICON "..\src\icona.ico"
!define MUI_UNICON "..\src\icona.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "MachoLike v1.0.1"
!define MUI_WELCOMEPAGE_TEXT "A macOS-style desktop for Windows 11: dock, notch, menu bar and smooth animations.$\r$\n$\r$\nMachoLike includes everything from FluidWin. If FluidWin is running, MachoLike will offer to close it.$\r$\n$\r$\nBy Arizon Software. Stable release. Click Next to continue."
!define MUI_FINISHPAGE_RUN "$INSTDIR\MachoLike.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start MachoLike now"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README.txt"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; Closes a running MachoLike with its normal exit (it puts the Windows taskbar back), never forced.
!macro CloseMachoLike UN SS
Function ${UN}CloseMachoLike
  StrCpy $1 0
  loop:
    nsExec::ExecToStack 'tasklist /fi "imagename eq MachoLike.exe" /nh'
    Pop $0
    Pop $0
    ${${SS}} $2 $0 "MachoLike.exe"
    ${If} $2 == ""
      Return
    ${EndIf}
    ${If} $1 == 0
      DetailPrint "Closing MachoLike..."
      nsExec::Exec 'taskkill /im MachoLike.exe'
    ${EndIf}
    IntOp $1 $1 + 1
    ${If} $1 > 20
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "MachoLike is still running. Quit it from its menu (MachoLike > Quit MachoLike), then click Retry." IDRETRY retry
      Abort
      retry:
      StrCpy $1 0
    ${EndIf}
    Sleep 500
    Goto loop
FunctionEnd
!macroend
!insertmacro CloseMachoLike "" "StrStr"
!insertmacro CloseMachoLike "un." "UnStrStr"

Section "MachoLike (required)" SecMain
  SectionIn RO
  Call CloseMachoLike
  SetOutPath "$INSTDIR"
  File "MachoLike.exe"
  File "README.txt"
  File /oname=LICENSE.txt "..\LICENSE"
  WriteRegStr HKCU "Software\MachoLike\Install" "Dir" "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall MachoLike.exe"
  CreateDirectory "$SMPROGRAMS\MachoLike"
  Delete "$SMPROGRAMS\MachoLike\MachoLike.lnk"
  CreateShortcut "$SMPROGRAMS\MachoLike\MachoLike.lnk" "$INSTDIR\MachoLike.exe" "" "$INSTDIR\MachoLike.exe" 0
  CreateShortcut "$SMPROGRAMS\MachoLike\Uninstall MachoLike.lnk" "$INSTDIR\Uninstall MachoLike.exe"
  !define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\MachoLike"
  WriteRegStr HKCU "${UNKEY}" "DisplayName" "MachoLike"
  WriteRegStr HKCU "${UNKEY}" "DisplayVersion" "v1.0.1"
  WriteRegStr HKCU "${UNKEY}" "Publisher" "Arizon Software"
  WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\MachoLike.exe"
  WriteRegStr HKCU "${UNKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall MachoLike.exe"'
  WriteRegDWORD HKCU "${UNKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNKEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNKEY}" "EstimatedSize" 10400
  ; the old version at the same path had FluidWin's icon: Windows keeps it in its icon cache. Refresh it
  nsExec::Exec '"$SYSDIR\ie4uinit.exe" -show'
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section "Start with Windows" SecStart
  ; a scheduled task "at sign-in" (starts right away, before the Windows taskbar shows); falls back to the Run key
  ExecWait '"$INSTDIR\MachoLike.exe" --avvio-on'
SectionEnd

Section "Desktop shortcut" SecDesk
  Delete "$DESKTOP\MachoLike.lnk"
  CreateShortcut "$DESKTOP\MachoLike.lnk" "$INSTDIR\MachoLike.exe" "" "$INSTDIR\MachoLike.exe" 0
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "The MachoLike app."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStart} "Open MachoLike as soon as you sign in (before the Windows taskbar shows). You can change this later in MachoLike's settings."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesk} "Put a MachoLike shortcut on the desktop."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  Call un.CloseMachoLike
  ; put Windows back exactly as it was: taskbar, Snap, cursors, reserved screen space, notification banners,
  ; autostart and MachoLike's own settings
  IfFileExists "$INSTDIR\MachoLike.exe" 0 +2
    ExecWait '"$INSTDIR\MachoLike.exe" --pulisci'
  RMDir /r "$LOCALAPPDATA\MachoLike"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "MachoLike"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run" "MachoLike"
  Delete "$INSTDIR\MachoLike.exe"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\Uninstall MachoLike.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\MachoLike\MachoLike.lnk"
  Delete "$SMPROGRAMS\MachoLike\Uninstall MachoLike.lnk"
  RMDir "$SMPROGRAMS\MachoLike"
  Delete "$DESKTOP\MachoLike.lnk"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MachoLike"
  MessageBox MB_YESNO|MB_ICONQUESTION "Also remove MachoLike's settings?" /SD IDNO IDNO keep
    DeleteRegKey HKCU "Software\MachoLike"
  keep:
SectionEnd
