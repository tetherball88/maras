scriptname TTM_Actions extends Quest

; SkyrimNet Actions v2 trampolines into native C++ (SkyrimNetActionCoordinator).
; All target choice parameters carry FormID-backed opaque choice keys emitted by SkyrimNetActionChoices.

Function ProposeRelationshipChange(Actor akActor, string partnerKey, string suggestedStatus)
    MARAS.ExecuteProposeRelationshipAction(akActor, partnerKey, suggestedStatus)
EndFunction

Function ConsiderRelationshipChange(Actor akActor, string partnerKey, string decision, string status)
    MARAS.ExecuteConsiderRelationshipAction(akActor, partnerKey, decision, status)
EndFunction

Function BreakupRelationship(Actor akActor, string partnerKey, string status)
    MARAS.ExecuteBreakupRelationshipAction(akActor, partnerKey, status)
EndFunction

Function SetOpenRelationshipChange(Actor akActor, string partnerKey, bool isOpen)
    MARAS.ExecuteSetOpenRelationshipAction(akActor, partnerKey, isOpen)
EndFunction

Function QuestDivorceResolutionActionExecute(Actor akActor, string decision)
    int stage = MARAS.GetDivorceResolutionQuestStage(decision)
    if (stage <= 0)
        return
    endif
    Quest estrangedQuest = TTM_Data.GetMarasAffectionEstrangedDivorceQuest()
    if (!estrangedQuest || !estrangedQuest.IsRunning())
        return
    endif
    Actor questSpouse = TTM_Utils.GetActorAlias(estrangedQuest, "Spouse")
    if (!questSpouse || akActor != questSpouse)
        return
    endif
    estrangedQuest.SetStage(stage)
EndFunction

; Mother announces an unannounced pregnancy to her partner while letting them believe the baby is theirs
Function AnnouncePregnancy(Actor akActor, string pregnancyKey)
    MARAS.ExecuteAnnouncePregnancyAction(akActor, pregnancyKey)
EndFunction

; Mother confesses true biological paternity of a child or pregnancy to partner, biological father, or both
Function RevealChildSecret(Actor akActor, string revealKey)
    MARAS.ExecuteRevealChildSecretAction(akActor, revealKey)
EndFunction

; Father learns or discovers true biological paternity of a child or pregnancy
Function DiscoverChildPaternity(Actor akActor, string discoveryKey)
    MARAS.ExecuteDiscoverChildPaternityAction(akActor, discoveryKey)
EndFunction

; Cheater confesses an active secret affair directly to their deceived partner
Function ConfessAffair(Actor akActor, string affairKey)
    MARAS.ExecuteConfessAffairAction(akActor, affairKey)
EndFunction

; Affair partner exposes an active secret affair directly to the deceived partner
Function ExposeAffair(Actor akActor, string affairKey)
    MARAS.ExecuteExposeAffairAction(akActor, affairKey)
EndFunction

; Cheater or victim declares the resolution of an exposed ongoing affair
Function ResolveAffair(Actor akActor, string affairKey, string resolution)
    MARAS.ExecuteResolveAffairAction(akActor, affairKey, resolution)
    if (akActor)
        TTM_NpcsScenes npcScenes = TTM_Data.GetMarasNpcsScenesQuest() as TTM_NpcsScenes
        if (npcScenes)
            npcScenes.ClearWalkInForActor(akActor)
        endif
    endif
EndFunction
