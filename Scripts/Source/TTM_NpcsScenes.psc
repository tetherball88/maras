Scriptname TTM_NpcsScenes extends Quest conditional

; 5 dialogue variants in each scene type
Scene Property LoversScene auto
Scene Property DatingScene auto
Scene Property EngagedScene auto
Scene Property MarriedScene auto
Scene Property CheatingScene auto
Scene Property OpenRelationshipScene auto
Scene Property CheatingDiscoveredScene auto
Scene Property CheatingCaughtScene auto

int Property sceneIdx = -1 auto conditional

ReferenceAlias Property npc1Alias Auto
ReferenceAlias Property npc1PartnerAlias Auto
ReferenceAlias Property npc2Alias Auto
ReferenceAlias Property npc2PartnerAlias Auto

ReferenceAlias Property PlayersPartnerWalkInCheating Auto
ReferenceAlias Property PlayersPartnerWalkInOpenRelationship Auto
ReferenceAlias Property PlayersPartnerSuggestOpen Auto
ReferenceAlias Property PlayersPartnerSuggestClose Auto
ReferenceAlias Property PlayersPartnerConfessTalking Auto
ReferenceAlias Property PlayersPartnerConfessPhysical Auto

int Property sexThread = -1 Auto
Scene Property ActiveScene = None Auto Hidden
int Property ActiveSceneKind = 0 Auto Hidden
bool Property ActiveDeferExposure1 = False Auto Hidden
bool Property ActiveDeferExposure2 = False Auto Hidden
bool Property WasInterruptedByPlayer = False Auto Hidden

