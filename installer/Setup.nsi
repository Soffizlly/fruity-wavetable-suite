Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "Sections.nsh"
!include "FileFunc.nsh"
Name "Fruity Wavetable Bundle"
OutFile "$%BUNDLE_OUTPUT%"
InstallDir "$PROGRAMFILES64\Image-Line\FL Studio 2026"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ShowInstDetails show
BrandingText "$(Credit)"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "Fruity Wavetable Bundle"
VIAddVersionKey "FileDescription" "Fruity Wavetable Bundle Setup"
VIAddVersionKey "CompanyName" "Soffizlly"
VIAddVersionKey "FileVersion" "${VERSION} beta"
VIAddVersionKey "LegalCopyright" "Soffizlly"

!define MUI_CUSTOMFUNCTION_ABORT ConfirmExit
!define MUI_ICON "${NSISDIR}\Contrib\Graphics\Icons\classic-install.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "$%BUNDLE_WORK%\Side.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "$%BUNDLE_WORK%\Header.bmp"
!define MUI_WELCOMEPAGE_TITLE "$(Welcome)"
!define MUI_WELCOMEPAGE_TEXT "$(Intro)"
!define MUI_PAGE_CUSTOMFUNCTION_SHOW WelcomeShow
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_HEADER_TEXT "$(Choose)"
!define MUI_PAGE_HEADER_SUBTEXT "$(SelectText)"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckSelection
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_HEADER_SUBTEXT "$(FolderText)"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckFolder
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_NOAUTOCLOSE
!define MUI_FINISHPAGE_TITLE "$(Done)"
!define MUI_FINISHPAGE_TEXT "$(FinishText)"
!define MUI_PAGE_CUSTOMFUNCTION_SHOW FinishShow
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Spanish"
!insertmacro MUI_LANGUAGE "Russian"
!include "Strings.nsh"

Var Mask
Var RestartLanguage
Var LanguageList
Var LanguageLabel

Function ConfirmExit
    ${If} $RestartLanguage == 1
        Return
    ${EndIf}
    MessageBox MB_YESNO|MB_ICONQUESTION "$(ConfirmCancel)" IDYES +2
    Abort
FunctionEnd

Function .onInit
    ${GetParameters} $0
    ${GetOptions} $0 "/LANG=" $1
    ${If} $1 == 1034
    ${OrIf} $1 == 1049
        StrCpy $LANGUAGE $1
    ${Else}
        StrCpy $LANGUAGE 1033
    ${EndIf}
    StrCpy $Mask 15
    InitPluginsDir
    SetOutPath "$PLUGINSDIR"
    File "$%BUNDLE_WORK%\Install.exe"
    nsExec::ExecToStack '"$PLUGINSDIR\Install.exe" --detect'
    Pop $0
    Pop $1
    ${If} $0 == 0
        StrCpy $INSTDIR $1
    ${EndIf}
FunctionEnd

Function FinishShow
    System::Call 'user32::SetWindowPos(p $mui.FinishPage.Text,p 0,i 0,i 0,i 290,i 95,i 6)'
    Call Social
    Call Credit
FunctionEnd

Function WelcomeShow
    System::Call 'user32::SetWindowPos(p $mui.WelcomePage.Text,p 0,i 0,i 0,i 290,i 95,i 6)'
    ${NSD_CreateLabel} 120u 120u 65u 12u "$(LanguageText)"
    Pop $LanguageLabel
    SetCtlColors $LanguageLabel 000000 FFFFFF
    ${NSD_CreateDropList} 186u 117u 118u 85u ""
    Pop $LanguageList
    ${NSD_CB_AddString} $LanguageList "English"
    ${NSD_CB_AddString} $LanguageList "Español"
    ${NSD_CB_AddString} $LanguageList "Русский"
    ${If} $LANGUAGE == 1034
        ${NSD_CB_SelectString} $LanguageList "Español"
    ${ElseIf} $LANGUAGE == 1049
        ${NSD_CB_SelectString} $LanguageList "Русский"
    ${Else}
        ${NSD_CB_SelectString} $LanguageList "English"
    ${EndIf}
    ${NSD_OnChange} $LanguageList ChangeLanguage
    Call Credit
FunctionEnd

Function ChangeLanguage
    Pop $0
    ${NSD_CB_GetSelectionIndex} $LanguageList $0
    ${If} $0 == 1
        StrCpy $1 1034
    ${ElseIf} $0 == 2
        StrCpy $1 1049
    ${Else}
        StrCpy $1 1033
    ${EndIf}
    ; NSIS loads its native captions and controls during initialization.
    ${If} $1 != $LANGUAGE
        ClearErrors
        Exec '"$EXEPATH" /LANG=$1'
        ${IfNot} ${Errors}
            StrCpy $RestartLanguage 1
            System::Call 'user32::PostMessageW(p $HWNDPARENT,i ${WM_COMMAND},p 2,p 0)'
        ${EndIf}
    ${EndIf}
