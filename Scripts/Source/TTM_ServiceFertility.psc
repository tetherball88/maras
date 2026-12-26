;/
  TTM_ServiceFertility.psc

  Central Facade / Router for fertility mod integration in M.A.R.A.S.
  Routes events and sync routines to either Fertility Mode Reloaded (FMR)
  or Beeing Female NG (BF) based on the active engine in the player's load order.
/;
Scriptname TTM_ServiceFertility

;/
  IsFertilityModeReloadedInstalled: Distinguishes Fertility Mode Reloaded (FMR) from
  classic Fertility Mode v3 (and v3 Fixes & Tweaks), which share Fertility Mode.esm
  and the legacy quests but lack FMR's training globals (0x01C32F / 0x01C330).
/;
bool Function IsFertilityModeReloadedInstalled() global
    if (Game.GetModByName("Fertility Mode.esm") == 255)
        return false
    endif
    return Game.GetFormFromFile(0x01C32F, "Fertility Mode.esm") != None && Game.GetFormFromFile(0x01C330, "Fertility Mode.esm") != None
EndFunction

;/
  GetActiveEngine: Detects which fertility framework is active.
/;
int Function GetActiveEngine() global
    if (Game.GetModByName("BeeingFemale.esm") != 255)
        return 2 ; Beeing Female NG
    elseif (IsFertilityModeReloadedInstalled())
        return 1 ; Fertility Mode Reloaded
    endif
    return 0 ; None
EndFunction

;/
  Maintenance: Called by TTM_MainController during startup and save loading.
/;
Function Maintenance() global
    int engine = GetActiveEngine()
    if (engine == 2)
        TTM_Debug.info("TTM_ServiceFertility: BeeingFemale.esm detected as active fertility provider.")
        TTM_ServiceFertilityBF.Maintenance()
    elseif (engine == 1)
        TTM_Debug.info("TTM_ServiceFertility: Fertility Mode Reloaded (Fertility Mode.esm) detected as active fertility provider.")
        TTM_ServiceFertilityFMR.Maintenance()
    elseif (Game.GetModByName("Fertility Mode.esm") != 255)
        TTM_Debug.info("TTM_ServiceFertility: Legacy Fertility Mode.esm detected without FMR training globals (0x01C32F/0x01C330) - not Fertility Mode Reloaded; fertility integration disabled.")
    else
        TTM_Debug.info("TTM_ServiceFertility: No supported fertility mod detected (neither FMR nor Beeing Female).")
    endif
EndFunction


;/
  FMR Lifecycle ModEvent Handlers
/;
Function OnFMRConception(Form akMother, Form akFather, int iTrackingIndex) global
    TTM_ServiceFertilityFMR.OnConception(akMother, akFather, iTrackingIndex)
EndFunction

Function OnFMRBabyBirth(Form akMother, Form akFather, int iTrackingIndex) global
    TTM_ServiceFertilityFMR.OnBabyBirth(akMother, akFather, iTrackingIndex)
EndFunction

Function OnFMRAbort(Form akMother, Form akFather, int iTrackingIndex) global
    TTM_ServiceFertilityFMR.OnAbort(akMother, akFather, iTrackingIndex)
EndFunction

Function OnFMRPregnancyCancelled(Form akMother, Form akFather, int iTrackingIndex) global
    TTM_ServiceFertilityFMR.OnPregnancyCancelled(akMother, akFather, iTrackingIndex)
EndFunction

Function OnFMRBabyMiscarriage(Form akMother, string cause) global
    TTM_ServiceFertilityFMR.OnMiscarriage(akMother, cause)
EndFunction

Function OnFMRBabyDeath(Form akMother, string cause) global
    TTM_ServiceFertilityFMR.OnBabyDeath(akMother, cause)
EndFunction

Function OnFMRActorStatus(Form akMother, int factionRank, string fatherName, int fatherRaceId) global
    TTM_ServiceFertilityFMR.OnActorStatus(akMother, factionRank, fatherName, fatherRaceId)
EndFunction

Function OnFMRChildGrewUp(int childIndex, string childName, int gender, Form akMother) global
    TTM_ServiceFertilityFMR.OnChildGrewUp(childIndex, childName, gender, akMother as Actor)
EndFunction

