scriptname TTM_AdultUtilsOStim
{OStim-only implementations. Only call through TTM_AdultUtils after verifying OStim is installed.}

bool Function IsActorInScene(Actor participant) global
    if(!participant)
        return false
    endif
    int threadID = OActor.GetSceneID(participant)
    return threadID != -1 && OThread.IsRunning(threadID)
EndFunction

int Function AddParticipant(Actor participant, Actor newActor) global
    if(!participant || !newActor)
        return -1
    endif
    int ThreadID = OActor.GetSceneID(participant)
    if(ThreadID == -1)
        TTM_Debug.debug("TTM_AdultUtilsOStim:AddParticipant: ThreadID is -1 for actor " + participant)
        return -1
    endif

    if(SKSE.GetPluginVersion("OStimHotSwap") != -1)
        int hotSwapResult = OStimHotSwap.AddActorToThread(ThreadID, newActor)
        if(hotSwapResult != -1)
            return hotSwapResult
        endif
        TTM_Debug.warn("TTM_AdultUtilsOStim:AddParticipant: OStimHotSwap.AddActorToThread failed for thread " + ThreadID + ", falling back to thread restart")
    endif

    ; Fallback when OStim Hot Swap is not installed (or cannot migrate the thread):
    ; Stop the current thread and restart OStim with the expanded actor lineup.
    Actor[] currentActors = OThread.GetActors(ThreadID)
    if(currentActors.Length == 0)
        TTM_Debug.debug("TTM_AdultUtilsOStim:AddParticipant: fallback found no actors in thread " + ThreadID)
        return -1
    endif
    if(currentActors.Find(newActor) != -1)
        TTM_Debug.debug("TTM_AdultUtilsOStim:AddParticipant: actor " + newActor + " is already in thread " + ThreadID)
        return ThreadID
    endif

    Actor[] newActors = PapyrusUtil.PushActor(currentActors, newActor)
    Actor[] sortedActors = OActorUtil.Sort(newActors, OActorUtil.EmptyArray())
    ObjectReference furnitureRef = OThread.GetFurniture(ThreadID)
    string furnitureType = OThread.GetFurnitureType(ThreadID)
    bool wasAutoMode = OThread.IsInAutoMode(ThreadID)

    ; Verify a compatible scene exists for the expanded lineup BEFORE stopping the active thread.
    ; OStim resolves actual beds to leaf subtypes ("doublebed", "singlebed", "bedroll" -> supertype "bed"),
    ; and regular ("none") OStim scenes play on beds rather than via GetRandomFurnitureScene.
    bool isBedFurniture = furnitureType == "bed" || furnitureType == "doublebed" || furnitureType == "singlebed" || furnitureType == "bedroll"
    if(!isBedFurniture && furnitureType != "" && furnitureType != "none" && SKSE.GetPluginVersion("OStim") >= 117637185)
        isBedFurniture = OFurniture.IsChildOf("bed", furnitureType)
    endif

    string compatibleScene = ""
    if(furnitureRef != none && furnitureType != "" && furnitureType != "none" && !isBedFurniture)
        compatibleScene = OLibrary.GetRandomFurnitureScene(sortedActors, furnitureType)
        if(compatibleScene == "")
            ; Non-bed furniture does not support the new actor count; fall back to floor/regular scenes
            furnitureRef = none
        endif
    endif
    if(compatibleScene == "")
        compatibleScene = OLibrary.GetRandomScene(sortedActors)
        if(compatibleScene == "" && furnitureRef != none && isBedFurniture)
            compatibleScene = OLibrary.GetRandomFurnitureScene(sortedActors, furnitureType)
        endif
    endif
    if(compatibleScene == "")
        TTM_Debug.warn("TTM_AdultUtilsOStim:AddParticipant: fallback aborted — no compatible OStim scene for " + sortedActors.Length + " actors")
        return -1
    endif

    OThread.Stop(ThreadID)
    int waited = 0
    while(OThread.IsRunning(ThreadID) && waited < 20)
        Utility.Wait(0.25)
        waited += 1
    endwhile
    if(OThread.IsRunning(ThreadID))
        TTM_Debug.warn("TTM_AdultUtilsOStim:AddParticipant: fallback timed out waiting for thread " + ThreadID + " to stop")
        return -1
    endif

    int dialogueWait = 0
    while(UI.IsMenuOpen("Dialogue Menu") && dialogueWait < 20)
        Utility.WaitMenuMode(0.1)
        dialogueWait += 1
    endwhile

    int builderID = OThreadBuilder.Create(sortedActors)
    if(builderID == -1)
        TTM_Debug.warn("TTM_AdultUtilsOStim:AddParticipant: OThreadBuilder.Create failed for " + sortedActors.Length + " actors")
        return -1
    endif
    if(furnitureRef != none)
        OThreadBuilder.SetFurniture(builderID, furnitureRef)
    else
        OThreadBuilder.NoFurniture(builderID)
    endif
    if(compatibleScene != "")
        OThreadBuilder.SetStartingAnimation(builderID, compatibleScene)
    endif
    if(!wasAutoMode)
        OThreadBuilder.NoAutoMode(builderID)
    endif
    int newThreadID = OThreadBuilder.Start(builderID)
    TTM_Debug.info("TTM_AdultUtilsOStim:AddParticipant: fallback restarted OStim thread " + ThreadID + " -> " + newThreadID + " with " + sortedActors.Length + " actors (furniture=" + furnitureRef + ")")
    return newThreadID
