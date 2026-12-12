; Instalador do AutoMix Underground (NSIS 3)
; makensis -DVERSION=0.2.0 -DBUNDLE_DLL=<caminho do .vst3 interno> installer/AutoMix.nsi

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

!ifndef VERSION
  !define VERSION "0.2.0"
!endif
!ifndef BUNDLE_DLL
  !define BUNDLE_DLL "..\build-win\AutoMixUnderground_artefacts\Release\VST3\AutoMix Underground.vst3\Contents\x86_64-win\AutoMix Underground.vst3"
!endif
!ifndef OUTFILE
  !define OUTFILE "AutoMix-Underground-${VERSION}-Instalador.exe"
!endif

!define NAME "AutoMix Underground"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\AutoMixUnderground"

Name "${NAME} ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\${NAME}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "${NAME} ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1046 "ProductName" "${NAME}"
VIAddVersionKey /LANG=1046 "FileDescription" "Instalador do ${NAME}"
VIAddVersionKey /LANG=1046 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1046 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1046 "LegalCopyright" "Joao Lorena"

!define MUI_ICON "automix.ico"
!define MUI_UNICON "automix.ico"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP "header.bmp"
!define MUI_HEADERIMAGE_RIGHT
!define MUI_WELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "welcome.bmp"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "AutoMix Underground ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "Mixagem e masterização automática para o FL Studio (VST3), feita para rap/trap experimental.$\r$\n$\r$\nO plugin vai para a pasta padrão de VST3 do Windows:$\r$\nC:\Program Files\Common Files\VST3$\r$\n$\r$\nFeche o FL Studio antes de continuar."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "Pronto!"
!define MUI_FINISHPAGE_TEXT "O AutoMix Underground foi instalado.$\r$\n$\r$\nNo FL Studio: Options > Manage plugins > Find installed plugins, e depois escolha AutoMix Underground num slot do Mixer."
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\LEIA-ME.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Abrir o guia rápido"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "PortugueseBR"

; ---- FL Studio aberto trava o arquivo do plugin
!macro CheckFL
  checkfl:
    nsExec::ExecToStack 'cmd /c tasklist /NH /FI "IMAGENAME eq FL64.exe" | find /I "FL64.exe"'
    Pop $0
    ${If} $0 == 0
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "O FL Studio está aberto e trava o arquivo do plugin.$\r$\n$\r$\nSalve seu projeto, feche o FL Studio e clique em Repetir." IDRETRY checkfl
      Abort
    ${EndIf}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "O AutoMix Underground precisa do Windows 64 bits."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section "Plugin VST3 (obrigatório)" SecPlugin
  SectionIn RO
  !insertmacro CheckFL
  SetShellVarContext all

  SetOutPath "$COMMONFILES64\VST3\${NAME}.vst3\Contents\x86_64-win"
  File "/oname=${NAME}.vst3" "${BUNDLE_DLL}"
  SetOutPath "$COMMONFILES64\VST3\${NAME}.vst3"
  File "/oname=PlugIn.ico" "automix.ico"

  SetOutPath "$INSTDIR"
  File "automix.ico"
  File "LEIA-ME.txt"
  WriteUninstaller "$INSTDIR\Desinstalar.exe"

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${NAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "Joao Lorena"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\automix.ico"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "https://github.com/JoaoLorena0/AutoMix-Underground"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Desinstalar.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\Desinstalar.exe" /S'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "EstimatedSize" 16000
SectionEnd

Section "Pasta de relatórios em Documentos" SecDocs
  SetShellVarContext current
  CreateDirectory "$DOCUMENTS\${NAME}"
SectionEnd

Section "Atalhos no Menu Iniciar" SecMenu
  SetShellVarContext all
  CreateDirectory "$SMPROGRAMS\${NAME}"
  CreateShortcut "$SMPROGRAMS\${NAME}\Guia rápido.lnk" "$INSTDIR\LEIA-ME.txt" "" "$INSTDIR\automix.ico"
  CreateShortcut "$SMPROGRAMS\${NAME}\Desinstalar.lnk" "$INSTDIR\Desinstalar.exe"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecPlugin} "O plugin AutoMix Underground (VST3, 64 bits) na pasta padrão de VST3."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDocs} "Cria Documentos\AutoMix Underground, onde ficam os relatórios do que o plugin fez."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMenu} "Guia rápido e desinstalador no Menu Iniciar."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  !insertmacro CheckFL
  SetShellVarContext all
  Delete "$COMMONFILES64\VST3\${NAME}.vst3\Contents\x86_64-win\${NAME}.vst3"
  RMDir "$COMMONFILES64\VST3\${NAME}.vst3\Contents\x86_64-win"
  RMDir "$COMMONFILES64\VST3\${NAME}.vst3\Contents"
  Delete "$COMMONFILES64\VST3\${NAME}.vst3\PlugIn.ico"
  Delete "$COMMONFILES64\VST3\${NAME}.vst3\desktop.ini"
  RMDir "$COMMONFILES64\VST3\${NAME}.vst3"
  Delete "$SMPROGRAMS\${NAME}\Guia rápido.lnk"
  Delete "$SMPROGRAMS\${NAME}\Desinstalar.lnk"
  RMDir "$SMPROGRAMS\${NAME}"
  Delete "$INSTDIR\LEIA-ME.txt"
  Delete "$INSTDIR\automix.ico"
  Delete "$INSTDIR\Desinstalar.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINST_KEY}"
  ; os relatórios em Documentos ficam (são seus)
SectionEnd