Function SetupSceneOnLocationChange(Actor forcedNpc1 = none, Actor forcedNpc2 = none, string forcedScenario = "")
    Actor player = TTM_Data.GetPlayer()
    bool isForced = (forcedNpc1 != none && forcedNpc2 != none && forcedScenario != "")

    Scene currentlyPlaying = FindPlayingScene()
    if (currentlyPlaying != None)
        if (!isForced)
            TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: skipping ambient scene while " + currentlyPlaying + " is still playing")
            return
        endif
        TTM_Debug.info("TTM_NpcsScenes: SetupSceneOnLocationChange: stopping active scene " + currentlyPlaying + " for forced scenario '" + forcedScenario + "'")
        currentlyPlaying.Stop()
        Utility.Wait(0.2)
    endif
    Actor npc1 = none
    Actor npc2 = none

    if(isForced)
        npc1 = forcedNpc1
        npc2 = forcedNpc2
    else
        if(!MARAS.IsLocationAllowedForScenes(player.GetCurrentLocation()))
            TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: Location not allowed for scenes by settings")
            return
        endif
        Actor[] couple = MARAS.FindBanterCoupleCandidates()
        if(couple.Length < 2)
            TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: Not enough participants: " + couple.Length)
            return
        endif
        npc1 = couple[0]
        npc2 = couple[1]
    endif

    sexThread = -1
    bool hasFramework = (TTM_AdultUtils.GetEngine() > -1)
    bool hasBeds = TTM_AdultUtils.HasBedsNearby(npc1)

    string planJson = MARAS.PrepareBanterScene(npc1, npc2, forcedScenario, hasFramework, hasBeds)
    if(!MARAS.GetJsonBool(planJson, "valid"))
        TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: PrepareBanterScene returned invalid")
        return
    endif

    int sceneKind = MARAS.GetJsonInt(planJson, "sceneKind")
    sceneIdx = MARAS.GetJsonInt(planJson, "sceneIdx", -1)
    npc1 = MARAS.GetJsonActor(planJson, "npc1")
    npc2 = MARAS.GetJsonActor(planJson, "npc2")
    Actor npc1MainPartner = MARAS.GetJsonActor(planJson, "npc1MainPartner")
    Actor npc2MainPartner = MARAS.GetJsonActor(planJson, "npc2MainPartner")
    bool shouldSetupSexScene = MARAS.GetJsonBool(planJson, "shouldSetupSexScene")
    bool shouldMutePartner = MARAS.GetJsonBool(planJson, "shouldMutePartner")
    bool deferExposureNpc1 = MARAS.GetJsonBool(planJson, "deferExposureNpc1")
    bool deferExposureNpc2 = MARAS.GetJsonBool(planJson, "deferExposureNpc2")
    Actor[] movedActors = MARAS.GetJsonActorArray(planJson, "movedActors")

    int m = 0
    while(m < movedActors.Length)
        Actor moved = movedActors[m]
        if(moved)
            PO3_SKSEFunctions.MoveToNearestNavmeshLocation(moved)
            moved.EvaluatePackage()
        endif
        m += 1
    endwhile

    Scene selectedScene = SceneKindToScene(sceneKind)
    TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: sceneKind=" + sceneKind + ", sceneIdx=" + sceneIdx + ", shouldSetupSexScene=" + shouldSetupSexScene)

    if(isForced && (forcedScenario == "cheating_physical_in_house" || forcedScenario == "cheating_physical_letter"))
        sexThread = TTM_AdultUtils.SetupQuickScene(npc1, npc2, false)
        if(sexThread != -1)
            MARAS.RecordScenePlayed(npc1, npc2)
            return
        endif
        TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: forced " + forcedScenario + " SetupQuickScene failed, falling back to CheatingScene")
        shouldSetupSexScene = false
        shouldMutePartner = false
    elseif(isForced && forcedScenario == "open_date_away")
        sexThread = TTM_AdultUtils.SetupQuickScene(npc1, npc2, false)
        if(sexThread != -1)
            MARAS.RecordScenePlayed(npc1, npc2)
            return
        endif
        TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: forced open_date_away SetupQuickScene failed, falling back to OpenRelationshipScene")
    endif

    MuteParticipants(npc1, npc2, npc1MainPartner, shouldMutePartner)

    if(shouldSetupSexScene)
        sexThread = TTM_AdultUtils.SetupQuickScene(npc1, npc2, true)
        ; if we couldn't start sex scene, try to start a different cheating scene type
        if(sexThread == -1)
            TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: TTM_AdultUtils.SetupQuickScene failed")
            UnMuteParticipants()
            string fbJson = MARAS.PlanBanterCheatingFallback(npc1, npc2, hasFramework, hasBeds)
            int fbKind = MARAS.GetJsonInt(fbJson, "sceneKind", 0)
            if(fbKind <= 0)
                TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: PlanBanterCheatingFallback returned none")
                return
            endif
            selectedScene = SceneKindToScene(fbKind)
            sceneKind = fbKind
            sceneIdx = MARAS.GetJsonInt(fbJson, "sceneIdx", 0)
            MuteParticipants(npc1, npc2, npc1MainPartner, false)
        endif
    endif

    if(!selectedScene)
        UnMuteParticipants()
        return
    endif

    npc1Alias.ForceRefTo(npc1)
    npc2Alias.ForceRefTo(npc2)
    if(npc1MainPartner)
        TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: npc1MainPartner: " + npc1MainPartner)
        npc1PartnerAlias.ForceRefTo(npc1MainPartner)
    endif
    if(npc2MainPartner)
        TTM_Debug.debug("TTM_NpcsScenes: SetupSceneOnLocationChange: npc2MainPartner: " + npc2MainPartner)
        npc2PartnerAlias.ForceRefTo(npc2MainPartner)
    endif

    MARAS.RecordScenePlayed(npc1, npc2)
    ActiveScene = selectedScene
    ActiveSceneKind = sceneKind
    ActiveDeferExposure1 = deferExposureNpc1
    ActiveDeferExposure2 = deferExposureNpc2
    WasInterruptedByPlayer = False
    selectedScene.Start()
    if (!selectedScene.IsPlaying())
        Utility.Wait(0.2)
    endif
    if (selectedScene.IsPlaying())
        MARAS.NotifyBanterSceneStarted(selectedScene, sceneKind, npc1, npc2, deferExposureNpc1, deferExposureNpc2)
    else
        TTM_Debug.warn("TTM_NpcsScenes: Scene " + selectedScene + " (kind=" + sceneKind + ") failed to enter IsPlaying; rolling back mutes and aliases")
        ClearActiveSceneTracking()
        UnMuteParticipants()
        npc1Alias.Clear()
        npc2Alias.Clear()
        npc1PartnerAlias.Clear()
        npc2PartnerAlias.Clear()
        if (deferExposureNpc1 || deferExposureNpc2)
            MARAS.CommitDeferredBanterExposureOnStartFailure(npc1, npc2, deferExposureNpc1, deferExposureNpc2, isForced)
        endif
    endif

    TTM_Debug.debug("Scene " + selectedScene + " is running - " + selectedScene.IsPlaying())
