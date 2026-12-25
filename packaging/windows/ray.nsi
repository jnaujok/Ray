; The Windows installer for Ray (1.0.0-rc3), built with NSIS by the release workflow:
;
;   makensis /DVERSION=1.0.0-rc3 /DSRC=dist\ray-1.0.0-rc3-windows-x86_64 /DOUT=ray-1.0.0-rc3-windows-x86_64-setup.exe packaging\windows\ray.nsi
;
; SRC is the release's Windows folder (raythrower.exe, rayengine.exe, ray-editor.exe, the scenes,
; the guides and the license files). It installs them under Program Files\Ray, for all users,
; with Start menu shortcuts (the editor, a command prompt with Ray on its PATH, the guides) and an
; uninstaller listed in Settings > Apps. It changes no system PATH: the command prompt shortcut
; sets it for its own window.
;
; It also registers the standing engine (rayengine --serve) as a Windows service (1.6.2), switched
; off until someone enables it (rayengine/README.md), and keeps its settings through an upgrade.
; The farm key the service asks masters for (1.7.0) is made in ProgramData\Ray, unless there is one:
; only the system, administrators and the service's account can read it.

Unicode true
SetCompressor /SOLID lzma

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef SRC
  !error "Give the folder to install with /DSRC=..."
!endif
!ifndef OUT
  !define OUT "ray-${VERSION}-windows-x86_64-setup.exe"
!endif

; SIGN (1.0.0) is a command that signs one file in place, given its path: tools/sign_windows_release.sh
; passes it on pico-dev, so the installer and the uninstaller it writes are signed as they are made.
!ifdef SIGN
  !finalize '"${SIGN}" "%1"' = 0
  !uninstfinalize '"${SIGN}" "%1"' = 0
!endif

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Ray"

!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

Name "Ray ${VERSION}"
OutFile "${OUT}"
InstallDir "$PROGRAMFILES64\Ray"
InstallDirRegKey HKLM "Software\Ray" "InstallDir"
RequestExecutionLevel admin
BrandingText "Ray ${VERSION}"

!define MUI_ICON "${__FILEDIR__}\..\..\editor\gui\ray.ico"
!define MUI_UNICON "${__FILEDIR__}\..\..\editor\gui\ray.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\ray-editor.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start Ray Editor"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${SRC}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "Ray needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section "Ray" SecRay
  SectionIn RO
  SetShellVarContext all

  ; The standing engine's program can't be replaced while its service runs: $R1 is 0 if it did.
  nsExec::Exec '"$SYSDIR\net.exe" stop rayengine'
  Pop $R1

  SetOutPath "$INSTDIR"
  File /r "${SRC}\*.*"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  ; A batch file the command prompt shortcut runs: Ray on the window's PATH, in the user's own
  ; folder.
  FileOpen $0 "$INSTDIR\ray-prompt.cmd" w
  FileWrite $0 "@echo off$\r$\nset PATH=%~dp0;%PATH%$\r$\ncd /d %USERPROFILE%$\r$\necho Ray ${VERSION}: raythrower, rayengine and ray-editor are on this window's PATH.$\r$\necho The sample scenes are in $\"%~dp0scenes$\".$\r$\n"
  FileClose $0

  CreateDirectory "$SMPROGRAMS\Ray"
  CreateShortcut "$SMPROGRAMS\Ray\Ray Editor.lnk" "$INSTDIR\ray-editor.exe" "" "$INSTDIR\ray-editor.exe" 0
  CreateShortcut "$SMPROGRAMS\Ray\Ray Command Prompt.lnk" "$SYSDIR\cmd.exe" '/k "$INSTDIR\ray-prompt.cmd"' "$INSTDIR\ray-editor.exe" 0
  CreateShortcut "$SMPROGRAMS\Ray\Ray Sample Scenes.lnk" "$INSTDIR\scenes"
  CreateShortcut "$SMPROGRAMS\Ray\Ray User Guides.lnk" "$INSTDIR\guide\README.md"
  CreateShortcut "$SMPROGRAMS\Ray\Uninstall Ray.lnk" "$INSTDIR\uninstall.exe"

  ; The farm key, the service's to read (*S-1-5-19 is LocalService) once it is made.
  ${IfNot} ${FileExists} "$APPDATA\Ray\farm.key"
    nsExec::ExecToLog '"$INSTDIR\rayengine.exe" --make-key "$APPDATA\Ray\farm.key"'
    Pop $0
    nsExec::Exec '"$SYSDIR\icacls.exe" "$APPDATA\Ray\farm.key" /grant *S-1-5-19:R'
    Pop $0
  ${EndIf}

  ; The service, unless it is there from before; with the rights of the least account.
  nsExec::Exec '"$SYSDIR\sc.exe" query rayengine'
  Pop $0
  ${If} $0 != 0
    nsExec::ExecToLog '"$SYSDIR\sc.exe" create rayengine binPath= "\"$INSTDIR\rayengine.exe\" --serve --service" start= disabled obj= "NT AUTHORITY\LocalService" DisplayName= "Ray render engine"'
    Pop $0
    nsExec::Exec '"$SYSDIR\sc.exe" description rayengine "Renders for raythrower --farm on the local network. It takes work from machines that hold the farm key in ProgramData\Ray\farm.key."'
    Pop $0
  ${ElseIf} $R1 == 0
    nsExec::Exec '"$SYSDIR\net.exe" start rayengine'
    Pop $0
  ${EndIf}

  WriteRegStr HKLM "Software\Ray" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "Ray"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "Publisher" "Jeffrey R. Naujok"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/jnaujok/Ray"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\ray-editor.exe"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  nsExec::Exec '"$SYSDIR\net.exe" stop rayengine'
  Pop $0
  nsExec::Exec '"$SYSDIR\sc.exe" delete rayengine'
  Pop $0
  ; The firewall rule rayengine/README.md has someone who enables the service add.
  nsExec::Exec '"$SYSDIR\netsh.exe" advfirewall firewall delete rule name="Ray render engine"'
  Pop $0
  Delete "$APPDATA\Ray\rayengine.log"
  Delete "$APPDATA\Ray\rayengine.log.old"
  Delete "$APPDATA\Ray\farm.key"
  RMDir "$APPDATA\Ray"
  Delete "$SMPROGRAMS\Ray\*.lnk"
  RMDir "$SMPROGRAMS\Ray"
  ; Only what the installer put there: the folders it made and the files it wrote, so anything
  ; of the user's own in the folder stays.
  RMDir /r "$INSTDIR\scenes"
  RMDir /r "$INSTDIR\guide"
  Delete "$INSTDIR\raythrower.exe"
  Delete "$INSTDIR\rayengine.exe"
  Delete "$INSTDIR\ray-editor.exe"
  Delete "$INSTDIR\*.dll"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\NOTICE"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\CHANGELOG.md"
  Delete "$INSTDIR\ray-prompt.cmd"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINSTALL_KEY}"
  DeleteRegKey HKLM "Software\Ray"
SectionEnd
