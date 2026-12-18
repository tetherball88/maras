scriptname TTM_AdultUtilsSexLabPPlus
{SexLab P+ (v2+) only helpers referencing SexLabThread. Only call from TTM_AdultUtilsSexLab after verifying IsSexLabPPlus() is true.}

int Function StartScene(SexLabFramework sexLab, Actor[] slActors, ObjectReference slBed, bool allowBed, bool furnitureOptional) global
    int furni = 1
    if(!allowBed)
        furni = 0
    endif
    SexLabThread slThread = sexLab.StartScene(slActors, "", akCenter = slBed, aiFurniture = furni)
    if(!slThread && furnitureOptional && slBed != none)
        TTM_Debug.debug("TTM_AdultUtilsSexLabPPlus: StartScene with bed failed, retrying without center")
        slThread = sexLab.StartScene(slActors, "", akCenter = none, aiFurniture = 0)
    endif
    if(!slThread)
        TTM_Debug.warn("TTM_AdultUtilsSexLabPPlus: StartScene returned none (ver=" + SexLabUtil.GetVersion() + ", actors=" + slActors + ", bed=" + slBed + ")")
        return -1
    endif
    return slThread.GetThreadID()
EndFunction

Function SetOrgasmDisabled(SexLabFramework sexLab, int threadID, Actor[] actors, bool abDisabled) global
    SexLabThread slThread = sexLab.GetThread(threadID)
    if(!slThread)
        return
    endif
    int i = 0
    while(i < actors.Length)
        if(actors[i])
            slThread.DisableOrgasm(actors[i], abDisabled)
        endif
        i += 1
    endwhile
EndFunction

bool Function IsThreadSexual(SexLabFramework sexLab, int threadID) global
    SexLabThread slThread = sexLab.GetThread(threadID)
    if(!slThread)
        return false
    endif
    return slThread.IsSceneVaginal() || slThread.IsSceneAnal() || slThread.IsSceneOral()
EndFunction

Actor[] Function GetThreadVictims(SexLabFramework sexLab, int threadID) global
    SexLabThread slThread = sexLab.GetThread(threadID)
    if(!slThread)
        return PapyrusUtil.ActorArray(0)
    endif
    Actor[] subs = slThread.GetSubmissives()
    if(subs.Length > 0)
        return subs
    endif
    bool isNonConsent = !slThread.IsConsent() || slThread.HasTag("Aggressive") || slThread.HasTag("Forced") || slThread.HasSceneTag("Aggressive") || slThread.HasSceneTag("Forced") || slThread.HasStageTag("Aggressive") || slThread.HasStageTag("Forced")
    if(isNonConsent)
        return slThread.GetPositions()
    endif
    return PapyrusUtil.ActorArray(0)
EndFunction

Function ReportStageInteractions(SexLabFramework sexLab, int threadID) global
    SexLabThread slThread = sexLab.GetThread(threadID)
    if(!slThread || !(slThread.IsSceneVaginal() || slThread.IsSceneAnal() || slThread.IsSceneOral()))
        return
    endif
    Actor[] actors = slThread.GetPositions()
    int i = 0
    while i < actors.Length
        int j = 0
        while j < actors.Length
            if(i != j && actors[i] && actors[j] && slThread.GetInteractionTypes(actors[i], actors[j]).Length > 0)
                MARAS.ReportIntimateInteraction("SexLab", threadID, actors[i], actors[j])
            endif
            j += 1
        endwhile
        i += 1
    endwhile
EndFunction
