scriptname TTM_ServiceIntimateMoments extends Quest

; This script is for integrations with animation frameworks

Function Maintenance()
    StorageUtil.ClearObjFloatValuePrefix(none, "TTM_OStimPendingSince_")

    ; OStim intimate thread events for cheating detection and intimacy affection
    RegisterForModEvent("ostim_thread_start", "OnOStimStart")
    RegisterForModEvent("ostim_thread_scenechanged", "OnOStimSceneChange")
    RegisterForModEvent("ostim_thread_end", "OnOStimEnd")
    RegisterForModEvent("ostimnet_start", "OnOStimNetThreadResolved")
    RegisterForModEvent("ostimnet_continue_thread", "OnOStimNetThreadResolved")
    RegisterForModEvent("ostimnet_escalated", "OnOStimNetThreadResolved")
    RegisterForModEvent("ostimnet_intent_changed", "OnOStimNetThreadResolved")
    RegisterForModEvent("ostimnet_cancelled", "OnOStimNetThreadResolved")
    TTM_Debug.info("TTM_ServiceIntimateMoments: Maintenance: registered for OStim and OStimNet thread events")

    ; SexLab intimate thread events for cheating detection and intimacy affection
    RegisterForModEvent("HookAnimationStart", "OnSexLabStart")
    RegisterForModEvent("HookStageStart", "OnSexLabStageStart")
    RegisterForModEvent("HookAnimationEnd", "OnSexLabEnd")
    TTM_Debug.info("TTM_ServiceIntimateMoments: Maintenance: registered for SexLab thread events")

    ; C++ poll asks us to confirm tracked threads are still running (covers missed end events)
    RegisterForModEvent("maras_verify_intimate_thread", "OnVerifyIntimateThread")

    ; placeholder for any maintenance tasks on game load on main quest init
    ; register for events if needed
EndFunction

Function ProcessOStimThread(int threadID, string sourceLabel)
    if(threadID < 0 || !OThread.IsRunning(threadID))
        return
    endif
    Actor[] actors = OThread.GetActors(threadID)
    if(actors.Length == 0)
        return
    endif
    string pendingKey = "TTM_OStimPendingSince_" + threadID
    if(sourceLabel == "OnOStimStart")
        StorageUtil.UnsetFloatValue(none, pendingKey)
    endif
    bool pendingOStimNet = TTM_AdultUtilsOStim.IsOStimNetIntentPending(threadID)
    bool waitForOStimNet = false
    if(pendingOStimNet)
        float now = Utility.GetCurrentRealTime()
        if(now <= 0.0)
            now = 0.001
        endif
        float pendingStart = StorageUtil.GetFloatValue(none, pendingKey, -1.0)
        if(pendingStart <= -1.5)
            ; Already timed out for this thread (-2.0 non-zero sentinel so StorageUtil persists it) — stay non-aggressive unless OStimNet resolves later
            waitForOStimNet = false
        else
            if(pendingStart < 0.0 || now < pendingStart)
                pendingStart = now
                StorageUtil.SetFloatValue(none, pendingKey, pendingStart)
            endif
            float elapsed = now - pendingStart
            if(elapsed < 10.0)
                waitForOStimNet = true
            else
                StorageUtil.SetFloatValue(none, pendingKey, -2.0)
                TTM_Debug.warn("TTM_ServiceIntimateMoments: " + sourceLabel + ": thread=" + threadID + " OStimNet intent resolution timed out after " + elapsed + "s; defaulting to non-aggressive")
            endif
        endif
    elseif(StorageUtil.HasFloatValue(none, pendingKey))
        StorageUtil.UnsetFloatValue(none, pendingKey)
    endif

    Actor[] victims
    if(waitForOStimNet)
        victims = actors
    elseif(pendingOStimNet)
        victims = PapyrusUtil.ActorArray(0)
    else
        victims = TTM_AdultUtilsOStim.GetThreadVictims(threadID)
    endif
    bool trackCheaters = MARAS.RegisterIntimateThread("OStim", threadID, actors, victims)
    if(waitForOStimNet)
        TTM_Debug.debug("TTM_ServiceIntimateMoments: " + sourceLabel + ": thread=" + threadID + " waiting for OStimNet intent/role resolution")
        return
    endif
    bool trackIntimacy = MARAS.HasIntimateThreadPlayerParticipants("OStim", threadID)
    if(trackIntimacy)
        TTM_NpcsScenes npcScenes = TTM_Data.GetMarasNpcsScenesQuest() as TTM_NpcsScenes
        if(npcScenes)
            npcScenes.ClearWalkInIfActorInArray(actors)
        endif
    endif
    TTM_Debug.debug("TTM_ServiceIntimateMoments: " + sourceLabel + ": thread=" + threadID + " actors=" + actors.Length + " victims=" + victims.Length + " trackCheaters=" + trackCheaters + " trackIntimacy=" + trackIntimacy)
    if(trackCheaters || trackIntimacy)
        string sceneId = OThread.GetScene(threadID)
        int[] actions = OMetadata.FindActionsSuperloadCSVv2(sceneId, AnyActionTag = "sexual")
        if(actions.Length > 0 && trackIntimacy)
            MARAS.MarkIntimateThreadSexual("OStim", threadID)
        endif
        if(trackCheaters)
            int j = 0
            while j < actions.Length
                int actionIndex = actions[j]
                Actor osActor = OThread.GetActor(threadID, OMetadata.GetActionActor(sceneId, actionIndex))
                Actor osTarget = OThread.GetActor(threadID, OMetadata.GetActionTarget(sceneId, actionIndex))
                if(osActor && osTarget && osActor != osTarget)
                    MARAS.ReportIntimateInteraction("OStim", threadID, osActor, osTarget)
                endif
                j += 1
            endwhile
        endif
    endif
