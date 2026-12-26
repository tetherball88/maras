;BEGIN FRAGMENT CODE - Do not edit anything between this and the end comment
;NEXT FRAGMENT INDEX 1
Scriptname TTM_NpcsScenesEnd Extends Scene Hidden

ReferenceAlias Property npc1Alias Auto
ReferenceAlias Property npc1PartnerAlias Auto
ReferenceAlias Property npc2Alias Auto
ReferenceAlias Property npc2PartnerAlias Auto
Scene Property CheatingDiscoveredScene auto
Scene Property CheatingCaughtScene auto

;BEGIN FRAGMENT Fragment_0
Function Fragment_0()
;BEGIN CODE
    TTM_Debug.debug("TTM_NpcsScenesEnd: Scene ended.")
    TTM_NpcsScenes npcsSceneQst = GetOwningQuest() as TTM_NpcsScenes
    bool wasInterrupted = false
    if (npcsSceneQst)
        wasInterrupted = npcsSceneQst.WasInterruptedByPlayer
    endif

    if (TTM_Data.GetHasSkyrimNet() && !wasInterrupted)
        MARAS.SuppressNextActionNarration()
    endif

    Actor endedNpc1 = npc1Alias.GetActorRef()
    Actor endedNpc2 = npc2Alias.GetActorRef()

    if(self == CheatingDiscoveredScene)
        Actor npc1 = endedNpc1
        Actor npc2 = endedNpc2
        Actor npc1Partner = npc1PartnerAlias.GetActorRef()
        if(npcsSceneQst.sceneIdx == 0 || npcsSceneQst.sceneIdx == 1 )
            MARAS.SetCheatingDiscovered(npc1, npc2, "breakup", npc1Partner)
        elseif(npcsSceneQst.sceneIdx == 2 || npcsSceneQst.sceneIdx == 3 )
            MARAS.SetCheatingDiscovered(npc1, npc2, "confronted", npc1Partner)
        elseif(npcsSceneQst.sceneIdx == 4 || npcsSceneQst.sceneIdx == 5 )
            MARAS.SetCheatingDiscovered(npc1, npc2, "allowed", npc1Partner)
        endif
    elseif(self == CheatingCaughtScene)
        Actor npc1 = endedNpc1
        Actor npc2 = endedNpc2
        Actor npc1Partner = npc1PartnerAlias.GetActorRef()
        if(npcsSceneQst.sceneIdx == 0 || npcsSceneQst.sceneIdx == 1 )
            MARAS.SetCheatingDiscovered(npc1, npc2, "breakup", npc1Partner)
            if(npcsSceneQst.sceneIdx == 0)
                if(npcsSceneQst.sexThread >= 0)
                    TTM_AdultUtils.EndThread(npcsSceneQst.sexThread)
                elseif(npc1)
                    TTM_AdultUtils.EndThreadActor(npc1)
                endif
            elseif(npcsSceneQst.sexThread >= 0)
                TTM_AdultUtils.RestoreOriginalAutoMode(npcsSceneQst.sexThread)
            endif
        elseif(npcsSceneQst.sceneIdx == 2 )
            MARAS.SetCheatingDiscovered(npc1, npc2, "confronted", npc1Partner)
            if(npcsSceneQst.sexThread >= 0)
                TTM_AdultUtils.EndThread(npcsSceneQst.sexThread)
            elseif(npc1)
                TTM_AdultUtils.EndThreadActor(npc1)
            endif
        elseif(npcsSceneQst.sceneIdx == 3)
            MARAS.SetCheatingDiscovered(npc1, npc2, "breakup", npc1Partner)
            if(npcsSceneQst.sexThread >= 0)
                TTM_AdultUtils.EndThread(npcsSceneQst.sexThread)
            elseif(npc1)
                TTM_AdultUtils.EndThreadActor(npc1)
            endif
            ; additionally cheater breaks with their affair partner
            MARAS.Breakup(npc1, npc2)
        elseif(npcsSceneQst.sceneIdx == 4)
            MARAS.SetCheatingDiscovered(npc1, npc2, "allowed", npc1Partner)
            TTM_AdultUtils.AddParticipant(npc1, npc1Partner)
        endif
    endif

    if (npcsSceneQst)
        npcsSceneQst.sexThread = -1
        npcsSceneQst.UnMuteParticipants()
        npcsSceneQst.ClearActiveSceneTracking()
    endif
    npc1Alias.Clear()
    npc2Alias.Clear()
    npc1PartnerAlias.Clear()
    npc2PartnerAlias.Clear()

    if (wasInterrupted)
        if (endedNpc1)
            endedNpc1.EvaluatePackage()
        endif
        if (endedNpc2)
            endedNpc2.EvaluatePackage()
        endif
    endif
    MARAS.NotifyBanterSceneEnded(wasInterrupted, self)
;END CODE
EndFunction
;END FRAGMENT

;END FRAGMENT CODE - Do not edit anything between this and the begin comment
