scriptname TTM_AdultUtilsSexLab
{SexLab-only implementations supporting both Classic SexLab (1.63-1.66b) and SexLab P+ (v2+). Must not reference SexLabThread directly so Classic SexLab can link cleanly; P+-only calls live in TTM_AdultUtilsSexLabPPlus.}

bool Function IsSexLabPPlus() global
    ; Classic SexLab returns 16xxx (e.g. 16602); SexLab P+ returns packed >= 0x02000000 (>= 20000)
    return SexLabUtil.GetVersion() >= 20000
EndFunction

int Function StartSceneInternal(SexLabFramework sexLab, Actor[] slActors, ObjectReference slBed, bool allowBed, bool furnitureOptional) global
    if(!sexLab || slActors.Length == 0)
        return -1
    endif
    if(!sexLab.Enabled)
        TTM_Debug.warn("TTM_AdultUtilsSexLab: SexLab is disabled or not initialized in MCM")
        return -1
    endif

    if(IsSexLabPPlus())
        return TTM_AdultUtilsSexLabPPlus.StartScene(sexLab, slActors, slBed, allowBed, furnitureOptional)
    endif

    ; Classic SexLab (1.63 - 1.66b)
    sslBaseAnimation[] anims = sexLab.PickAnimationsByActors(slActors)
    if(anims.Length == 0)
        TTM_Debug.warn("TTM_AdultUtilsSexLab: Classic SexLab PickAnimationsByActors returned 0 animations (ver=" + SexLabUtil.GetVersion() + ", actors=" + slActors + ")")
        return -1
    endif
    int threadID = sexLab.StartSex(slActors, anims, CenterOn = slBed, AllowBed = allowBed)
    if(threadID < 0 && furnitureOptional && slBed != none)
        TTM_Debug.debug("TTM_AdultUtilsSexLab: Classic SexLab StartSex with bed failed, retrying without center")
        threadID = sexLab.StartSex(slActors, anims, CenterOn = none, AllowBed = false)
    endif
    if(threadID < 0)
        TTM_Debug.warn("TTM_AdultUtilsSexLab: Classic SexLab StartSex failed (tid=" + threadID + ", ver=" + SexLabUtil.GetVersion() + ", actors=" + slActors + ", bed=" + slBed + ")")
        return -1
    endif
    return threadID
EndFunction

bool Function IsActorInScene(Actor participant) global
    if(!participant)
        return false
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return false
    endif
    return sexLab.GetActorController(participant) != none
EndFunction

Function FinishPlayerThread() global
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return
    endif
    sslThreadController playerCtrl = sexLab.GetActorController(TTM_Data.GetPlayer())
    if(playerCtrl)
        playerCtrl.EndAnimation()
    endif
EndFunction

int Function AddParticipant(Actor participant, Actor newActor) global
    ; SexLab has no hot swap, so restart the scene with the extra participant
    if(!participant || !newActor)
        return -1
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return -1
    endif
    sslThreadController oldCtrl = sexLab.GetActorController(participant)
    if(!oldCtrl)
        TTM_Debug.debug("No SexLab thread for actor " + participant)
        return -1
    endif
    Actor[] oldPositions = oldCtrl.Positions
    Actor[] newPositions = PapyrusUtil.PushActor(oldPositions, newActor)
    oldCtrl.EndAnimation()
    ; EndAnimation is asynchronous: wait until all old positions are released
    int waited = 0
    bool anyActive = true
    while(anyActive && waited < 20)
        Utility.Wait(0.25)
        anyActive = false
        int k = 0
        while(k < newPositions.Length)
            if(sexLab.IsActorActive(newPositions[k]) && newPositions[k] != newActor)
                anyActive = true
            endif
            k += 1
        endwhile
        waited += 1
    endwhile
    if(anyActive)
        TTM_Debug.debug("AddParticipant: SexLab thread did not stop in time")
        return -1
    endif
    return StartSceneInternal(sexLab, newPositions, none, true, true)
EndFunction

bool Function HasBedsNearby(Actor npc1) global
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab || !npc1)
        return false
    endif
    return sexLab.FindBed(npc1, 1500.0) != none
EndFunction

int Function SetupQuickScene(Actor npc1, Actor npc2, bool stall, bool furnitureOptional = false) global
    if(!npc1 || !npc2)
        return -1
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        TTM_Debug.warn("TTM_AdultUtilsSexLab:SetupQuickScene: SexLabUtil.GetAPI() returned none")
        return -1
    endif
    ObjectReference slBed = sexLab.FindBed(npc1, 1500.0)
    if(!furnitureOptional && slBed == none)
        TTM_Debug.debug("TTM_AdultUtilsSexLab:SetupQuickScene:No bed found for " + npc1)
        return -1
    endif
    Actor[] slActors = SexLabUtil.MakeActorArray(npc1, npc2)
    TTM_Debug.debug("TTM_AdultUtilsSexLab:SetupQuickScene:SexLab(pPlus=" + IsSexLabPPlus() + "):" + slBed + ":" + slActors + ": stall:" + stall)
    int slThreadID = StartSceneInternal(sexLab, slActors, slBed, true, furnitureOptional)
    if(slThreadID < 0)
        return -1
    endif
    if(stall)
        sslThreadController slController = sexLab.GetController(slThreadID)
        if(slController)
            StorageUtil.SetIntValue(none, "TTM_IntimateScene_Thread"+slThreadID+"_OriginalAutoMode", slController.AutoAdvance as int)
            slController.AutoAdvance = false
        endif
        if(IsSexLabPPlus())
            TTM_AdultUtilsSexLabPPlus.SetOrgasmDisabled(sexLab, slThreadID, slActors, true)
        endif
    endif
    return slThreadID