FunctionEnd

!macro SocialLink ID LABEL X Y WIDTH URL
    ${NSD_CreateLink} ${X}u ${Y}u ${WIDTH}u 13u "${LABEL}"
    Pop $0
    SetCtlColors $0 005AB5 FFFFFF
    ${NSD_OnClick} $0 Visit${ID}
!macroend

!macro OpenLink ID LABEL X Y WIDTH URL
Function Visit${ID}
    Pop $0
    ExecShell "open" "${URL}"
FunctionEnd
!macroend

!macro Networks MACRO
    !insertmacro ${MACRO} X "X" 120 141 13 "https://x.com/soffizlly"
    !insertmacro ${MACRO} Instagram "Instagram" 140 141 43 "https://www.instagram.com/soffizlly/"
    !insertmacro ${MACRO} Youtube "YouTube" 192 141 38 "https://www.youtube.com/@soffizlly"
    !insertmacro ${MACRO} Soundcloud "SoundCloud" 239 141 56 "https://soundcloud.com/soffizlly"
    !insertmacro ${MACRO} Spotify "Spotify" 120 154 33 "https://open.spotify.com/artist/4T5Hg4G0zxArjBmiEMnnIX"
    !insertmacro ${MACRO} Applemusic "Apple Music" 163 154 52 "https://music.apple.com/us/artist/soffizlly/1547096315"
    !insertmacro ${MACRO} Discord "Discord" 225 154 38 "https://discord.gg/Gw8z5PfCfZ"
!macroend

Function Social
    ${NSD_CreateLabel} 120u 126u 195u 12u "$(FollowText)"
    Pop $0
    SetCtlColors $0 000000 FFFFFF
    !insertmacro Networks SocialLink
FunctionEnd

Function Credit
    ${NSD_CreateLabel} 120u 173u 194u 20u "$(Credit)"
    Pop $0
    SetCtlColors $0 555555 FFFFFF
FunctionEnd
!insertmacro Networks OpenLink

Section "VFX Wavetable" WT
    AddSize 1080
SectionEnd
Section "VFX Warp Distortion" Warp
    AddSize 890
SectionEnd
Section "VFX Unison" Unison
    AddSize 822
SectionEnd
Section "Multiband Dynamics" Dynamics
    AddSize 1002
SectionEnd
Section /o "Fruity Unison (Legacy)" Legacy
    AddSize 846
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
    !insertmacro MUI_DESCRIPTION_TEXT ${WT} "$(Generator)"
    !insertmacro MUI_DESCRIPTION_TEXT ${Warp} "$(Effect)"
    !insertmacro MUI_DESCRIPTION_TEXT ${Unison} "$(Effect)"
    !insertmacro MUI_DESCRIPTION_TEXT ${Dynamics} "$(Mixer)"
    !insertmacro MUI_DESCRIPTION_TEXT ${Legacy} "$(Deprecated)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

!macro AddBit ID BIT
    ${If} ${SectionIsSelected} ${ID}
        IntOp $Mask $Mask | ${BIT}
    ${EndIf}
!macroend

Function CheckSelection
    StrCpy $Mask 0
    !insertmacro AddBit ${WT} 1
    !insertmacro AddBit ${Warp} 2
    !insertmacro AddBit ${Unison} 4
    !insertmacro AddBit ${Dynamics} 8
    !insertmacro AddBit ${Legacy} 16
    ${If} $Mask == 0
        MessageBox MB_ICONEXCLAMATION "$(NoSelection)"
        Abort
    ${EndIf}
FunctionEnd

Function CheckFolder
    nsExec::Exec '"$PLUGINSDIR\Install.exe" --check "$INSTDIR"'
    Pop $0
    ${If} $0 != 0
        MessageBox MB_ICONEXCLAMATION "$(Invalid)"
        Abort
    ${EndIf}
FunctionEnd

Section -Install
    DetailPrint "$(Installing)"
    nsExec::ExecToLog '"$PLUGINSDIR\Install.exe" --install "$INSTDIR" $Mask'
    Pop $0
    ${If} $0 == 2
        SetErrorLevel 2
        Abort "$(CloseFL)"
    ${ElseIf} $0 != 0
        SetErrorLevel 1
        Abort "$(Failed)"
    ${EndIf}
    DetailPrint "$(Done)"
SectionEnd
