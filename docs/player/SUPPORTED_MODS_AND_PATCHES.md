# 🧩 Bundled NPC & Follower Compatibility Patches

M.A.R.A.S ships **75 built-in, load-order-aware patch files** (`44` in `SKSE/Plugins/MARAS/spousesTypes/` and `31` in `SKSE/Plugins/MARAS/questEvents/`)—no separate Patch FOMOD, SPID distribution file, or standalone compatibility `.esp` is required.

- Each patch activates **automatically** only when its target plugin is active in your load order.
- Custom marriage quests, dialogue (`onTopicInfo`), and global (`onGlobal`) triggers automatically sync into M.A.R.A.S both **live** and **retroactively on mid-save installs**.
- `ignoreProposal` (`TTM_IgnoreProposal`) keeps vanilla `PotentialMarriageFaction` (`0x019809`) untouched (`LeaveUntouched`), so mods that unlock vanilla marriage via affinity or quest progression work cleanly without M.A.R.A.S interfering.
- Custom player-side marriage-lock factions (e.g., SDA's `SDA_MarriedToSeranaFaction`) are handled natively via `polygamyBlockedPlayerFactions` when Player Polygamy is enabled.
- Every per-NPC flag and tracked quest rule can be inspected, toggled, or manually synced live in-game under **Dashboard (`Alt + B`) $\rightarrow$ Settings $\rightarrow$ Compatibility & Patches**.

---

## 1. Custom Marriage & Romance Quest Integrations

Mods with custom wedding ceremonies, romance dialogue finalizers, or quest-driven relationship milestones (`31` `questEvents/*.json` integrations + paired `spousesTypes/*.json` overrides):

| Mod | NPC | NPC FormKey | Archetype (`Social` / `Skill` / `Temperament`) | Compatibility Flags | Tracked Quest / Dialogue / Global Triggers | Patch Files | Author |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **A Serious Wedding - Teldryn Sero Marriage Mod** | Teldryn Sero | `Dragonborn.esm\|0x038560` | *auto* | `ignoreProposal` *(when `TSR_MarryTeldrynSero.esp` active)* | `TSR_MarryTeldrynSero.esp\|0x005901` (*A Serious Wedding*, Stages `80, 130` $\rightarrow$ `Married`) | `TeldrynSeroSeriousWeddingTypesOverride.json`, `TeldrynSeroSeriousWeddingMarriageQuest.json` | MiskatonicUniv |
| **Aniya - A Custom Voiced Follower** | Aniya | `Aniya Follower.esp\|0x59D8` | `wealthy` / `warrior` / `romantic` | `ignoreProposal`, `useNpcVoiceInMisc` | `Aniya Follower.esp\|0x44EFCB` (*Bound in Love*, Stage `30` $\rightarrow$ `Married`) | `AniyaTypesOverride.json`, `AniyaMarriageQuest.json` | TangyTweaks |
| **Ashe - Crystal Heart** | Ashe | `Ashe - Fire and Blood.esp\|0x005900` | `outcast` / `warrior` / `independent` | `useNpcVoiceInMisc` | `Ashe - Fire and Blood.esp\|0x06FE28` (TopicInfo `0xAE6F3C` $\rightarrow$ `Dating`), `0xE5DA07` (*Bound by Flame and Crystal*, Stage `100` $\rightarrow$ `Dating`; MARAS handles proposals/marriage) | `AsheTypesOverride.json`, `AsheRomanceQuest.json` | TangyTweaks |
| **Astrid - Heart of Ice** | Astrid | `SM_Astrid.esp\|0x5900` | `working` / `warrior` / `proud` | `ignoreProposal`, `useNpcVoiceInMisc` | `SM_Astrid.esp\|0x084440` (*Forever Together*, Stages `80, 100, 200, 300` $\rightarrow$ `Married`) | `AstridHeartOfIceTypesOverride.json`, `AstridHeartOfIceMarriageQuest.json` | TangyTweaks |
| **Bjorn - Fully Voiced Follower** | Bjorn | `dg04bjornfollower.esp\|0x00AA00` | *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `dg04bjornfollower.esp\|0xCD21E6` (*Bjorn Marriage*, Stage `110` $\rightarrow$ `Married`) | `BjornTypesOverride.json`, `BjornMarriageQuest.json` | MiskatonicUniv |
| **Follower Dialogue Expansion - Karliah** | Karliah | `Skyrim.esm\|0x01B07F` | `outcast` / `rogue` / `independent` | *(when `FDE Karliah.esp` active; MARAS handles proposals/marriage)* | `FDE Karliah.esp\|0x000810` (*aaKarliah*, Stage `120` $\rightarrow$ `Dating`), `0x0002BF` (*aaKarliahRomance*, TopicInfo `0x000372:end` $\rightarrow$ `ExDating`) | `FollowerDialogueExpansionTypesOverride.json`, `FDEKarliahRomanceQuest.json` | TangyTweaks |
| **For The Love Of Babette** | Grown-up Babette | `OPBabette.esp\|0x07F116` | `middle` / `rogue` / `romantic` | `useNpcVoiceInMisc` | `OPBabette.esp\|0x42AA37` (*Becoming a Couple*, Stage `71` $\rightarrow$ `Dating`; unlocks vanilla/MARAS marriage) | `ForTheLoveOfBabetteTypesOverride.json`, `ForTheLoveOfBabetteMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Helgen Reborn** | Cienna | `Helgen Reborn.esp\|0x00D4DE` | *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `Helgen Reborn.esp\|0x0EA35B` (*BalokCiennaQuest*, Stage `180` $\rightarrow$ `Married`) | `HelgenRebornCiennaTypesOverride.json`, `HelgenRebornCiennaMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Kaidan 2 (AIO + Immersive Features)** | Kaidan | `0Kaidan.esp\|0x2F9A` | `working` / `warrior` / `independent` | `ignoreProposal`, `useNpcVoiceInMisc` | `0Kaidan.esp\|0x217E07` (*Small*, `30`), `0x23A8BD` (*Big*, `30`)<br>`Kaidan - Immersive Features.esp\|0xEC87C` (*Big - IF*, `30`), `0x46DB25` (*Big - WR*, `30`) $\rightarrow$ `Married` | `Kaidan2TypesOverride.json`, `Kaidan2MarriageQuest.json` | TangyTweaks |
| **Kaidan Revoiced - Community Expansion (KRCE)** | Kaidan | `KW-Kaidan.esp\|0x2F9A` | `working` / `warrior` / `independent` | `ignoreProposal`, `useNpcVoiceInMisc` | `KW-Kaidan.esp\|0x17F821` (*Small*, `50`), `0x17F824` (*Big*, `50`) $\rightarrow$ `Married` | `KaidanKRCETypesOverride.json`, `KaidanKRCEMarriageQuest.json` | TangyTweaks |
| **Karla Raven** | Karla Raven | `CSV_KarlaRaven.esp\|0x005900` | `outcast` / `warrior` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `CSV_KarlaRaven.esp\|0x0662BC` (*RAVN_ConversationQuest*): `onTopicInfo:0x06633F:end` & `onGlobal:0x066530>=1` $\rightarrow$ `Married` | `KarlaRavenTypesOverride.json`, `KarlaRavenMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Karla Raven** | The Revenant | `CSV_KarlaRaven.esp\|0x0F9B40` | `outcast` / `warrior` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | — | `KarlaRavenTypesOverride.json` | TangyTweaks & MiskatonicUniv |
| **Katria Follower** | Katria | `Katria.esp\|0x002F9A` | `nobles` / `ranger` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `Katria.esp\|0x25C1A8` (*OL11RelationshipMarriage*, Stage `100` $\rightarrow$ `Married`) | `KatriaTypesOverride.json`, `KatriaMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Lilissa the Druid** | Lilissa | `LilissaDruidFollower.esp\|0x003DEB` | `religious` / `mage` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `LilissaDruidFollower.esp\|0x0AB045` (*Lilissa Marriage*, Stage `20` $\rightarrow$ `Married`) | `LilissaDruidTypesOverride.json`, `LilissaDruidMarriageQuest.json` | MiskatonicUniv |
| **Marvellous Mirabelle** | Mirabelle Ervine | `Skyrim.esm\|0x01C1A0` | *auto* | `ignoreProposal` *(when `nwsMirabelleFollower.esp` active)* | `nwsMirabelleFollower.esp\|0x000D67` (*nwsMirabelleFollower*): `onTopicInfo:0x01B318:end` (*nwsMirabelleMarriageDone*) $\rightarrow$ `Married` | `MarvellousMirabelleTypesOverride.json`, `MarvellousMirabelleMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Mirai - the Girl with the Dragon Heart** | Mirai | `zMirai.esp\|0xD61` | `working` / `mage` / `independent` | `ignoreProposal`, `useNpcVoiceInMisc` | `zMirai.esp\|0xC528F` (*The First and the Last*, Stages `95, 110` $\rightarrow$ `Married`) | `MiraiTypesOverride.json`, `MiraiMarriageQuest.json` | TangyTweaks |
| **Morgaine Custom Voiced Follower** | Morgaine | `Morgaine Custom voiced follower.esp\|0x0C0E98` | `wealthy` / `mage` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `Morgaine Custom voiced follower.esp\|0x1C1D7C` (*Morgaine Marriage*, Stage `30` $\rightarrow$ `Married`) | `MorgaineTypesOverride.json`, `MorgaineMarriageQuest.json` | MiskatonicUniv |
| **M'rissi's Tails of Troubles** | M'rissi | `MrissiTailOfTroubles.esp\|0xAA19` | `working` / `ranger` / `romantic` | `ignoreProposal`, `useNpcVoiceInMisc` | `MrissiTailOfTroubles.esp\|0x30DCA3` (*Ceremonial Turmoil*, Stage `125` $\rightarrow$ `Married`) | `MrissiTailsOfTroublesTypesOverride.json`, `MrissiTailsOfTroublesMarriageQuest.json` | TangyTweaks |
| **Neiva Deep Water** | Neiva Deep Water | `Neiva_Deep_Water_Follower_1_Form.esp\|0x800` | `middle` / `mage` / `independent` | `ignoreProposal`, `useNpcVoiceInMisc` | `Neiva_Deep_Water_Follower_1_Form.esp\|0x2A7109` (*Neiva's Wedding*, Stage `250` $\rightarrow$ `Married`) | `NeivaDeepWaterTypesOverride.json`, `NeivaDeepWaterMarriageQuest.json` | TangyTweaks |
| **Recorder - Standalone Fully Voiced Follower** | Recorder | `Recorder Follower Base.esp\|0x000D70` | `working` / `orator` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `Recorder Follower Base.esp\|0x016367` (*PPRecorderMarriageQuest*, Stage `20` $\rightarrow$ `Married`) | `RecorderTypesOverride.json`, `RecorderMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Sa'chil - Custom Voiced Khajiit Follower** | Sa'chil | `SU04SachilFollower.esp\|0x02B025` | `working` / `rogue` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `SU04SachilFollower.esp\|0xB4F743` (*Sa'chil Marriage*, Stages `40, 100` $\rightarrow$ `Married`) | `SachilTypesOverride.json`, `SachilMarriageQuest.json` | MiskatonicUniv |
| **Serana Dialogue Add-On (SDA)** *(+ Dawnguard)* | Serana | `Dawnguard.esm\|0x2B74` | `rulers` / *auto* / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` *(when SDA or SDE Romance active)*<br>`polygamyBlockedPlayerFactions`: `SeranaDialogAddon.esp\|0xBE5DB6` | `SeranaDialogAddon.esp\|0xB2F967` (*A New Covenant*, Stage `25` $\rightarrow$ `Married`) | `DawnguardRoyalFamilyTypesOverride.json`, `SeranaCustomMarriageOverride.json`, `SeranaSDAMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Serana Dialogue Expansion (SDE — Romance)** *(+ Dawnguard)* | Serana | `Dawnguard.esm\|0x2B74` | `rulers` / *auto* / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` *(when SDA or SDE Romance active)* | `SeranaDialogueExpansion - Romance.esp\|0x17230E` (*Ambivalence* ESP/Backported, Stage `25`), `0x000198` (*Ambivalence* ESL, Stage `25`) $\rightarrow$ `Married` | `DawnguardRoyalFamilyTypesOverride.json`, `SeranaCustomMarriageOverride.json`, `SeranaSDEMarriageQuest.json` | TangyTweaks |
| **Sofia - The Funny Fully Voiced Follower** | Sofia | `SofiaFollower.esp\|0x12C4` | `poverty` / `warrior` / `proud` | `ignoreProposal`, `useNpcVoiceInMisc` | `SofiaFollower.esp\|0x5167F` (*Sofia's Wedding*, Stage `200` $\rightarrow$ `Married`) | `SofiaFunnyFollowerTypesOverride.json`, `SofiaFunnyFollowerMarriageQuest.json` | TangyTweaks |
| **The Brotherhood of Old** | Vala Amatius | `The Brotherhood of Old.esp\|0x00ED35` | `wealthy` / `rogue` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `The Brotherhood of Old.esp\|0x0DA361` (*TBOValaMarriageWedding*, Stage `100` $\rightarrow$ `Married`) | `BrotherhoodOfOldValaTypesOverride.json`, `BrotherhoodOfOldValaMarriageQuest.json` | MiskatonicUniv |
| **The Frozen Heart** | Othriel | `ksws07_quest.esm\|0x002039` | `nobles` / *auto* / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `ksws07_quest.esm\|0x000E83` (*ksws07UtilityQuest*): `onTopicInfo:0x002481:begin` & `onGlobal:0x002483>=1` $\rightarrow$ `Married` | `FrozenHeartOthrielTypesOverride.json`, `FrozenHeartOthrielMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **The Iceheart Sisters** | Anja | `CS_TheIceheartSisters.esp\|0x000811` | `middle` / `mage` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `CS_TheIceheartSisters.esp\|0x066528` (*Anja Romance / Marriage*, Stage `50` $\rightarrow$ `Married`) | `IceheartSistersTypesOverride.json`, `IceheartSistersMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **The Iceheart Sisters** | Kelsa | `CS_TheIceheartSisters.esp\|0x00101D` | `middle` / `warrior` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `CS_TheIceheartSisters.esp\|0x084B2B` (*Kelsa Romance / Marriage*, Stage `50` $\rightarrow$ `Married`) | `IceheartSistersTypesOverride.json`, `IceheartSistersMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Thogra gra-Mugur** | Thogra gra-Mugur | `DK_Thogra.esp\|0x000812` | `working` / `warrior` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `DK_Thogra.esp\|0x1F0E0E` (*Temple of Mara*, Stage `100`), `0x232B5A` (*Orcish Ceremony*, Stage `100`) $\rightarrow$ `Married` | `ThograTypesOverride.json`, `ThograMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Val Serano** | Val Serano | `AX ValSerano.esp\|0xAA0F` | `outcast` / `rogue` / `romantic` | `ignoreProposal`, `useNpcVoiceInMisc` | `AX ValSerano.esp\|0x9B2444` (*Making an Honest Man of Him*, Stages `50, 130` $\rightarrow$ `Married`) | `ValSeranoTypesOverride.json`, `ValSeranoMarriageQuest.json` | TangyTweaks |
| **Vayne - Custom Voiced Follower** | Vayne | `CSV_Vayne.esp\|0x000807` | `outcast` / `rogue` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `CSV_Vayne.esp\|0x000835` (*Vayne_CSVP_Romance*): `onTopicInfo:0x0008B3:end` & `onGlobal:0x000833>=1` $\rightarrow$ `Married` | `VayneTypesOverride.json`, `VayneMarriageQuest.json` | TangyTweaks & MiskatonicUniv |
| **Vilja in Skyrim** | Vilja | `EMCompViljaSkyrim.esp\|0xD67` | `working` / `craftsman` / `romantic` | `ignoreProposal`, `useNpcVoiceInMisc` | `EMCompViljaSkyrim.esp\|0x4391` (*Vilja Romance / Wedding*, Stage `104` $\rightarrow$ `Married`) | `ViljaInSkyrimTypesOverride.json`, `ViljaInSkyrimMarriageQuest.json` | TangyTweaks |
| **Your Choices Matter - Dark Brotherhood** | Astrid | `Skyrim.esm\|0x01BDB4` | *auto* | `ignoreProposal` *(when `ww_AlternateDBEnding.esp` active)* | `ww_AlternateDBEnding.esp\|0x027F96` (*A Shrouded Wedding*, Stage `30` $\rightarrow$ `Married`) | `YourChoiceMattersAstridTypesOverride.json`, `YourChoiceMattersAstridMarriageQuest.json` | TangyTweaks & MiskatonicUniv |

---

## 2. Follower & NPC Archetype / Proposal-Gating Overrides

Mods that either use vanilla `RelationshipMarriage` (often unlocked dynamically via affinity/quest progression) or use M.A.R.A.S's own proposal system directly (`spousesTypes/*.json` only):

| Mod | NPC | NPC FormKey | Archetype (`Social` / `Skill` / `Temperament`) | Compatibility Flags | Patch File | Author |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Authentic Sinding Follower** | Sinding | `Skyrim.esm\|0x0136AC` | `working` / `warrior` / `romantic` | *(when `AuthenticSindingFollower.esp` active)* | `AuthenticSindingTypesOverride.json` | MiskatonicUniv |
| **Caesia Follower** | Caesia | `CaesiaFollower.esp\|0x000D62` | `nobles` / *auto* / *auto* | — | `CaesiaTypesOverride.json` | MiskatonicUniv |
| **Dawnguard** *(Official DLC)* | Harkon | `Dawnguard.esm\|0x3BA8` | `rulers` / *auto* / *auto* | — | `DawnguardRoyalFamilyTypesOverride.json` | TangyTweaks |
| **Dawnguard** *(Official DLC)* | Valerica | `Dawnguard.esm\|0x3B8B` | `rulers` / *auto* / *auto* | — | `DawnguardRoyalFamilyTypesOverride.json` | TangyTweaks |
| **Death Consumes All** | Livia | `Death Consumes All.esp\|0xD62` | `nobles` / `warrior` / `proud` | `ignoreProposal`, `useNpcVoiceInMisc` | `LiviaDeathConsumesAllTypesOverride.json` | TangyTweaks |
| **Hidden Gems - Eris Ashore** | Eris | `Skyrim.esm\|0x0AF522` | *auto* | `ignoreProposal` *(when `HGErisAshore.esp` active)* | `HiddenGemsTypesOverride.json` | TangyTweaks & MiskatonicUniv |
| **Hidden Gems - Lovely Luaffyn** | Luaffyn | `Skyrim.esm\|0x047CAD` | *auto* | `ignoreProposal` *(when `HGLovelyLuaffyn.esp` active)* | `HiddenGemsTypesOverride.json` | TangyTweaks & MiskatonicUniv |
| **Hidden Gems - Saving Alva** | Alva | `HGSavingAlva.esp\|0x005900` *(ESP)*<br>`HGSavingAlva.esp\|0x000000` *(ESL)* | `nobles` / `rogue` / *auto* | `ignoreProposal` | `HiddenGemsTypesOverride.json` | TangyTweaks & MiskatonicUniv |
| **Lyssia** | Lyssia | `OrbOfDivines.esp\|0xF7507` | `middle` / `mage` / `proud` | `ignoreProposal`, `useNpcVoiceInMisc` | `LyssiaTypesOverride.json` | TangyTweaks |
| **MEI - Maven Elenwen Ingun** | Elenwen | `MEI - Maven Elenwen Ingun.esp\|0x000997` | `nobles` / `mage` / *auto* | — | `MEIElenwenTypesOverride.json` | MiskatonicUniv |
| **Melana the War Maiden** | Melana | `DZ08_Melana.esp\|0x000D61` | *auto* / `warrior` / `romantic` | — | `MelanaTypesOverride.json` | MiskatonicUniv |
| **Miraak - Dragonborn Follower SE** | Miraak | `MiraakFollower.esp\|0x0036C9` | `rulers` / `orator` / `proud` | — | `MiraakFollowerTypesOverride.json` | MiskatonicUniv |
| **Nether's Duo - Amaniri and Neranith** | Amaniri | `NWS_Amaniri.esp\|0x000800` | `middle` / `rogue` / `proud` | — | `NetherFollowersTypesOverride.json` | MiskatonicUniv |
| **Nether's Duo - Amaniri and Neranith** | Neranith | `NWS_Amaniri.esp\|0x000A97` | `middle` / `rogue` / `independent` | — | `NetherFollowersTypesOverride.json` | MiskatonicUniv |
| **Nether's Elana** | Elana | `NWS_Elana.esp\|0x000800` | `outcast` / `mage` / `romantic` | — | `NetherFollowersTypesOverride.json` | MiskatonicUniv |
| **Nether's Jen and Kat** | Jen (Jenna) | `nwsJennaFollower.esp\|0x000800` | `middle` / `warrior` / `romantic` | — | `NetherFollowersTypesOverride.json` | MiskatonicUniv |
| **Nether's Jen and Kat** | Kat (Katya) | `nwsJennaFollower.esp\|0x20592F` | `middle` / `warrior` / `independent` | — | `NetherFollowersTypesOverride.json` | MiskatonicUniv |
| **Nether's Ninara** | Ninara | `NWS_Nina.esp\|0x00080A` | `middle` / `warrior` / *auto* | — | `NetherFollowersTypesOverride.json` | MiskatonicUniv |
| **Remiel - Custom Voiced Dwemer Specialist** | Remiel | `HLIORemi.esp\|0x5900` | `working` / `craftsman` / `independent` | `ignoreProposal`, `useNpcVoiceInMisc` | `RemielDwemerSpecialistTypesOverride.json` | TangyTweaks |
| **Selina (CFE / ColdSun)** | Selina | `CK_Selina_Follower.esp\|0x000808` | `middle` / `mage` / *auto* | *(see FDE Selina below for `ignoreProposal`)* | `SelinaTypesOverride.json` | TangyTweaks & MiskatonicUniv |
| **Song of the Green (Auri Follower)** | Auri | `018Auri.esp\|0xD63` | `working` / `ranger` / `independent` | — | `AuriTypesOverride.json` | TangyTweaks |
| **The Welkynar Knight** | Nirenoore | `ksws04_quest.esp\|0x000800` | `nobles` / `warrior` / *auto* | `ignoreProposal`, `useNpcVoiceInMisc` | `WelkynarKnightNirenooreTypesOverride.json` | TangyTweaks & MiskatonicUniv |

---

## 3. Follower Dialogue Expansion (FDE) Romance Modules

All 19 supported FDE modules live in `FollowerDialogueExpansionTypesOverride.json` (*Author: TangyTweaks & MiskatonicUniv*). Each entry gates on its matching `FDE *.esp` via `requiredPlugins`; vanilla-marriage FDE modules apply `ignoreProposal: true` so the FDE romance progression unlocks vanilla `RelationshipMarriage` cleanly, while `FDE Karliah.esp` syncs its custom romance quest via `FDEKarliahRomanceQuest.json`:

| FDE Module (`requiredPlugins`) | NPC | NPC FormKey | Extra Overrides |
| :--- | :--- | :--- | :--- |
| `FDE Aela.esp` | Aela the Huntress | `Skyrim.esm\|0x01A696` | — |
| `FDE Aranea.esp` | Aranea Ienith | `Skyrim.esm\|0x028AD0` | — |
| `FDE Borgakh.esp` | Borgakh the Steel Heart | `Skyrim.esm\|0x019959` | — |
| `FDE Calder.esp` | Calder | `Skyrim.esm\|0x0A2C90` | — |
| `FDE Camilla.esp` | Camilla Valerius | `Skyrim.esm\|0x01347B` | — |
| `FDE Elisif.esp` | Elisif the Fair | `Skyrim.esm\|0x01326A` | — |
| `FDE Erik.esp` | Erik the Slayer | `Skyrim.esm\|0x065657` | — |
| `FDE Faralda.esp` | Faralda | `Skyrim.esm\|0x01C197` | — |
| `FDE Fura.esp` | Fura Bloodmouth | `Dawnguard.esm\|0x003363` | — |
| `FDE Jenassa.esp` | Jenassa | `Skyrim.esm\|0x0B9982` | — |
| `FDE Karliah.esp` | Karliah | `Skyrim.esm\|0x01B07F` | `outcast` / `rogue` / `independent` *(no `ignoreProposal`; quest synced via `FDEKarliahRomanceQuest.json`)* |
| `FDE Lisette.esp` | Lisette | `Skyrim.esm\|0x013297` | — |
| `FDE Marcurio.esp` | Marcurio | `Skyrim.esm\|0x0B9980` | — |
| `FDE Mjoll.esp` | Mjoll the Lioness | `Skyrim.esm\|0x01336B` | — |
| `FDE Olfina.esp` | Olfina Gray-Mane | `Skyrim.esm\|0x013B9B` | — |
| `FDE Rayya.esp` | Rayya | `HearthFires.esm\|0x005215` | — |
| `FDE Saadia.esp` | Saadia | `Skyrim.esm\|0x013BA2` | `social: nobles` |
| `FDE Selina.esp` | Selina | `CK_Selina_Follower.esp\|0x000808` | *(archetype via `SelinaTypesOverride.json`)* |
| `FDE Senna.esp` | Senna | `Skyrim.esm\|0x0133B7` | — |

---

## 4. Native Zero-ESP Runtime Integrations

In addition to JSON follower/NPC patches, M.A.R.A.S includes native C++ in-memory integrations that activate automatically whenever the target plugin is present in your load order—requiring **zero compatibility `.esp` plugins**:

| Mod (`requiredPlugins`) | What M.A.R.A.S Bridges Automatically |
| :--- | :--- |
| **[FAMILY LIFE - Immersive Dialogue Expansion - Hearthfire](https://www.nexusmods.com/skyrimspecialedition/mods/179647)** (`IDE Hearthfire.esp`) | Syncs IDE's child-count conditions (including Serana's dialogue) to M.A.R.A.S's live household child count; re-parents spouse/follower *"How's `<Child>` doing?"* branches onto `TTM_ChildrenSandbox` with real child display names and round-robin rotation across 3+ children (preserving all voice paths and quickload safety); extends walled-city child banter to Hearthfire manors and custom homes; deterministically assigns IDE personality factions (+ `IvarsteadKlimmekHouseFaction` when *Pensive*) to adopted, biological, and custom children; balances IDE welcome-home events (`Storytelling`, `Questioning`, `Tattling`, `Banter`) + `Spouse` alias sync + Serana's `aaHFSceneAdoptCritter` scene; and runs a future-update health audit with Dashboard warning banners. |
| **M.O.R.W.H.A** (`MORWHA.dll`) | Primary C++ child and adult offspring spawner (`MORWHA_SpawnMortal` / `MORWHA_GrowUpMortal` / `MORWHA_UpdateMortal`) with hereditary parent donor genetics, DPF persistence, automatic Stage 2 Beeing Female child upgrades, in-place maturation of parked physical trainees, and full 3-pillar + Daedric RPG progression without requiring FMR or Beeing Female NG. |
| **[Risa's All In One Menu](https://www.nexusmods.com/skyrimspecialedition/mods/183829)** (`RisaAllInOneMenu.dll`, v7.2.7+) | Registers the M.A.R.A.S. Dashboard (`tetherball88.MARAS.Dashboard`) directly inside Risa's unified menu (supporting both standalone and Journal/TweenMenu compass launches) and frees M.A.R.A.S.'s native `Alt + B` hotkey in memory automatically when Risa suppresses individual mod hotkeys. |

---

> [!TIP]
> **Want to add a patch for another follower?** See [Advanced Configuration & Modding](../modder/ADVANCED_CONFIGURATION_AND_MODDING.md) and [Quest Event Tracker](../modder/QUEST_TRACKER.md) for JSON schemas (`spousesTypes/*.json` and `questEvents/*.json`).