EndFunction

Scene Function FindPlayingScene()
    if (ActiveScene && ActiveScene.IsPlaying())
        return ActiveScene
    elseif (CheatingScene && CheatingScene.IsPlaying())
        return CheatingScene
    elseif (OpenRelationshipScene && OpenRelationshipScene.IsPlaying())
        return OpenRelationshipScene
    elseif (LoversScene && LoversScene.IsPlaying())
        return LoversScene
    elseif (DatingScene && DatingScene.IsPlaying())
        return DatingScene
    elseif (EngagedScene && EngagedScene.IsPlaying())
        return EngagedScene
    elseif (MarriedScene && MarriedScene.IsPlaying())
        return MarriedScene
    elseif (CheatingDiscoveredScene && CheatingDiscoveredScene.IsPlaying())
        return CheatingDiscoveredScene
    elseif (CheatingCaughtScene && CheatingCaughtScene.IsPlaying())
        return CheatingCaughtScene
    endif
    return None
EndFunction

Function ClearActiveSceneTracking()
    ActiveScene = None
    ActiveSceneKind = 0
    ActiveDeferExposure1 = False
    ActiveDeferExposure2 = False
    WasInterruptedByPlayer = False
EndFunction

Function ReassertActiveSceneOnLoad()
    if (ActiveScene && ActiveScene.IsPlaying())
        Actor a1 = npc1Alias.GetActorRef()
        Actor a2 = npc2Alias.GetActorRef()
        if (a1 && a2 && ActiveSceneKind > 0)
            MARAS.NotifyBanterSceneStarted(ActiveScene, ActiveSceneKind, a1, a2, ActiveDeferExposure1, ActiveDeferExposure2)
        endif
    elseif (ActiveScene != None || ActiveSceneKind != 0 || ActiveDeferExposure1 || ActiveDeferExposure2 || WasInterruptedByPlayer)
        ClearActiveSceneTracking()
    endif
    if (!TTM_AdultUtils.IsActorInScene(TTM_Data.GetPlayer()))
        ClearOpenRelWalkInIfActive()
        ClearCheatingWalkInIfActive()
    endif
EndFunction

Function InterruptActiveScene()
    Scene targetScene = ActiveScene
    if (!targetScene || !targetScene.IsPlaying())
        if (CheatingScene && CheatingScene.IsPlaying())
            targetScene = CheatingScene
        elseif (OpenRelationshipScene && OpenRelationshipScene.IsPlaying())
            targetScene = OpenRelationshipScene
        elseif (LoversScene && LoversScene.IsPlaying())
            targetScene = LoversScene
        elseif (DatingScene && DatingScene.IsPlaying())
            targetScene = DatingScene
        elseif (EngagedScene && EngagedScene.IsPlaying())
            targetScene = EngagedScene
        elseif (MarriedScene && MarriedScene.IsPlaying())
            targetScene = MarriedScene
        else
            targetScene = None
        endif
    endif

    if (!targetScene)
        TTM_Debug.debug("TTM_NpcsScenes: InterruptActiveScene: no active scene playing")
        ClearActiveSceneTracking()
        UnMuteParticipants()
        MARAS.NotifyBanterSceneEnded(True)
        return
    endif

    TTM_Debug.info("TTM_NpcsScenes: InterruptActiveScene: stopping " + targetScene + " due to player proximity")
    WasInterruptedByPlayer = True
    targetScene.Stop()
EndFunction

Function RestoreMovedNpcsOnLocationChange()
    MARAS.RestoreMovedBanterSceneNpcs()
EndFunction

Function MuteParticipants(Actor npc1, Actor npc2, Actor npc1Partner, bool shouldMutePartner)
    if(TTM_Data.GetHasSkyrimNet())
        MARAS.MuteBanterSceneParticipants(npc1, npc2, npc1Partner, shouldMutePartner)
        if(Game.IsPluginInstalled("TT_OStimNet.esp"))
            OStimNet.SetMuted(true)
        endif
    endif