EndFunction

Event OnOStimStart(string eventName, string strArg, float numArg, Form sender)
    int threadID = numArg as int
    TTM_Debug.info("TTM_ServiceIntimateMoments: OnOStimStart: thread=" + threadID)
    ProcessOStimThread(threadID, "OnOStimStart")
EndEvent

Event OnOStimSceneChange(string eventName, string strArg, float numArg, Form sender)
    int threadID = numArg as int
    ProcessOStimThread(threadID, "OnOStimSceneChange")
EndEvent

Event OnOStimNetThreadResolved(string eventName, string strArg, float numArg, Form sender)
    int threadID = numArg as int
    ProcessOStimThread(threadID, eventName)
EndEvent

Event OnOStimEnd(string eventName, string strArg, float numArg, Form sender)
    int threadID = numArg as int
    TTM_Debug.info("TTM_ServiceIntimateMoments: OnOStimEnd: thread=" + threadID)
    CleanupOStimThread(threadID)
EndEvent

Function CleanupOStimThread(int threadID)
    StorageUtil.UnsetFloatValue(none, "TTM_OStimPendingSince_" + threadID)
    bool wasPlayerThread = (threadID == 0) || MARAS.HasIntimateThreadPlayerParticipants("OStim", threadID)
    MARAS.ClearIntimateThread("OStim", threadID)
    if(wasPlayerThread)
        TTM_NpcsScenes npcScenes = TTM_Data.GetMarasNpcsScenesQuest() as TTM_NpcsScenes
        if(npcScenes)
            npcScenes.ClearOpenRelWalkInIfActive()
            npcScenes.ClearCheatingWalkInIfActive()
        endif
    endif
EndFunction

; Sent by the C++ poll for every tracked thread. Safety net for framework end events that never arrived.
Event OnVerifyIntimateThread(string eventName, string framework, float numArg, Form sender)
    int threadID = numArg as int
    if(framework == "OStim")
        if(!OThread.IsRunning(threadID))
            TTM_Debug.warn("TTM_ServiceIntimateMoments: OStim thread " + threadID + " is no longer running but end event was missed, cleaning up")
            CleanupOStimThread(threadID)
        elseif(StorageUtil.GetFloatValue(none, "TTM_OStimPendingSince_" + threadID, -1.0) > 0.0)
            ProcessOStimThread(threadID, "OnVerifyIntimateThread")
        endif
    elseif(framework == "SexLab")
        if(TTM_AdultUtilsSexLab.GetThreadActors(threadID).Length == 0)
            TTM_Debug.warn("TTM_ServiceIntimateMoments: SexLab thread " + threadID + " is no longer running but end event was missed, cleaning up")
            CleanupSexLabThread(threadID)
        endif
    endif
EndEvent