EndFunction

Function EndThread(int ThreadID) global
    if(ThreadID < 0)
        return
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return
    endif
    sslThreadController slController = sexLab.GetController(ThreadID)
    if(slController)
        slController.EndAnimation()
    endif
EndFunction

Function EndThreadActor(Actor participant) global
    if(!participant)
        return
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return
    endif
    sslThreadController slController = sexLab.GetActorController(participant)
    if(slController)
        slController.EndAnimation()
    endif
EndFunction

bool Function StallThread(int ThreadID) global
    if(ThreadID < 0)
        return false
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return false
    endif
    sslThreadController slController = sexLab.GetController(ThreadID)
    if(!slController)
        return false
    endif
    string storageKey = "TTM_IntimateScene_Thread"+ThreadID+"_OriginalAutoMode"
    if(!StorageUtil.HasIntValue(none, storageKey))
        StorageUtil.SetIntValue(none, storageKey, slController.AutoAdvance as int)
    endif
    slController.AutoAdvance = false
    if(IsSexLabPPlus())
        TTM_AdultUtilsSexLabPPlus.SetOrgasmDisabled(sexLab, ThreadID, slController.Positions, true)
    endif
    return true
EndFunction

Function RestoreOriginalAutoMode(int ThreadID) global
    if(ThreadID < 0)
        return
    endif
    string storageKey = "TTM_IntimateScene_Thread"+ThreadID+"_OriginalAutoMode"
    if(!StorageUtil.HasIntValue(none, storageKey))
        return
    endif
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return
    endif
    sslThreadController slController = sexLab.GetController(ThreadID)
    if(slController)
        if(IsSexLabPPlus())
            TTM_AdultUtilsSexLabPPlus.SetOrgasmDisabled(sexLab, ThreadID, slController.Positions, false)
        endif
        slController.AutoAdvance = StorageUtil.GetIntValue(none, storageKey, 1) as bool
    endif
EndFunction

Actor[] Function GetThreadActors(int threadID) global
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return PapyrusUtil.ActorArray(0)
    endif
    sslThreadController slController = sexLab.GetController(threadID)
    if(!slController)
        return PapyrusUtil.ActorArray(0)
    endif
    Actor[] positions = slController.Positions
    if(positions.Length == 0)
        return PapyrusUtil.ActorArray(0)
    endif
    return positions
EndFunction

bool Function IsThreadSexual(int threadID) global
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return false
    endif
    if(IsSexLabPPlus())
        return TTM_AdultUtilsSexLabPPlus.IsThreadSexual(sexLab, threadID)
    endif

    sslThreadController slController = sexLab.GetController(threadID)
    if(!slController)
        return false
    endif
    sslBaseAnimation anim = slController.Animation
    if(!anim)
        return false
    endif
    return anim.HasTag("Vaginal") || anim.HasTag("Anal") || anim.HasTag("Oral") || anim.HasTag("Sex")
EndFunction

Actor[] Function GetThreadVictims(int threadID) global
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return PapyrusUtil.ActorArray(0)
    endif
    if(IsSexLabPPlus())
        return TTM_AdultUtilsSexLabPPlus.GetThreadVictims(sexLab, threadID)
    endif

    sslThreadController slController = sexLab.GetController(threadID)
    if(!slController)
        return PapyrusUtil.ActorArray(0)
    endif
    Actor[] positions = slController.Positions
    if(positions.Length == 0)
        return PapyrusUtil.ActorArray(0)
    endif
    Actor[] victims = PapyrusUtil.ActorArray(0)
    int i = 0
    while i < positions.Length
        if(positions[i] && slController.IsVictim(positions[i]))
            victims = PapyrusUtil.PushActor(victims, positions[i])
        endif
        i += 1
    endwhile
    if(victims.Length > 0)
        return victims
    endif

    sslBaseAnimation anim = slController.Animation
    bool isNonConsent = slController.IsAggressive || (anim && (anim.HasTag("Aggressive") || anim.HasTag("Forced") || anim.HasTag("Rape") || anim.HasTag("NonConsent")))
    if(isNonConsent)
        return positions
    endif
    return victims
EndFunction

Function ReportStageInteractions(int threadID) global
    SexLabFramework sexLab = SexLabUtil.GetAPI()
    if(!sexLab)
        return
    endif

    if(IsSexLabPPlus())
        TTM_AdultUtilsSexLabPPlus.ReportStageInteractions(sexLab, threadID)
        return
    endif

    if(!IsThreadSexual(threadID))
        return
    endif
    Actor[] actors = GetThreadActors(threadID)
    int a = 0
    while a < actors.Length
        int b = 0
        while b < actors.Length
            if(a != b && actors[a] && actors[b])
                MARAS.ReportIntimateInteraction("SexLab", threadID, actors[a], actors[b])
            endif
            b += 1
        endwhile
        a += 1
    endwhile
EndFunction