EndFunction

Function UnMuteParticipants()
    bool wasMuted = MARAS.UnMuteBanterSceneParticipants()
    if(wasMuted && Game.IsPluginInstalled("TT_OStimNet.esp"))
        OStimNet.SetMuted(false)
    endif
EndFunction

Scene Function SceneKindToScene(int sceneKind)
    if(sceneKind == 1)
        return LoversScene
    elseif(sceneKind == 2)
        return DatingScene
    elseif(sceneKind == 3)
        return EngagedScene
    elseif(sceneKind == 4)
        return MarriedScene
    elseif(sceneKind == 5)
        return OpenRelationshipScene
    elseif(sceneKind == 6)
        return CheatingScene
    elseif(sceneKind == 7)
        return CheatingDiscoveredScene
    elseif(sceneKind == 8)
        return CheatingCaughtScene
    endif
    return None
EndFunction

Function StartCheatingScene(Actor cheater, Actor affairPartner, Actor victim, int activeThreadID = -1)
    if(!cheater || !affairPartner || !victim)
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: Invalid participants")
        return
    endif
    if(!MARAS.GetSettingBool("enableScenes_CheatingCaught"))
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: disabled by enableScenes_CheatingCaught")
        return
    endif
    Scene currentlyPlaying = FindPlayingScene()
    if(currentlyPlaying != None)
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: skipping while " + currentlyPlaying + " is already playing")
        return
    endif
    if(cheater.GetCurrentScene() || affairPartner.GetCurrentScene() || victim.GetCurrentScene())
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: One of the participants is already in a scene")
        return
    endif
    if(cheater == TTM_Data.GetPlayer())
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: cheater is player")
        return
    endif

    int idx = MARAS.PlanCaughtCheatingSceneIndex(cheater, affairPartner)
    if(idx < 0)
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: Could not get scene index")
        return
    endif
    sceneIdx = idx
    sexThread = activeThreadID
    if(sexThread >= 0)
        TTM_AdultUtils.StallThread(sexThread)
    endif

    MuteParticipants(cheater, affairPartner, victim, true)

    npc1Alias.ForceRefTo(cheater)
    npc2Alias.ForceRefTo(affairPartner)
    npc1PartnerAlias.ForceRefTo(victim)

    MARAS.RecordScenePlayed(cheater, affairPartner)
    ActiveScene = CheatingCaughtScene
    ActiveSceneKind = 8
    ActiveDeferExposure1 = False
    ActiveDeferExposure2 = False
    WasInterruptedByPlayer = False
    CheatingCaughtScene.Start()
    if(!CheatingCaughtScene.IsPlaying())
        Utility.Wait(0.2)
    endif
    if(!CheatingCaughtScene.IsPlaying())
        TTM_Debug.warn("TTM_NpcsScenes: StartCheatingScene: CheatingCaughtScene failed to enter IsPlaying; rolling back")
        ClearActiveSceneTracking()
        if(sexThread >= 0)
            TTM_AdultUtils.RestoreOriginalAutoMode(sexThread)
        endif
        sexThread = -1
        UnMuteParticipants()
        npc1Alias.Clear()
        npc2Alias.Clear()
        npc1PartnerAlias.Clear()
    else
        TTM_Debug.debug("TTM_NpcsScenes: StartCheatingScene: CheatingCaughtScene started (sceneIdx=" + sceneIdx + ", sexThread=" + sexThread + ")")
    endif
EndFunction

Function PartnerNoticedCheatingPlayer(Actor npc)
    if(!npc)
        return
    endif
    Actor prev = PlayersPartnerWalkInCheating.GetActorRef()
    if(prev && prev != npc)
        PlayersPartnerWalkInCheating.Clear()
        prev.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        prev.EvaluatePackage()
    endif
    TTM_Debug.debug("TTM_NpcsScenes: PartnerNoticedCheatingPlayer: npc: " + npc + ": alias: " + PlayersPartnerWalkInCheating)
    PlayersPartnerWalkInCheating.ForceRefTo(npc)
    npc.SendModEvent("ostimnet_suppress_spectator", "maras_walkin", 0.0)
    npc.EvaluatePackage()
EndFunction