Event OnSexLabStart(int threadID, bool hasPlayer)
    Actor[] actors = TTM_AdultUtilsSexLab.GetThreadActors(threadID)
    if(actors.Length == 0)
        TTM_Debug.warn("TTM_ServiceIntimateMoments: OnSexLabStart: thread=" + threadID + " not found, skipping")
        return
    endif
    Actor[] victims = TTM_AdultUtilsSexLab.GetThreadVictims(threadID)
    TTM_Debug.info("TTM_ServiceIntimateMoments: OnSexLabStart: thread=" + threadID + " actors=" + actors.Length + " victims=" + victims.Length)
    bool hasCheaters = MARAS.RegisterIntimateThread("SexLab", threadID, actors, victims)
    if(MARAS.HasIntimateThreadPlayerParticipants("SexLab", threadID))
        TTM_NpcsScenes npcScenes = TTM_Data.GetMarasNpcsScenesQuest() as TTM_NpcsScenes
        if(npcScenes)
            npcScenes.ClearWalkInIfActorInArray(actors)
        endif
        if(TTM_AdultUtilsSexLab.IsThreadSexual(threadID))
            MARAS.MarkIntimateThreadSexual("SexLab", threadID)
        endif
    endif
    TTM_Debug.info("TTM_ServiceIntimateMoments: OnSexLabStart: registered thread=" + threadID + " hasCheaters=" + hasCheaters)
EndEvent

Event OnSexLabStageStart(int threadID, bool hasPlayer)
    Actor[] actors = TTM_AdultUtilsSexLab.GetThreadActors(threadID)
    if(actors.Length > 0)
        Actor[] victims = TTM_AdultUtilsSexLab.GetThreadVictims(threadID)
        MARAS.RegisterIntimateThread("SexLab", threadID, actors, victims)
    endif
    if(MARAS.HasIntimateThreadPlayerParticipants("SexLab", threadID) && TTM_AdultUtilsSexLab.IsThreadSexual(threadID))
        MARAS.MarkIntimateThreadSexual("SexLab", threadID)
    endif
    bool tracked = MARAS.IsIntimateThreadTracked("SexLab", threadID)
    TTM_Debug.debug("TTM_ServiceIntimateMoments: OnSexLabStageStart: thread=" + threadID + " tracked=" + tracked)
    if (!tracked)
        return
    endif
    TTM_AdultUtilsSexLab.ReportStageInteractions(threadID)
EndEvent

Event OnSexLabEnd(int threadID, bool hasPlayer)
    TTM_Debug.info("TTM_ServiceIntimateMoments: OnSexLabEnd: thread=" + threadID + " hasPlayer=" + hasPlayer)
    CleanupSexLabThread(threadID, hasPlayer)
EndEvent

Function CleanupSexLabThread(int threadID, bool hasPlayer = false)
    bool wasPlayerThread = hasPlayer || MARAS.HasIntimateThreadPlayerParticipants("SexLab", threadID)
    MARAS.ClearIntimateThread("SexLab", threadID)
    if(wasPlayerThread)
        TTM_NpcsScenes npcScenes = TTM_Data.GetMarasNpcsScenesQuest() as TTM_NpcsScenes
        if(npcScenes)
            npcScenes.ClearOpenRelWalkInIfActive()
            npcScenes.ClearCheatingWalkInIfActive()
        endif
    endif
EndFunction

Function RefreshDialogueLoversLedger(Actor npc) global
    if(!npc || !Game.IsPluginInstalled("TT_LoversLedger.esp"))
        return
    endif

    Actor player = TTM_Data.GetPlayer()
    int exclusiveSex = TTLL_Store.GetLoverInt(npc, player, "exclusiveSex")
    int groupSex = TTLL_Store.GetLoverInt(npc, player, "partOfSameGroupSex")

    Form[] topThreeLovers = TTLL_Store.GetAllLovers(npc, 3)
    int playerTopLoverRank = -1
    ActorBase playerBase = player.GetActorBase()
    int i = 0
    while(i < topThreeLovers.Length)
        ActorBase topLoverBase = topThreeLovers[i] as ActorBase
        if(topLoverBase == playerBase)
            playerTopLoverRank = i
        endif
        i += 1
    endwhile

    MARAS.ApplyDialogueLoversLedgerBonus(npc, exclusiveSex, groupSex, playerTopLoverRank)
EndFunction