EndFunction

bool Function HasBedsNearby(Actor npc1) global
    return OFurniture.FindFurnitureOfType("bed", npc1, 3000, 3000) != none
EndFunction

int Function SetupQuickScene(Actor npc1, Actor npc2, bool stall, bool furnitureOptional = false) global
    ObjectReference bed = OFurniture.FindFurnitureOfType("bed", npc1, 3000, 3000)
    if(!furnitureOptional && bed == none)
        TTM_Debug.debug("TTM_AdultUtilsOStim:SetupQuickScene:No bed found for " + npc1)
        return -1
    endif
    Actor[] actors = OActorUtil.Sort(OActorUtil.ToArray(npc1, npc2), OActorUtil.EmptyArray())
    string sceneID = OLibrary.GetRandomSceneSuperloadCSV(actors, AnyActionType = "intercourse")
    TTM_Debug.debug("TTM_AdultUtilsOStim:SetupQuickScene:" + sceneID + ":" + bed + ":" + actors + ": stall:"+stall)
    int ThreadID = OThread.QuickStart(actors, sceneID, bed)
    if(stall)
        StorageUtil.SetIntValue(none, "TTM_IntimateScene_Thread"+ThreadID+"_OriginalAutoMode", OThread.IsInAutoMode(ThreadID) as int)
        OThread.StopAutoMode(ThreadID)
        Utility.wait(0.5)
        TTM_Debug.debug("TTM_AdultUtilsOStim:IsInAutoMode:" + OThread.IsInAutoMode(ThreadID))
        OThread.StallClimax(ThreadID)
    endif
    return ThreadID
EndFunction

Function EndThread(int ThreadID) global
    if(ThreadID < 0 || !OThread.IsRunning(ThreadID))
        return
    endif
    OThread.Stop(ThreadID)
EndFunction

Function EndThreadActor(Actor participant) global
    int ThreadID = OActor.GetSceneID(participant)
    TTM_Debug.debug("TTM_AdultUtilsOStim:EndThreadActor:" + participant + ":" + ThreadID)
    if(ThreadID == -1)
        return
    endif
    OThread.Stop(ThreadID)
    StorageUtil.UnsetIntValue(none, "TTM_IntimateScene_Thread"+ThreadID+"_OriginalAutoMode")
EndFunction

bool Function StallThread(int ThreadID) global
    if(ThreadID < 0 || !OThread.IsRunning(ThreadID))
        return false
    endif
    string storageKey = "TTM_IntimateScene_Thread"+ThreadID+"_OriginalAutoMode"
    if(!StorageUtil.HasIntValue(none, storageKey))
        StorageUtil.SetIntValue(none, storageKey, OThread.IsInAutoMode(ThreadID) as int)
    endif
    OThread.StopAutoMode(ThreadID)
    OThread.StallClimax(ThreadID)
    return true
EndFunction

Function RestoreOriginalAutoMode(int ThreadID) global
    if(ThreadID < 0 || !OThread.IsRunning(ThreadID))
        return
    endif
    string storageKey = "TTM_IntimateScene_Thread"+ThreadID+"_OriginalAutoMode"
    if(!StorageUtil.HasIntValue(none, storageKey))
        return
    endif
    int originalAutoMode = StorageUtil.GetIntValue(none, storageKey)
    if(originalAutoMode == 0)
        OThread.StopAutoMode(ThreadID)
    else
        OThread.StartAutoMode(ThreadID)
    endif
    OThread.PermitClimax(ThreadID)
EndFunction

bool Function IsOStimNetIntentPending(int ThreadID) global
    if(ThreadID < 0 || !OThread.IsRunning(ThreadID) || !Game.IsPluginInstalled("TT_OStimNet.esp"))
        return false
    endif
    return OStimNet.IsThreadPending(ThreadID)
EndFunction

Actor[] Function GetThreadVictims(int ThreadID) global
    if(ThreadID < 0 || !OThread.IsRunning(ThreadID) || !Game.IsPluginInstalled("TT_OStimNet.esp"))
        return PapyrusUtil.ActorArray(0)
    endif
    if(OStimNet.GetThreadIntent(ThreadID) != "aggressive")
        return PapyrusUtil.ActorArray(0)
    endif

    Actor[] secondary = OStimNet.GetSecondaryActors(ThreadID)
    if(secondary.Length > 0)
        return secondary
    endif

    Actor[] actors = OThread.GetActors(ThreadID)
    if(actors.Length == 0)
        return PapyrusUtil.ActorArray(0)
    endif

    Actor[] main = OStimNet.GetMainActors(ThreadID)
    if(main.Length > 0)
        Actor[] derivedVictims = PapyrusUtil.ActorArray(0)
        int i = 0
        while(i < actors.Length)
            if(actors[i] && main.Find(actors[i]) == -1)
                derivedVictims = PapyrusUtil.PushActor(derivedVictims, actors[i])
            endif
            i += 1
        endwhile
        if(derivedVictims.Length > 0)
            return derivedVictims
        endif
    endif

    return actors
EndFunction