Function PartnerNoticedOpenRelPlayer(Actor npc)
    if(!npc)
        return
    endif
    Actor prev = PlayersPartnerWalkInOpenRelationship.GetActorRef()
    if(prev && prev != npc)
        PlayersPartnerWalkInOpenRelationship.Clear()
        prev.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        prev.EvaluatePackage()
    endif
    TTM_Debug.debug("TTM_NpcsScenes: PartnerNoticedOpenRelPlayer: npc: " + npc + ": alias: " + PlayersPartnerWalkInOpenRelationship)
    PlayersPartnerWalkInOpenRelationship.ForceRefTo(npc)
    npc.SendModEvent("ostimnet_suppress_spectator", "maras_walkin", 0.0)
    npc.EvaluatePackage()
EndFunction

Function FreePartnerNoticeCheatingPlayer(Actor npc)
    TTM_Debug.debug("TTM_NpcsScenes: FreePartnerNoticeCheatingPlayer: Clearing PlayersPartnerWalkInCheating alias")
    PlayersPartnerWalkInCheating.Clear()
    if(npc)
        npc.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        npc.EvaluatePackage()
    endif
EndFunction

Function FreePartnerNoticeOpenRelPlayer(Actor npc)
    TTM_Debug.debug("TTM_NpcsScenes: FreePartnerNoticeOpenRelPlayer: Clearing PlayersPartnerWalkInOpenRelationship alias")
    PlayersPartnerWalkInOpenRelationship.Clear()
    if(npc)
        npc.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        npc.EvaluatePackage()
    endif
EndFunction

Function ClearOpenRelWalkInIfActive()
    if(!PlayersPartnerWalkInOpenRelationship)
        return
    endif
    Actor stuckPartner = PlayersPartnerWalkInOpenRelationship.GetActorRef()
    if(stuckPartner)
        TTM_Debug.debug("TTM_NpcsScenes: ClearOpenRelWalkInIfActive: clearing lingering walk-in alias for " + stuckPartner)
        PlayersPartnerWalkInOpenRelationship.Clear()
        stuckPartner.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        stuckPartner.EvaluatePackage()
    endif
EndFunction

Function ClearCheatingWalkInIfActive()
    if(!PlayersPartnerWalkInCheating)
        return
    endif
    Actor stuckPartner = PlayersPartnerWalkInCheating.GetActorRef()
    if(stuckPartner)
        TTM_Debug.debug("TTM_NpcsScenes: ClearCheatingWalkInIfActive: clearing lingering cheating walk-in alias for " + stuckPartner)
        PlayersPartnerWalkInCheating.Clear()
        stuckPartner.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        stuckPartner.EvaluatePackage()
    endif
EndFunction

Function ClearWalkInForActor(Actor npc)
    if(!npc)
        return
    endif
    if(PlayersPartnerWalkInCheating && PlayersPartnerWalkInCheating.GetActorRef() == npc)
        TTM_Debug.debug("TTM_NpcsScenes: ClearWalkInForActor: releasing cheating walk-in alias for " + npc)
        PlayersPartnerWalkInCheating.Clear()
        npc.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        npc.EvaluatePackage()
    endif
    if(PlayersPartnerWalkInOpenRelationship && PlayersPartnerWalkInOpenRelationship.GetActorRef() == npc)
        TTM_Debug.debug("TTM_NpcsScenes: ClearWalkInForActor: releasing open-rel walk-in alias for " + npc)
        PlayersPartnerWalkInOpenRelationship.Clear()
        npc.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
        npc.EvaluatePackage()
    endif
EndFunction

Function ClearWalkInIfActorInArray(Actor[] actors)
    if(actors.Length == 0)
        return
    endif
    if(PlayersPartnerWalkInCheating)
        Actor cheatingActor = PlayersPartnerWalkInCheating.GetActorRef()
        if(cheatingActor && actors.Find(cheatingActor) != -1)
            TTM_Debug.debug("TTM_NpcsScenes: ClearWalkInIfActorInArray: actor joined thread, releasing cheating walk-in alias for " + cheatingActor)
            PlayersPartnerWalkInCheating.Clear()
            cheatingActor.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
            cheatingActor.EvaluatePackage()
        endif
    endif
    if(PlayersPartnerWalkInOpenRelationship)
        Actor openActor = PlayersPartnerWalkInOpenRelationship.GetActorRef()
        if(openActor && actors.Find(openActor) != -1)
            TTM_Debug.debug("TTM_NpcsScenes: ClearWalkInIfActorInArray: actor joined thread, releasing open-rel walk-in alias for " + openActor)
            PlayersPartnerWalkInOpenRelationship.Clear()
            openActor.SendModEvent("ostimnet_release_spectator", "maras_walkin", 0.0)
            openActor.EvaluatePackage()
        endif
    endif
