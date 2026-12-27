#pragma once

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"
#include "maras/engine/TaskDispatcher.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace MARAS::PapyrusInterface {

    // Single domain mutex shared with TaskDispatcher; delegates to Layer 3 MARAS::GetPapyrusMutex().
    [[nodiscard]] inline MARAS::PapyrusDomainMutex& GetPapyrusMutex() noexcept {
        return MARAS::GetPapyrusMutex();
    }

    // ========================================
    // Core Actor Registration & Removal
    // ========================================

    bool RegisterCandidate(RE::StaticFunctionTag*, RE::Actor* npc);
    bool UnregisterNPC(RE::StaticFunctionTag*, RE::Actor* npc);
    bool SetNpcCharacteristics(RE::StaticFunctionTag*, RE::Actor* npc, std::string factionType, int32_t rank);

    // ========================================
    // Relationship Status Checks
    // ========================================

    bool IsNPCStatus(RE::StaticFunctionTag*, RE::Actor* npc, std::string statusType);
    bool IsNPCStatusByEnum(RE::StaticFunctionTag*, RE::Actor* npc, int32_t statusEnum);
    bool IsNPCStatusWith(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target, std::string statusType);
    bool IsNPCStatusWithByEnum(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target, int32_t statusEnum);
    std::string GetNpcStatusName(RE::StaticFunctionTag*, RE::Actor* npc);
    int32_t GetNpcStatusEnum(RE::StaticFunctionTag*, RE::Actor* npc);
    std::string GetNpcStatusNameWith(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target);
    int32_t GetNpcStatusEnumWith(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target);

    // ========================================
    // Original Relationship Tracking
    // ========================================

    int32_t GetOriginalRelationshipStatus(RE::StaticFunctionTag*, RE::Actor* npc1, RE::Actor* npc2);
    std::string GetOriginalRelationshipStatusString(RE::StaticFunctionTag*, RE::Actor* npc1, RE::Actor* npc2);

    // ========================================
    // Status Transitions (Promotions)
    // ========================================

    bool PromoteNPCToStatus(RE::StaticFunctionTag*, RE::Actor* npc, std::string statusType, bool sendEvent = true);
    bool PromoteNPCToStatusByEnum(RE::StaticFunctionTag*, RE::Actor* npc, int32_t statusEnum, bool sendEvent = true);
    bool PromoteNPCToStatusWith(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target, std::string statusType, bool sendEvent = true);
    bool PromoteNPCToStatusWithByEnum(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target, int32_t statusEnum, bool sendEvent = true);

    // ========================================
    // Breakup & Open Relationships & Infidelity
    // ========================================

    bool Breakup(RE::StaticFunctionTag*, RE::Actor* actorA, RE::Actor* actorB);
    int32_t BreakAllLoverConnections(RE::StaticFunctionTag*, RE::Actor* npc, bool onlyCheating = false);

    bool IsNPCInOpenRelationship(RE::StaticFunctionTag*, RE::Actor* npc);
    bool GetPairIsOpen(RE::StaticFunctionTag*, RE::Actor* actorA, RE::Actor* actorB);
    bool SetPairIsOpen(RE::StaticFunctionTag*, RE::Actor* actorA, RE::Actor* actorB, bool isOpen);
    bool RecordCheating(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim, RE::Actor* affairPartner, bool isSecret = false);
    bool SetCheatingDiscovered(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* affairPartner = nullptr, std::string statusOrResolution = "", RE::Actor* victim = nullptr);
    bool SetCheatingAffairStatus(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim, RE::Actor* affairPartner, int32_t affairStatus);
    int32_t GetCheatingAffairStatus(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim, RE::Actor* affairPartner);
    int32_t GetAffairStage(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim, RE::Actor* affairPartner = nullptr);
    bool SetAffairStage(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim, RE::Actor* affairPartner, int32_t stage);
    std::string GetPartnerPendingIntent(RE::StaticFunctionTag*, RE::Actor* partner);
    void ClearPartnerIntent(RE::StaticFunctionTag*, RE::Actor* partner);
    bool EvaluatePartnerHomeArrival(RE::StaticFunctionTag*, RE::BGSLocation* akNewLoc = nullptr);
    bool HasCheatedOn(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim);
    bool IsNPCCheating(RE::StaticFunctionTag*, RE::Actor* npc);
    bool IsRelationshipCheating(RE::StaticFunctionTag*, RE::Actor* actorA, RE::Actor* actorB);
    int32_t GetCheatingCount(RE::StaticFunctionTag*, RE::Actor* cheater, RE::Actor* victim);
    std::vector<RE::Actor*> GetCheatedOnPartners(RE::StaticFunctionTag*, RE::Actor* cheater);
    std::vector<RE::Actor*> GetCheatersWhoCheatedOn(RE::StaticFunctionTag*, RE::Actor* victim);

    // ========================================
    // Children System
    // ========================================

    bool RegisterChildActor(RE::StaticFunctionTag*, RE::Actor* child, RE::Actor* guardianA, RE::Actor* guardianB = nullptr, RE::BGSLocation* houseLocation = nullptr, RE::Actor* bioMother = nullptr, RE::Actor* bioFather = nullptr, int32_t syntheticID = 0, int32_t stage = 2, bool sendEvent = true, bool moveParents = true);
    bool RemoveChild(RE::StaticFunctionTag*, RE::Actor* child);
    std::vector<RE::Actor*> GetChildren(RE::StaticFunctionTag*, RE::Actor* parentA, RE::Actor* parentB = nullptr);
    std::vector<RE::Actor*> GetChildrenOfActor(RE::StaticFunctionTag*, RE::Actor* parent);
    void UpdateSpouseChildrenFaction(RE::StaticFunctionTag*, RE::Actor* spouse);

    // ========================================
    // Player Children Household & Companions
    // ========================================

    bool AssignChildToHouse(RE::StaticFunctionTag*, RE::Actor* child, RE::BGSLocation* houseLoc, bool moveChild = false);
    bool IssueChildOrder(RE::StaticFunctionTag*, RE::Actor* child, float orderValue, float durationHours);
    void ResetChildForceGreeting(RE::StaticFunctionTag*, RE::Actor* child);

    bool AssignChildPet(RE::StaticFunctionTag*, RE::Actor* child, RE::Actor* pet);
    RE::Actor* GetChildPet(RE::StaticFunctionTag*, RE::Actor* child);
    RE::Actor* GetChildForPet(RE::StaticFunctionTag*, RE::Actor* pet);
    bool RemoveChildPet(RE::StaticFunctionTag*, RE::Actor* child);
    void SetChildPetBanned(RE::StaticFunctionTag*, RE::Actor* child, bool banned);
    bool IsChildPetBanned(RE::StaticFunctionTag*, RE::Actor* child);
    bool IsPetBanned(RE::StaticFunctionTag*, RE::Actor* child);
    void SetGlobalPetBanned(RE::StaticFunctionTag*, bool banned);
    bool IsGlobalPetBanned(RE::StaticFunctionTag*);
    void SetChildPetRetryTimestamp(RE::StaticFunctionTag*, RE::Actor* child, float timestamp);
    void RecordChildPetRetry(RE::StaticFunctionTag*, RE::Actor* child);
    float GetChildPetRetryTimestamp(RE::StaticFunctionTag*, RE::Actor* child);
    bool IsPetRetryAvailable(RE::StaticFunctionTag*, RE::Actor* child);

    bool AssignChildCritter(RE::StaticFunctionTag*, RE::Actor* child, RE::Actor* critter);
    RE::Actor* GetChildCritter(RE::StaticFunctionTag*, RE::Actor* child);
    RE::Actor* GetChildForCritter(RE::StaticFunctionTag*, RE::Actor* critter);
    RE::Actor* GetChildForPetOrCritter(RE::StaticFunctionTag*, RE::Actor* petOrCritter);
    bool RemoveChildCritter(RE::StaticFunctionTag*, RE::Actor* child);
    void SetChildCritterBanned(RE::StaticFunctionTag*, RE::Actor* child, bool banned);
    bool IsChildCritterBanned(RE::StaticFunctionTag*, RE::Actor* child);
    bool IsCritterBanned(RE::StaticFunctionTag*, RE::Actor* child);
    void SetGlobalCritterBanned(RE::StaticFunctionTag*, bool banned);
    bool IsGlobalCritterBanned(RE::StaticFunctionTag*);
    void SetChildCritterRetryTimestamp(RE::StaticFunctionTag*, RE::Actor* child, float timestamp);
    void RecordChildCritterRetry(RE::StaticFunctionTag*, RE::Actor* child);
    float GetChildCritterRetryTimestamp(RE::StaticFunctionTag*, RE::Actor* child);
    bool IsChildCritterRetryAvailable(RE::StaticFunctionTag*, RE::Actor* child);

    void SetChildIsNewlyAdopted(RE::StaticFunctionTag*, RE::Actor* child, bool isNewlyAdopted, bool clearSameHouse = false);
    bool IsChildNewlyAdopted(RE::StaticFunctionTag*, RE::Actor* child);
    bool IsChildPlayerAdopted(RE::StaticFunctionTag*, RE::Actor* child);
    bool IsChildBlockedFromAdoption(RE::StaticFunctionTag*, RE::Actor* child);
    std::string GetChildAdoptionBlockReason(RE::StaticFunctionTag*, RE::Actor* child);
    void SetHouseInitialMoveDone(RE::StaticFunctionTag*, RE::BGSLocation* houseLoc, bool done);
    bool IsHouseInitialMoveDone(RE::StaticFunctionTag*, RE::BGSLocation* houseLoc);
    void SetChildChestIntroduced(RE::StaticFunctionTag*, bool introduced);
    bool IsChildChestIntroduced(RE::StaticFunctionTag*);

    std::vector<RE::Actor*> GetAllPlayerChildren(RE::StaticFunctionTag*);
    std::vector<RE::Actor*> GetChildrenAssignedToHouse(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    RE::Actor* GetNewlyAdoptedChild(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    RE::Actor* GetChildWithoutPet(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    RE::Actor* GetChildWithoutCritter(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    std::vector<RE::Actor*> GetChildrenWithoutScene(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse, int32_t sceneID);
    RE::Actor* GetWeightedRandomChild(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    void SetChildPlayedScene(RE::StaticFunctionTag*, RE::Actor* child, int32_t sceneID, bool played = true);
    bool HasChildPlayedScene(RE::StaticFunctionTag*, RE::Actor* child, int32_t sceneID);
    void RecordChildInteraction(RE::StaticFunctionTag*, RE::Actor* child);
    float GetChildLastInteractionTimestamp(RE::StaticFunctionTag*, RE::Actor* child);

    // ========================================
    // Deceased NPC Registry
    // ========================================

    bool IsWidow(RE::StaticFunctionTag*, RE::Actor* akActor);
    bool IsNPCDeceased(RE::StaticFunctionTag*, RE::Actor* akActor);
    bool WasMarriedTo(RE::StaticFunctionTag*, RE::Actor* akDeceased, RE::Actor* akPartner);
    bool WasEngagedTo(RE::StaticFunctionTag*, RE::Actor* akDeceased, RE::Actor* akPartner);
    bool WasExOf(RE::StaticFunctionTag*, RE::Actor* akDeceased, RE::Actor* akPartner);
    std::vector<std::string> GetDeceasedSpouseNames(RE::StaticFunctionTag*, RE::Actor* akActor);
    std::vector<std::string> GetDeceasedChildrenNames(RE::StaticFunctionTag*, RE::Actor* akActor);
    bool HasDeceasedChildren(RE::StaticFunctionTag*, RE::Actor* akActor);
    int32_t GetDeceasedCount(RE::StaticFunctionTag*);

    // ========================================
    // Actor Discovery
    // ========================================

    RE::Actor* FindActorByName(RE::StaticFunctionTag*, std::string name);

    // ========================================
    // Fertility Mode Reloaded (FMR) & Paternity Secrets
    // ========================================

    void SetNPCPregnant(RE::StaticFunctionTag*, RE::Actor* mother, bool pregnant, RE::Actor* bioFather = nullptr, RE::Actor* partner = nullptr, float conceptionTime = 0.0f);
    bool IsNPCPregnant(RE::StaticFunctionTag*, RE::Actor* mother);
    int32_t RegisterUnbornChild(RE::StaticFunctionTag*, RE::Actor* mother, RE::Actor* bioFather = nullptr, float conceptionTime = 0.0f, bool evaluateStepIn = true);
    int32_t PromoteUnbornToInfant(RE::StaticFunctionTag*, RE::Actor* mother, float birthTime = 0.0f, std::string name = "Newborn", RE::Actor* bioFather = nullptr);
    bool RemoveUnbornChild(RE::StaticFunctionTag*, RE::Actor* mother, RE::Actor* bioFather = nullptr);
    int32_t FindUnbornChild(RE::StaticFunctionTag*, RE::Actor* mother);
    std::vector<int32_t> GetUnbornChildren(RE::StaticFunctionTag*, RE::Actor* mother);
    int32_t GetUnbornChildCount(RE::StaticFunctionTag*, RE::Actor* mother);
    int32_t RegisterFertilityChild(RE::StaticFunctionTag*, int32_t syntheticID, RE::Actor* mother, RE::Actor* partner, RE::Actor* bioFather, float conception, float birth, std::string name);
    bool UpdateChildName(RE::StaticFunctionTag*, int32_t childID, std::string newName);
    bool SetChildStage(RE::StaticFunctionTag*, int32_t childID, int32_t stage);
    int32_t GetChildStage(RE::StaticFunctionTag*, int32_t childID);
    bool SetChildTrainingLocation(RE::StaticFunctionTag*, int32_t childID, std::string location);
    std::string GetChildTrainingLocation(RE::StaticFunctionTag*, int32_t childID);
    int32_t GetChildTrainingClass(RE::StaticFunctionTag*, int32_t childID);
    int32_t GetChildSavedRaceIndex(RE::StaticFunctionTag*, int32_t childID);
    bool SetChildGender(RE::StaticFunctionTag*, int32_t childID, int32_t gender);
    int32_t GetChildGender(RE::StaticFunctionTag*, int32_t childID);
    bool SetChildGuardian(RE::StaticFunctionTag*, int32_t childID, int32_t slot, RE::Actor* guardian);
    int32_t FindSyntheticChild(RE::StaticFunctionTag*, RE::Actor* mother, std::string name = "");
    bool ResolvePaternitySecret(RE::StaticFunctionTag*, int32_t childID, bool discoveredByPartner);
    bool ResolvePaternitySecretForPartner(RE::StaticFunctionTag*, int32_t childID, bool discoveredByPartner);
    bool ResolvePaternitySecretForBioFather(RE::StaticFunctionTag*, int32_t childID, bool discoveredByBioFather = false);
    bool RevealPregnancyToPartner(RE::StaticFunctionTag*, int32_t childID, bool byVisibleBelly = false);
    bool SetPaternitySecretEdges(RE::StaticFunctionTag*, int32_t childID, bool secretForBioFather, bool secretForPartner);
    bool IsSecretForBioFather(RE::StaticFunctionTag*, int32_t childID);
    bool IsSecretForPartner(RE::StaticFunctionTag*, int32_t childID);
    bool IsPregnancySecretForPartner(RE::StaticFunctionTag*, int32_t childID);
    int32_t FindChildPaternitySecret(RE::StaticFunctionTag*, RE::Actor* parent1, RE::Actor* parent2 = nullptr, std::string childName = "");

    RE::Actor* GetPrimaryPartner(RE::StaticFunctionTag*, RE::Actor* akActor);
    RE::Actor* GetGuardianA(RE::StaticFunctionTag*, int32_t childID);
    RE::Actor* GetGuardianB(RE::StaticFunctionTag*, int32_t childID);
    std::vector<RE::Actor*> GetGuardians(RE::StaticFunctionTag*, int32_t childID);
    RE::Actor* GetCoGuardian(RE::StaticFunctionTag*, int32_t childID, RE::Actor* actor);
    bool IsGuardian(RE::StaticFunctionTag*, int32_t childID, RE::Actor* actor);
    RE::Actor* GetBioMother(RE::StaticFunctionTag*, int32_t childID);
    RE::Actor* GetBioFather(RE::StaticFunctionTag*, int32_t childID);
    RE::Actor* GetMotherPartner(RE::StaticFunctionTag*, int32_t childID);
    bool SetBioMother(RE::StaticFunctionTag*, int32_t childID, RE::Actor* mother);
    bool SetBioFather(RE::StaticFunctionTag*, int32_t childID, RE::Actor* father);
    std::string GetChildName(RE::StaticFunctionTag*, int32_t childID);

    // ========================================
    // Fertility Lifecycle Consolidation
    // ========================================
    void OnFertilityConception(RE::StaticFunctionTag*,
                               std::string provider,
                               RE::Actor* mother,
                               std::vector<RE::Actor*> bioFathers,
                               int32_t trackingOrChildCount = 0,
                               float currentGameDay = -1.0f);
    void OnFertilityProgressStatus(RE::StaticFunctionTag*,
                                   std::string provider,
                                   RE::Actor* mother,
                                   int32_t stageOrRank,
                                   float currentGameDay = -1.0f);
    void ReconcileBeeingFemaleUnbornState(RE::StaticFunctionTag*,
                                          RE::Actor* mother,
                                          int32_t currentState,
                                          int32_t bfNumChilds,
                                          float lastBornGameDay,
                                          float currentGameDay = -1.0f,
                                          bool bfBirthCountIncreased = false);
    void ReconcileFmrUnbornState(RE::StaticFunctionTag*,
                                 RE::Actor* mother,
                                 bool isTrackedInFmr,
                                 float fmrLastConception,
                                 float fmrBabyAdded,
                                 float fmrLastBirth,
                                 int32_t fmrImmersiveRank,
                                 RE::Actor* fmrLastFather = nullptr,
                                 float currentGameDay = -1.0f);
    std::vector<RE::Actor*> GetExternalFertilityUnbornMothers(RE::StaticFunctionTag*);
    std::vector<RE::Actor*> GetExternalFertilityNewbornMothers(RE::StaticFunctionTag*);
    int32_t PromoteFmrWandererInfantForSpawn(RE::StaticFunctionTag*,
                                             RE::Actor* childActor,
                                             std::string childName,
                                             std::vector<RE::Actor*> stillCarryingMothers);
    void OnFertilityLaborStarted(RE::StaticFunctionTag*,
                                 RE::Actor* mother,
                                 int32_t childCount = 1,
                                 RE::Actor* fallbackFather = nullptr,
                                 float currentGameDay = -1.0f);
    void OnFertilityBirth(RE::StaticFunctionTag*,
                          std::string provider,
                          RE::Actor* mother,
                          RE::Actor* bioFather,
                          std::string childName,
                          int32_t babySex,
                          float currentGameDay = -1.0f);
    void OnFertilityPregnancyLoss(RE::StaticFunctionTag*,
                                  std::string provider,
                                  RE::Actor* mother,
                                  RE::Actor* bioFather = nullptr,
                                  std::string reason = "miscarriage",
                                  bool requireRemovedRecord = true);
    void OnFertilityBabyDeath(RE::StaticFunctionTag*,
                              std::string provider,
                              RE::Actor* mother,
                              std::string cause = "combat");
    void OnFertilityChildGrewUp(RE::StaticFunctionTag*,
                                RE::Actor* mother,
                                std::string childName,
                                int32_t gender,
                                bool isNpcNpc = false,
                                RE::Actor* fatherHint = nullptr);
    void OnFertilityChildGrewUpActor(RE::StaticFunctionTag*,
                                     RE::Actor* childActor,
                                     std::string childName = "");
    void OnFertilityChildSentToTraining(RE::StaticFunctionTag*,
                                        std::string childName,
                                        std::string trainingLocation = "",
                                        std::string className = "");
    void OnFertilityChildFinishedTraining(RE::StaticFunctionTag*,
                                            std::string childName,
                                            std::string trainingLocation = "",
                                            std::string className = "");
    void OnFertilityAdultChildSpawned(RE::StaticFunctionTag*,
                                      std::string provider,
                                      RE::Actor* adultActor,
                                      RE::Actor* oldChildActor = nullptr,
                                      RE::Actor* motherHint = nullptr,
                                      RE::Actor* fatherHint = nullptr,
                                      std::string childName = "",
                                      bool allowFallbackToAdultId = false,
                                      bool fireEvent = true);
    int32_t FindFertilityInfantForSpawn(RE::StaticFunctionTag*,
                                        RE::Actor* mother,
                                        std::string childName = "",
                                        RE::Actor* bioFather = nullptr);
    int32_t ResolveFertilitySpawnSyntheticId(RE::StaticFunctionTag*,
                                             RE::Actor* childActor,
                                             RE::Actor* bioMother,
                                             RE::Actor* bioFather,
                                             int32_t existingSyntheticId = 0,
                                             float dob = -1.0f,
                                             std::string childName = "");
    bool RegisterNpcFertilityChildSpawn(RE::StaticFunctionTag*,
                                        RE::Actor* childActor,
                                        int32_t childId,
                                        RE::Actor* bioMother,
                                        RE::Actor* bioFather,
                                        int32_t stage = 0,
                                        bool isMigrating = false);
    RE::Actor* GetFertilitySpawnCoSpouse(RE::StaticFunctionTag*,
                                         int32_t childId,
                                         RE::Actor* bioMother = nullptr,
                                         RE::Actor* bioFather = nullptr);
    int32_t MigrateCompletedFmrNpcChild(RE::StaticFunctionTag*,
                                        RE::Actor* mother,
                                        RE::Actor* father,
                                        float conceptionTime,
                                        float birthTime);
    float GetActorRefScale(RE::StaticFunctionTag*, RE::Actor* actor);

    // ========================================
    // M.O.R.W.H.A Primary Child & Adult Spawning
    // ========================================
    bool IsMorwhaAvailable(RE::StaticFunctionTag*);
    RE::Actor* TrySpawnMorwhaChild(RE::StaticFunctionTag*, int32_t syntheticId, RE::Actor* anchor);
    RE::Actor* TrySpawnMorwhaAdultChild(RE::StaticFunctionTag*, int32_t syntheticId, RE::Actor* anchor);
    RE::Actor* TrySwapBeeingFemaleChildWithMorwha(
        RE::StaticFunctionTag*,
        RE::Actor* bfChildActor,
        RE::Actor* bioMother = nullptr,
        RE::Actor* bioFather = nullptr,
        int32_t syntheticId = 0,
        std::string childName = "");
    void CleanupParkedTrainingSource(RE::StaticFunctionTag*, int32_t syntheticId);

    // ========================================
    // Random Name Generation (Child & Critter)
    // ========================================

    std::string GenerateRandomChildName(RE::StaticFunctionTag*, std::string raceName = "", bool isFemale = false, bool isUnique = true);
    std::string GenerateRandomChildNameForActor(RE::StaticFunctionTag*, RE::Actor* akActor, bool isUnique = true);
    std::string GenerateRandomChildNameForRace(RE::StaticFunctionTag*, RE::TESForm* akRace, bool isFemale = false, bool isUnique = true);
    std::vector<std::string> GetChildNames(RE::StaticFunctionTag*, std::string raceName = "", bool isFemale = false);
    bool ReloadChildNames(RE::StaticFunctionTag*);

    std::string GenerateRandomCritterName(RE::StaticFunctionTag*, std::string raceName = "");
    std::string GenerateRandomCritterNameForActor(RE::StaticFunctionTag*, RE::Actor* akActor);
    std::string GenerateRandomCritterNameForRace(RE::StaticFunctionTag*, RE::TESForm* akRace);
    std::vector<std::string> GetCritterNames(RE::StaticFunctionTag*, std::string raceName = "");
    bool ReloadCritterNames(RE::StaticFunctionTag*);

    // ========================================
    // Relationship Availability & Family Checks
    // ========================================

    bool IsAvailableForStatus(RE::StaticFunctionTag*, RE::Actor* npc, std::string status);
    bool IsAvailableForStatusWith(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target, std::string status);
    bool CanFormRelationship(RE::StaticFunctionTag*, RE::Actor* actorA, RE::Actor* actorB, std::string status);

    // ========================================
    // Bulk Retrieval
    // ========================================

    std::vector<RE::Actor*> GetNPCsByStatus(RE::StaticFunctionTag*, std::string statusType);
    std::vector<RE::Actor*> GetNPCsByStatusEnum(RE::StaticFunctionTag*, int32_t statusEnum);
    std::vector<RE::Actor*> GetNPCsByStatusWith(RE::StaticFunctionTag*, RE::Actor* target, std::string statusType);
    std::vector<RE::Actor*> GetRelationshipPartners(RE::StaticFunctionTag*, RE::Actor* npc, std::string statusType);
    std::vector<RE::Actor*> GetCurrentTeammates(RE::StaticFunctionTag*);
    bool IsPlayerFollower(RE::StaticFunctionTag*, RE::Actor* npc);

    // ========================================
    // Intimate Framework Bridge & Children Fleeing
    // ========================================

    bool RegisterIntimateThread(RE::StaticFunctionTag*,
                                std::string framework,
                                int32_t threadID,
                                std::vector<RE::Actor*> actors,
                                std::vector<RE::Actor*> nonConsentVictims = {});
    void ReportIntimateInteraction(RE::StaticFunctionTag*, std::string framework, int32_t threadID, RE::Actor* actorA, RE::Actor* actorB);
    bool IsIntimateThreadTracked(RE::StaticFunctionTag*, std::string framework, int32_t threadID);
    bool HasIntimateThreadPlayerParticipants(RE::StaticFunctionTag*, std::string framework, int32_t threadID);
    void MarkIntimateThreadSexual(RE::StaticFunctionTag*, std::string framework, int32_t threadID);
    void ClearIntimateThread(RE::StaticFunctionTag*, std::string framework, int32_t threadID, bool hadSex = false);
    void FleeChildrenFromPlayerCell(RE::StaticFunctionTag*);
    void StopChildrenFleeing(RE::StaticFunctionTag*);

    // ========================================
    // Statistics & Status History
    // ========================================

    int32_t GetStatusCount(RE::StaticFunctionTag*, std::string statusType);
    int32_t GetStatusCountByEnum(RE::StaticFunctionTag*, int32_t statusEnum);
    int32_t GetStatusHistoryCount(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target = nullptr);
    std::string GetStatusHistoryEntry(RE::StaticFunctionTag*, RE::Actor* npc, RE::Actor* target = nullptr, int32_t index = 0);

    // ========================================
    // NPC Types / Traits / Determination
    // ========================================

    std::vector<std::string> GetNpcTypes(RE::StaticFunctionTag*, std::string type);
    int32_t GetNpcTypeEnum(RE::StaticFunctionTag*, std::string type, std::string name);
    int32_t GetNpcCurrentTypeEnum(RE::StaticFunctionTag*, RE::Actor* npc, std::string type);
    std::string GetNpcCurrentTypeName(RE::StaticFunctionTag*, RE::Actor* npc, std::string type);
    int32_t DetermineSocialClass(RE::StaticFunctionTag*, RE::Actor* npc);
    int32_t DetermineSkillType(RE::StaticFunctionTag*, RE::Actor* npc);
    int32_t DetermineTemperament(RE::StaticFunctionTag*, RE::Actor* npc);

    // ========================================
    // Spouse Hierarchy
    // ========================================

    bool SetHierarchyRank(RE::StaticFunctionTag*, RE::Actor* npc, int32_t rank);
    int32_t GetHierarchyRank(RE::StaticFunctionTag*, RE::Actor* npc);

    // ========================================
    // Relationship Interactions & Cooldowns
    // ========================================

    void ShareSpouseIncome(RE::StaticFunctionTag*, RE::Actor* spouse);
    void ProcessDivorceSettlement(RE::StaticFunctionTag*, RE::Actor* exSpouse, RE::TESQuest* divorceQuest);
    float GetBrokeupTime(RE::StaticFunctionTag*, RE::Actor* npc);
    bool GetPlayerKiller(RE::StaticFunctionTag*);
    void SetPlayerKiller(RE::StaticFunctionTag*, bool value = true);
    bool GetPlayerHadWedding(RE::StaticFunctionTag*);
    void SetPlayerHadWedding(RE::StaticFunctionTag*, bool value = true);
    bool ShouldPromptSkipWedding(RE::StaticFunctionTag*);
    void SetDontShowSkipWeddingMessage(RE::StaticFunctionTag*, bool value = true);
    void NotifyEngagementCeremonyStarted(RE::StaticFunctionTag*, RE::Actor* fiance);
    void ApplyDialogueLoversLedgerBonus(RE::StaticFunctionTag*, RE::Actor* npc, int32_t exclusiveSex, int32_t groupSex, int32_t playerTopLoverRank);
    void PacifyFianceOrSpouse(RE::StaticFunctionTag*, RE::Actor* npc, bool enable = true);
    void SeedLegacyUpgradeState(
        RE::StaticFunctionTag*,
        float lastPaidDivorceFee,
        int32_t childPoorCounter,
        std::vector<RE::Actor*> npcs,
        std::vector<float> brokeupTimes,
        std::vector<float> sharedIncomeTimes);

    // ========================================
    // Buffs & Multipliers
    // ========================================

    float GetSpouseMultiplier(RE::StaticFunctionTag*, RE::Actor* spouse);
    std::vector<float> GetFollowersMultipliers(RE::StaticFunctionTag*, std::vector<RE::Actor*> followers);
    std::vector<float> GetPermanentMultipliers(RE::StaticFunctionTag*);

    int32_t GetBonusCount(RE::StaticFunctionTag*, std::string type);
    RE::BGSPerk* GetBonusPerk(RE::StaticFunctionTag*, std::string type, int32_t index = 0);
    int32_t GetBonusEffectIndex(RE::StaticFunctionTag*, std::string type, int32_t index = 0);
    float GetBonusPerkValue(RE::StaticFunctionTag*, std::string type, int32_t index = 0);
    std::string GetBonusPerkType(RE::StaticFunctionTag*, std::string type, int32_t index = 0);
    std::string GetBonusPerkUnit(RE::StaticFunctionTag*, std::string type, int32_t index = 0);
    std::string GetBonusPerkDescription(RE::StaticFunctionTag*, std::string type, int32_t index = 0);

    // ========================================
    // Affection Progression
    // ========================================

    void AddAffection(RE::StaticFunctionTag*, RE::Actor* npc, float amount, std::string type);
    float GetAffection(RE::StaticFunctionTag*, RE::Actor* npc, std::string type);
    int32_t GetPermanentAffection(RE::StaticFunctionTag*, RE::Actor* npc);
    void SetPermanentAffection(RE::StaticFunctionTag*, RE::Actor* npc, int32_t amount, bool sendEvent = true);
    void SetAffectionMinMax(RE::StaticFunctionTag*, std::string type, int32_t minVal, int32_t maxVal);
    void ApplyDailyAffection(RE::StaticFunctionTag*);
    void SetAffectionDecayMultiplier(RE::StaticFunctionTag*, float multiplier);
    float GetAffectionDecayMultiplier(RE::StaticFunctionTag*);

    // ========================================
    // Player House & Tenant Management
    // ========================================

    bool RegisterPlayerHouseCell(RE::StaticFunctionTag*, RE::BGSLocation* loc, RE::TESObjectREFR* homeMarker);
    std::vector<RE::BGSLocation*> GetAllPlayerHouses(RE::StaticFunctionTag*);
    std::vector<std::string> GetAllPlayerHousesNames(RE::StaticFunctionTag*);
    bool RegisterTenantInPlayerHouse(RE::StaticFunctionTag*, RE::Actor* spouse, RE::BGSLocation* playerHouse, bool stayAtHome = true);
    bool RemoveTenantFromPlayerHouse(RE::StaticFunctionTag*, RE::Actor* spouse);
    void SetTenantStayAtHome(RE::StaticFunctionTag*, RE::Actor* spouse, bool stayAtHome);
    bool GetTenantStayAtHome(RE::StaticFunctionTag*, RE::Actor* spouse);
    std::vector<RE::Actor*> GetPlayerHouseTenants(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    RE::TESObjectREFR* GetHouseMarker(RE::StaticFunctionTag*, RE::BGSLocation* playerHouse);
    RE::BGSLocation* GetTenantHouse(RE::StaticFunctionTag*, RE::Actor* npc);
    int32_t CountPlayerHouses(RE::StaticFunctionTag*);
    int32_t GetCurrentPlayerHouseFormID(RE::StaticFunctionTag*);
    std::vector<RE::Actor*> GetChildrenAssignedToHouseById(RE::StaticFunctionTag*, int32_t houseFormId);
    bool FillCustomHouseSandboxAliases(RE::StaticFunctionTag*, RE::TESQuest* sandboxQuest, int32_t houseFormId);
    RE::TESObjectREFR* GetNpcOriginalHouseCenterMarker(RE::StaticFunctionTag*, RE::Actor* npc);
    std::vector<RE::TESObjectREFR*> GetNpcBeds(RE::StaticFunctionTag*, RE::Actor* npc);

    // ========================================
    // Shared Spouse Houses & Home Markers
    // ========================================

    bool ShareHouseWithPlayer(RE::StaticFunctionTag*, RE::Actor* npc);
    bool StopShareHouseWithPlayer(RE::StaticFunctionTag*, RE::Actor* npc, std::string reason = "");
    bool IsHouseSharedWithPlayer(RE::StaticFunctionTag*, RE::TESObjectCELL* currentCell);
    RE::TESObjectREFR* GetTrackedNpcHomeMarker(RE::StaticFunctionTag*, RE::Actor* npc);
    bool SetTrackedNpcHomeMarker(RE::StaticFunctionTag*, RE::Actor* npc, RE::TESObjectREFR* marker);
    RE::TESObjectREFR* GetChildHomeMarker(RE::StaticFunctionTag*, RE::Actor* child);
    std::vector<RE::Actor*> GetTrackedTemporaryActors(RE::StaticFunctionTag*, std::vector<RE::Actor*> currentPersisted);

    // ========================================
    // Keyword Management
    // ========================================

    bool HasNpcKeyword(RE::StaticFunctionTag*, RE::Actor* npc, RE::BGSKeyword* kw);
    bool AddNpcKeyword(RE::StaticFunctionTag*, RE::Actor* npc, RE::BGSKeyword* kw);
    bool RemoveNpcKeyword(RE::StaticFunctionTag*, RE::Actor* npc, RE::BGSKeyword* kw);

    // ========================================
    // JSON Utilities
    // ========================================

    std::string GetJsonString(RE::StaticFunctionTag*, std::string json, std::string path, std::string defaultVal = "");
    RE::Actor* GetJsonActor(RE::StaticFunctionTag*, std::string json, std::string path);
    RE::TESForm* GetJsonForm(RE::StaticFunctionTag*, std::string json, std::string path);
    int32_t GetJsonInt(RE::StaticFunctionTag*, std::string json, std::string path, int32_t defaultVal = 0);
    float GetJsonFloat(RE::StaticFunctionTag*, std::string json, std::string path, float defaultVal = 0.0f);
    bool GetJsonBool(RE::StaticFunctionTag*, std::string json, std::string path, bool defaultVal = false);
    int32_t GetJsonArrayLength(RE::StaticFunctionTag*, std::string json, std::string path);
    std::vector<RE::Actor*> GetJsonActorArray(RE::StaticFunctionTag*, std::string json, std::string path);

    // ========================================
    // Logging & Debugging
    // ========================================

    void Log(RE::StaticFunctionTag*, std::string msg, int32_t logLevel);
    void ReportMigrationIssue(RE::StaticFunctionTag*, std::string source, std::string detail);
    void SetLogLevel(RE::StaticFunctionTag*, int32_t logLevel);
    int32_t GetLogLevel(RE::StaticFunctionTag*);
    void LogNPCStatistics(RE::StaticFunctionTag*);
    void LogNPCDetails(RE::StaticFunctionTag*, RE::Actor* npc);

    // ========================================
    // UI & Confirmation Modals
    // ========================================

    void ShowUI(RE::StaticFunctionTag*);
    void HideUI(RE::StaticFunctionTag*);
    bool IsUIVisible(RE::StaticFunctionTag*);
    RE::BSScript::LatentStatus ShowConfirmationModal(RE::BSScript::Internal::VirtualMachine* vm, RE::VMStackID stackID, RE::StaticFunctionTag*, std::string actionType, std::vector<RE::Actor*> mainActors, std::vector<RE::Actor*> secondaryActors, std::string paramsJson = "");
    RE::BSScript::LatentStatus ShowSkipWeddingModal(RE::BSScript::Internal::VirtualMachine* vm, RE::VMStackID stackID, RE::StaticFunctionTag*, RE::Actor* fiance);
    RE::BSScript::LatentStatus ShowChooseHomeModal(RE::BSScript::Internal::VirtualMachine* vm, RE::VMStackID stackID, RE::StaticFunctionTag*, RE::Actor* targetActor, bool isChild = false);
    RE::BSScript::LatentStatus ShowChooseAdoptionSpouseModal(RE::BSScript::Internal::VirtualMachine* vm, RE::VMStackID stackID, RE::StaticFunctionTag*, RE::Actor* child = nullptr);
    RE::BSScript::LatentStatus ShowDebugStatusModal(RE::BSScript::Internal::VirtualMachine* vm, RE::VMStackID stackID, RE::StaticFunctionTag*, RE::Actor* target);
    RE::BSScript::LatentStatus ShowChildMigrationAuditModal(RE::BSScript::Internal::VirtualMachine* vm, RE::VMStackID stackID, RE::StaticFunctionTag*);
    int32_t CheckAndSetActionCooldown(RE::StaticFunctionTag*, std::string actionType, std::vector<RE::Actor*> actors);

    // ========================================
    // Settings
    // ========================================

    void SetSettingBool(RE::StaticFunctionTag*, std::string key, bool value);
    bool GetSettingBool(RE::StaticFunctionTag*, std::string key);
    void SetSettingInt(RE::StaticFunctionTag*, std::string key, int32_t value);
    int32_t GetSettingInt(RE::StaticFunctionTag*, std::string key);
    void SetSettingFloat(RE::StaticFunctionTag*, std::string key, float value);
    float GetSettingFloat(RE::StaticFunctionTag*, std::string key);
    bool IsSettingsMigrated(RE::StaticFunctionTag*);
    void MarkSettingsMigrated(RE::StaticFunctionTag*);
    void SetIsMigrating(RE::StaticFunctionTag*, bool migrating);
    bool IsMigrating(RE::StaticFunctionTag*);

    int32_t GetStartDialGender(RE::StaticFunctionTag*);
    void SetStartDialGender(RE::StaticFunctionTag*, int32_t value);
    bool GetEnablePolygamy(RE::StaticFunctionTag*);
    void SetEnablePolygamy(RE::StaticFunctionTag*, bool value);
    bool GetDisablePolygamyQuest(RE::StaticFunctionTag*);
    void SetDisablePolygamyQuest(RE::StaticFunctionTag*, bool value);
    int32_t GetMinRelRankForDial(RE::StaticFunctionTag*);
    void SetMinRelRankForDial(RE::StaticFunctionTag*, int32_t value);
    std::string DumpStoredData(RE::StaticFunctionTag*, std::string tag = "");
    void NotifyLocalized(RE::StaticFunctionTag*, std::string key, std::string arg1 = "", std::string arg2 = "");
    std::string TranslateKey(RE::StaticFunctionTag*, std::string key, std::string arg1 = "", std::string arg2 = "");

    // ========================================
    // Banter & SkyrimNet Coordination
    // ========================================

    std::vector<RE::Actor*> FindBanterCoupleCandidates(RE::StaticFunctionTag*, float afScanRadius = 3000.0f);
    bool IsBanterPartnerPresent(RE::StaticFunctionTag*, RE::Actor* akPartner, float afScanRadius = 3000.0f);
    void ResetBanterCoupleCooldown(RE::StaticFunctionTag*, RE::Actor* akActorA, RE::Actor* akActorB);
    void ClearAllBanterCooldowns(RE::StaticFunctionTag*);
    float GetBanterCoupleCooldownHours(RE::StaticFunctionTag*);
    void SetBanterCoupleCooldownHours(RE::StaticFunctionTag*, float afHours);
    void RecordScenePlayed(RE::StaticFunctionTag*, RE::Actor* akActorA = nullptr, RE::Actor* akActorB = nullptr);
    bool IsLocationAllowedForScenes(RE::StaticFunctionTag*, RE::BGSLocation* akLocation);
    bool ShouldTriggerSkyrimNetNarration(RE::StaticFunctionTag*, RE::Actor* speaker, RE::Actor* target = nullptr);
    bool RegisterSkyrimNetEvent(RE::StaticFunctionTag*, std::string eventType, std::string content, RE::Actor* originatorActor = nullptr, RE::Actor* targetActor = nullptr, bool exactAudience = false, std::vector<RE::Actor*> audience = {});
    std::string GetDialoguePrompt(RE::StaticFunctionTag*, std::string promptKey);
    int32_t ApplyDialoguePromptBegin(RE::StaticFunctionTag*, RE::Actor* speaker, std::string promptKey);
    int32_t ApplyDialoguePromptEnd(RE::StaticFunctionTag*, RE::Actor* speaker, std::string promptKey);
    int32_t GetDivorceResolutionQuestStage(RE::StaticFunctionTag*, std::string decision);
    void RegisterPapyrusSkyrimNetFunctions(RE::BSScript::IVirtualMachine* vm);
    void RegisterPapyrusChildInteractionFunctions(RE::BSScript::IVirtualMachine* vm);

    // Registration function for SKSE
    bool RegisterPapyrusFunctions(RE::BSScript::IVirtualMachine* vm);

    // Workaround for CommonLibSSE-NG NativeLatentFunction bug
    template <class LatentR, class Fn, class Cls, class... Args>
    class FixedNativeLatentFunction :
        public RE::BSScript::NativeFunction<
            true,
            RE::BSScript::LatentStatus(RE::BSScript::Internal::VirtualMachine*, RE::VMStackID, Cls, Args...),
            std::underlying_type_t<RE::BSScript::LatentStatus>,
            Cls, Args...> {
        using Super = RE::BSScript::NativeFunction<
            true,
            RE::BSScript::LatentStatus(RE::BSScript::Internal::VirtualMachine*, RE::VMStackID, Cls, Args...),
            std::underlying_type_t<RE::BSScript::LatentStatus>,
            Cls, Args...>;

    public:
        FixedNativeLatentFunction(std::string_view fnName, std::string_view className, Fn* callback)
            : Super(fnName, className, callback) {
            this->_retType = RE::BSScript::GetRawType<LatentR>{}();
            this->_isLatent = true;
        }
    };

    template <class LatentR, class... Args>
    inline void RegisterLatentFixed(
        RE::BSScript::IVirtualMachine* vm,
        std::string_view fnName,
        std::string_view className,
        RE::BSScript::LatentStatus (*callback)(RE::BSScript::Internal::VirtualMachine*, RE::VMStackID, RE::StaticFunctionTag*, Args...)) {
        vm->BindNativeMethod(
            new FixedNativeLatentFunction<
                LatentR,
                RE::BSScript::LatentStatus(RE::BSScript::Internal::VirtualMachine*, RE::VMStackID, RE::StaticFunctionTag*, Args...),
                RE::StaticFunctionTag*,
                Args...>(fnName, className, callback));
    }

    template <auto Fn>
    struct SyncedNativeWrapper;

    template <class R, class... Args, R (*Fn)(RE::StaticFunctionTag*, Args...)>
    struct SyncedNativeWrapper<Fn> {
        static R Call(RE::StaticFunctionTag* tag, Args... args) {
            MARAS::ScopedSyncedVmCall vmScope;
            std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
            if constexpr (std::is_void_v<R>) {
                Fn(tag, std::forward<Args>(args)...);
            } else {
                return Fn(tag, std::forward<Args>(args)...);
            }
        }
    };

    template <auto Fn>
    struct LockedLatentWrapper;

    template <class... Args, RE::BSScript::LatentStatus (*Fn)(RE::BSScript::Internal::VirtualMachine*, RE::VMStackID, RE::StaticFunctionTag*, Args...)>
    struct LockedLatentWrapper<Fn> {
        static RE::BSScript::LatentStatus Call(
            RE::BSScript::Internal::VirtualMachine* vm,
            RE::VMStackID stackID,
            RE::StaticFunctionTag* tag,
            Args... args) {
            MARAS::ScopedSyncedVmCall vmScope;
            std::lock_guard<MARAS::PapyrusDomainMutex> lock(GetPapyrusMutex());
            return Fn(vm, stackID, tag, std::forward<Args>(args)...);
        }
    };

    template <auto Fn>
    inline void RegisterSynced(
        RE::BSScript::IVirtualMachine* vm,
        std::string_view fnName,
        std::string_view className = "MARAS") {
        vm->RegisterFunction(fnName, className, &SyncedNativeWrapper<Fn>::Call);
    }

    template <class LatentR, auto Fn>
    inline void RegisterLatentLocked(
        RE::BSScript::IVirtualMachine* vm,
        std::string_view fnName,
        std::string_view className = "MARAS") {
        RegisterLatentFixed<LatentR>(vm, fnName, className, &LockedLatentWrapper<Fn>::Call);
    }

}  // namespace MARAS::PapyrusInterface