Function OnFMRChildGrewUpNpcNpc(Actor mother, Actor father) global
    TTM_ServiceFertilityFMR.OnChildGrewUpNpcNpc(mother, father)
EndFunction

Function OnFMRChildSpawned(Form childActor, int childIndex, string childName) global
    TTM_ServiceFertilityFMR.OnChildSpawned(childActor, childIndex, childName)
EndFunction

Function OnFMRChildSentToTraining(int childIndex, string childName, string trainingLocation, string className) global
    TTM_ServiceFertilityFMR.OnChildSentToTraining(childIndex, childName, trainingLocation, className)
EndFunction

Function OnFMRChildFinishedTraining(int childIndex, string childName, string trainingLocation, string className) global
    TTM_ServiceFertilityFMR.OnChildFinishedTraining(childIndex, childName, trainingLocation, className)
EndFunction

Function OnFMRAdultChildSpawned(Form adultActor, int childIndex, string childName) global
    TTM_ServiceFertilityFMR.OnAdultChildSpawned(adultActor, childIndex, childName)
EndFunction


;/
  OnBeeingFemaleConception: Fired by Beeing Female NG when an actor is impregnated.
/;
Function OnBeeingFemaleConception(Form akMother, int childCount, Form akFather0, Form akFather1, Form akFather2) global
    TTM_ServiceFertilityBF.OnConception(akMother, childCount, akFather0, akFather1, akFather2)
EndFunction

;/
  OnBeeingFemaleLabor: Fired by Beeing Female NG when labor starts.
/;
Function OnBeeingFemaleLabor(Form akMother, int childCount, Form akFather0, Form akFather1, Form akFather2) global
    TTM_ServiceFertilityBF.OnLabor(akMother, childCount, akFather0, akFather1, akFather2)
EndFunction

;/
  OnBeeingFemaleBirth: Fired by Beeing Female NG for every child that reached the world.
/;
Function OnBeeingFemaleBirth(Form akMother, Form akFather, Form akBaby, string asBabyName, int aiBabySex) global
    TTM_ServiceFertilityBF.OnBirth(akMother, akFather, akBaby, asBabyName, aiBabySex)
EndFunction

;/
  OnBeeingFemaleChildSpawned: Fired by Beeing Female NG when a child is physically in the world as an actor.
/;
Function OnBeeingFemaleChildSpawned(Form akMother, Form akFather, Form akChild, string asChildName) global
    TTM_ServiceFertilityBF.OnChildSpawned(akMother, akFather, akChild, asChildName)
EndFunction

;/
  OnBeeingFemaleAdultChildSpawned: Fired by Beeing Female NG when a child reaches adulthood.
/;
Function OnBeeingFemaleAdultChildSpawned(Form akMother, Form akFather, Form akAdult, Form akChild, string asChildName) global
    TTM_ServiceFertilityBF.OnAdultChildSpawned(akMother, akFather, akAdult, akChild, asChildName)
EndFunction

;/
  OnBeeingFemaleAbort: Fired by Beeing Female NG when a pregnancy ends in loss (abortion, miscarriage, missed-abortion stillbirth).
/;
Function OnBeeingFemaleAbort(Form akMother, Form akFather, int aiAbortusState, string asReason) global
    TTM_ServiceFertilityBF.OnAbort(akMother, akFather, aiAbortusState, asReason)
EndFunction

;/
  OnBeeingFemaleStillbirth: Fired by Beeing Female NG once per child lost to the stillbirth roll at delivery.
/;
Function OnBeeingFemaleStillbirth(Form akMother, Form akFather) global
    TTM_ServiceFertilityBF.OnStillbirth(akMother, akFather)
EndFunction

;/
  OnBeeingFemaleStateChange: Fired by Beeing Female NG whenever a woman changes cycle state ("stateChanged").
/;
Function OnBeeingFemaleStateChange(string eventName, string strArg, float numArg, Form sender) global
    TTM_ServiceFertilityBF.OnStateChange(eventName, strArg, numArg, sender)
EndFunction

bool Function IsMigrated() global
    int engine = GetActiveEngine()
    if (engine == 1)
        return TTM_ServiceFertilityFMR.IsMigrated()
    elseif (engine == 2)
        return TTM_ServiceFertilityBF.IsMigrated()
    endif
    return true
EndFunction