EndFunction


Function PartnerSuggestOpen(Actor npc)
    if(!npc)
        return
    endif
    if(npc.GetCurrentScene() != none)
        TTM_Debug.debug("TTM_NpcsScenes: PartnerSuggestOpen: npc is in a scene: " + npc.GetCurrentScene())
        return
    endif
    TTM_Debug.debug("TTM_NpcsScenes: PartnerSuggestOpen: npc: " + npc + ": alias: " + PlayersPartnerSuggestOpen)
    PlayersPartnerSuggestOpen.ForceRefTo(npc)
    npc.EvaluatePackage()
EndFunction

Function FreePartnerSuggestOpen(Actor npc)
    TTM_Debug.debug("TTM_NpcsScenes: FreePartnerSuggestOpen: Clearing PlayersPartnerSuggestOpen alias")
    PlayersPartnerSuggestOpen.Clear()
    if(npc)
        npc.EvaluatePackage()
    endif
EndFunction

Function PartnerSuggestClose(Actor npc)
    if(!npc)
        return
    endif
    if(npc.GetCurrentScene() != none)
        TTM_Debug.debug("TTM_NpcsScenes: PartnerSuggestClose: npc is in a scene: " + npc.GetCurrentScene())
        return
    endif
    TTM_Debug.debug("TTM_NpcsScenes: PartnerSuggestClose: npc: " + npc + ": alias: " + PlayersPartnerSuggestClose)
    PlayersPartnerSuggestClose.ForceRefTo(npc)
    npc.EvaluatePackage()
EndFunction

Function FreePartnerSuggestClose(Actor npc)
    TTM_Debug.debug("TTM_NpcsScenes: FreePartnerSuggestClose: Clearing PlayersPartnerSuggestClose alias")
    PlayersPartnerSuggestClose.Clear()
    if(npc)
        npc.EvaluatePackage()
    endif
EndFunction

Function PartnerConfessTalking(Actor npc)
    if(!npc)
        return
    endif
    if(npc.GetCurrentScene() != none)
        TTM_Debug.debug("TTM_NpcsScenes: PartnerConfessTalking: npc is in a scene: " + npc.GetCurrentScene())
        return
    endif
    TTM_Debug.debug("TTM_NpcsScenes: PartnerConfessTalking: npc: " + npc + ": alias: " + PlayersPartnerConfessTalking)
    PlayersPartnerConfessTalking.ForceRefTo(npc)
    npc.EvaluatePackage()
EndFunction

Function FreePartnerConfessTalking(Actor npc)
    TTM_Debug.debug("TTM_NpcsScenes: FreePartnerConfessTalking: Clearing PlayersPartnerConfessTalking alias")
    PlayersPartnerConfessTalking.Clear()
    if(npc)
        npc.EvaluatePackage()
    endif
EndFunction

Function PartnerConfessPhysical(Actor npc)
    if(!npc)
        return
    endif
    if(npc.GetCurrentScene() != none)
        TTM_Debug.debug("TTM_NpcsScenes: PartnerConfessPhysical: npc is in a scene: " + npc.GetCurrentScene())
        return
    endif
    TTM_Debug.debug("TTM_NpcsScenes: PartnerConfessPhysical: npc: " + npc + ": alias: " + PlayersPartnerConfessPhysical)
    PlayersPartnerConfessPhysical.ForceRefTo(npc)
    npc.EvaluatePackage()
EndFunction

Function FreePartnerConfessPhysical(Actor npc)
    TTM_Debug.debug("TTM_NpcsScenes: FreePartnerConfessPhysical: Clearing PlayersPartnerConfessPhysical alias")
    PlayersPartnerConfessPhysical.Clear()
    if(npc)
        npc.EvaluatePackage()
    endif
EndFunction
