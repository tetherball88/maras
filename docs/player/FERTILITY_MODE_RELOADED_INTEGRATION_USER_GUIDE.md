# 👶🍼 Kids, Adoption & Fertility Guide — Raising a Dynasty (Without Losing Your Mind)

Vanilla Skyrim treats family life like a strict apartment lease: *"Maximum 2 children, maximum 1 dog, maximum 1 pet mudcrab, and nobody ever grows up or has biological babies."* 🚫🏠

**M.A.R.A.S** rips up that lease and throws it into the fires of Red Mountain! Whether you want to adopt every street urchin in Skyrim, raise a biological dynasty with **Fertility Mode Reloaded (FMR)** or **Beeing Female NG**, or watch messy **Secret Paternity** scandals blow up across Whiterun, here is how children and family life work.

---

> [!TIP]
> **Related Player Guides**
> - [🖥️ UI Dashboard Guide](UI_DASHBOARD_GUIDE.md) — How to manage your children, pets, adoptions, and paternity secrets in the Dashboard (`Alt + B`).
> - [💞 Relationship Overview](RELATIONSHIP_OVERVIEW.md) — Marriage, polygamy, cheating, and matchmaking.
> - [❤️ Affection System Guide](AFFECTION_SYSTEM.md) — How pregnancy, childbirth, and adoption boost your partner's love.

---

## 1. The Short & Sweet Version ⚡

- **Unlimited Kids**: No cap of 2 (vanilla) or 6 (Hearthfire Multiple Adoptions). Adopt or give birth to as many kids as your houses (and your PC's CPU!) can handle.
- **Three Ways to Grow Your Family**:
  1. 🧸 **Adoption (Works Out of the Box!)**: Adopt street urchins (Lucia, Sofie, Blaise, Alesan), Honorhall orphans, or modded adoptable kids—either through dialogue (including directly into **custom modded homes** registered in M.A.R.A.S without needing to buy a vanilla house first!) or with one click in the **Dashboard $\rightarrow$ Matchmaking $\rightarrow$ Child Adoption** tab! *(Tip: if a custom child mod places a non-persistent kid outdoors in an exterior cell, walk near them once so Skyrim loads them and they appear in the Adoption tab automatically.)*
  2. 👶 **Native M.A.R.A.S Children (Background Record Simulation — Does *Not* Replace Fertility Mods!)**: Click **Make a Child** on any opposite-sex partner row in the Dashboard (or in **Matchmaking $\rightarrow$ Child Adoption**) to create a biological child record directly—choose **Random / Boy / Girl**, starting stage (**Unborn**, **Infant**, or **Child**), optional custom name, and optional paternity secrecy. M.A.R.A.S automatically advances native Unborn $\rightarrow$ Infant $\rightarrow$ Child records on background day timers (`nativePregnancyDays` / `nativeInfancyDays`), and autonomous NPC couples across Skyrim can also conceive and send their own kids to guild training. **Important:** Native M.A.R.A.S child creation is **purely background data/lineage logic**—it does **not** add pregnancy body/belly morphs, labor or delivery animations, menstrual/fertility cycles, contraception, or physical baby items.
  3. 🤰 **Full Fertility Mod Integration (For Real In-World Pregnancies & Delivery)**: If you want physical pregnancy body/belly scaling, organic intimacy-driven conception cycles, labor & delivery animations, physical infants, and twins/triplets, install **Fertility Mode Reloaded (FMR v1.0.7+)** or **Beeing Female NG (v3.6.4+)** alongside M.A.R.A.S!
- **Every Kid Gets Their Own Pets**: No more siblings fighting over a single fox—every child can have their own **Dog** and their own **Woodland Critter**.
- **Secret Dads & Custody Battles**: If a baby's real father isn't the mother's spouse, M.A.R.A.S tracks the **Paternity Secret**—and if the marriage ends in divorce, custody rules decide who gets the kids!

> [!WARNING]
> **Critical Version Requirements:**
> When using an optional fertility engine, the following minimum versions are **strictly required**:
> - **Fertility Mode Reloaded (FMR)**: **v1.0.7 or higher**
> - **Beeing Female NG**: **v3.6.4 or higher**
>
> Older versions lack essential lifecycle ModEvents and parameter payloads required for M.A.R.A.S.'s pregnancy and child lifecycle integration.

---

## 2. "Paper Kids" vs. "Real Walking Kids" 📝🏃‍♂️

Most fertility mods don't spawn a 3D toddler the second a baby is born—they track babies as data records or inventory items first. M.A.R.A.S bridges both worlds seamlessly:

| Kid Type | What It Means | Where You'll See Them |
| :--- | :--- | :--- |
| 📝 **"Paper Kids"** *(Unspawned Records)* | They exist in M.A.R.A.S with a name, age, race, biological parents, and guardians, but don't have a 3D body walking around yet. | Inside the **M.A.R.A.S Dashboard** (`My Household -> Children`), and **SkyrimNet AI** NPCs know all about them and talk about them! |
| 🏃‍♂️ **"Real Kids"** *(Spawned Actors)* | A physical child (or grown-up adult follower!) walking around Skyrim. | Living in your homes, playing tag, doing chores, or fighting beside you as an adult follower! |

> [!TIP]
> **The One-Click `Spawn Child` Button! (Don't Use FMR / Beeing Female MCM Child Buttons)**
> Have a biological child who reached the `🧸 Child (Unspawned)` stage? Open their profile in the **M.A.R.A.S Dashboard (`Alt + B`)** and click **`Spawn Child`** (or **`Send to Training`** / **`Spawn Adult`**)! If you accidentally click the old child adoption, training, summon, or grow buttons inside the **Fertility Mode Reloaded** or **Beeing Female NG** MCM menus, M.A.R.A.S will automatically block that click before any gold is spent or actors are broken and pop up a helpful shortcut to open the **M.A.R.A.S Dashboard** instead. ✨

---

## 3. Life Under Your Roof: Guardians, Chores & Pets 🏡🐕

### 👨‍👩‍👧 Biological Parents vs. Official Guardians
M.A.R.A.S separates **Biological Parents** *(whose DNA made the kid)* from **Official Guardians** *(who actually raises the kid)*:
- **Single Spouse**: Any child you adopt or bring home is automatically co-parented by your spouse.
- **Multiple Spouses (Polygamy)**: You choose which spouse is assigned to co-parent and look after the child!
- **Biological Mother Priority**: If one of your spouses gives birth to a baby, that child is automatically assigned to their biological mother.
- **Single Parent (Unmarried Dragonborn)**: Not married? No problem! You can adopt and assign kids directly to any of your Player Houses on your own.

### 🎮 What Your Kids Do at Home
Your children behave just like lively Hearthfire kids—and a little smarter:
- **Attention-Hungry Greetings (With 1-Day Cooldown)**: When you come home from an adventure, M.A.R.A.S checks which child you haven't talked to in the longest time and sends *them* running up to greet you first (with a **1 in-game day per-house cooldown** so stepping out and right back in won't spam greetings, and excluding player-born children from *"thank you for adopting me"* intros!).
- **Classic Hearthfire Kid Life + Native *FAMILY LIFE (IDE Hearthfire)* Integration**: Your kids ask for allowance, accept gifts (sweetrolls, wooden swords, dolls, clothes), play tag and hide-and-seek, do household chores, and chat with their siblings when 2+ kids live under the same roof. If you also install **[FAMILY LIFE - Immersive Dialogue Expansion - Hearthfire](https://www.nexusmods.com/skyrimspecialedition/mods/179647)** (`IDE Hearthfire.esp`), M.A.R.A.S integrates it **natively in memory with zero patch `.esp` needed**—giving every adopted and biological child a personality archetype, weaving IDE storytelling/questioning/tattling/banter greetings into welcome-home visits, rotating spouse *"How's `<Child>` doing?"* topics across 3+ children with real names, and unlocking banter in Hearthfire manors and custom homes!
- **Spouse Housing & The "Stay at Home" Toggle**:
  - A spouse who is looking after a child **must** stay assigned to a Player House (you can't leave the kids home alone with no address!).
  - *Don't want your spouse stuck indoors 24/7?* Uncheck **"Stay at Home"** on the spouse's Dashboard profile! They'll still be the child's guardian, but they'll go back to running their town shop or daily routine during the day.

### 🦊 Pets & Woodland Critters (One Per Kid!)
In vanilla Skyrim, your entire household had to share **1 dog** and **1 wild critter**. In M.A.R.A.S, **every single child can own 1 Follower Pet AND 1 Woodland Critter**!
- **Saying "No!" Has a 15-Day Cooldown**: If you tell a child they can't keep a stray dog or mudcrab (or if their pet Tragically Meets a Sabre Cat), that child will wait **15 in-game days** before asking for another one.
- **Evicting & Banning Critters**: Did your kid bring home a giant **Frostbite Spider** and you hate looking at it? 🕷️ Open your child's profile in the **Dashboard**, click **Dismiss** to banish the critter immediately, and toggle **Ban Critters** (or **Ban Pets**) for that child—or turn pets/critters off globally in **Settings $\rightarrow$ Children & Pets**!

### ⚠️ The 20-Kid Sanity Rule (Don't Melt Breezehome!)
While M.A.R.A.S has **no limit** on how many children you can have across Skyrim, Skyrim's 2011 game engine still has feelings:
- Up to **20 children per house** get full interactive quest scenes (force-greetings, chores, gift animations).
- Any children beyond **#20 in the same house** simply hang out and sandbox peacefully around the house so your game doesn't lag. (Spread your big family across multiple castles and manors!)

---

## 4. Kids in NPC Households & The Orphanage Safety Net 🏘️⛪

NPC couples across Skyrim can also have biological babies or adopt children (you can even assign orphans to NPC couples in **Dashboard $\rightarrow$ Matchmaking $\rightarrow$ Child Adoption**!):
- **Who They Live With**: NPC kids live with their **mother** by default, or with their **father** if the mother isn't around.
- **Safe Vanilla Children Grow Up Too (With Full Quest Protection!)**: By default (**Allow Safe Vanilla Children in Autonomous Training** in **Settings $\rightarrow$ Children & Pets**), safe non-quest vanilla children who live with NPC parents (such as Mila, Dorthe, Sissel, Britte, or Knud) can also enroll in guild training academies and grow up into adult adventurers! Any child tied to an incomplete or active quest—such as **Aventus Aretino** before finishing *Innocence Lost*, **Nelkir/Frothar/Dagny** before *The Whispering Door*, **Haming** before *Unbound*, **Svari** before *Return to Grace*, **Braith & Lars** while *Bullying Braith* is active, **Babette**, **Helgi**, or modded quest children—is **automatically protected** from adoption, player-house relocation, and training (with clear tooltips and a live **Quest-Protected Children** list in Settings). **Fjotra** stays protected at Markarth's Temple of Dibella as the Sybil even after *The Heart of Dibella*, unless you enable **Unlock Fjotra After *"The Heart of Dibella"*** in **Settings $\rightarrow$ Children & Pets**!
- **The Honorhall Orphanage Safety Net**: Skyrim is a dangerous place. If **both parents of an NPC child die** (from dragon attacks, vampires, or an "accidental" stray Fireball), the orphaned child automatically packs their bags and moves to **Honorhall Orphanage in Riften**, where you—or another NPC couple—can adopt them! 🥺💖

---

## 5. Divorce & Child Custody Battles ⚖️💔

When a marriage ends in divorce, who gets the kids? M.A.R.A.S resolves custody step-by-step using rules you can customize in **Dashboard $\rightarrow$ Settings $\rightarrow$ Children & Pets**:

1. 🧬 **Step 1: Biological Parent First** *(Toggleable)*
   - If one partner is the child's **biological parent** and the other is an adoptive step-parent, the biological parent automatically wins custody.
2. 👑 **Step 2: Your Personal Custody Rule** *(When YOU Divorce a Spouse)*
   - **Always with Player**: The kids stay in your household.
   - **Never with Player**: Your ex-spouse takes the kids with them when they move out *(and M.A.R.A.S cleanly restores the child's original town factions!)*.
   - **Use Gender Policy**: Passes the decision down to Step 3.
3. 🚻 **Step 3: Gender Custody Policy** *(For Male + Female Couples)*
   - Choose whether children default to **Stay with Mother** *(default)* or **Stay with Father**.
4. 🪙 **Step 4: The 50/50 Coin Flip** *(For Same-Sex Couples)*
   - If none of the rules above break the tie, M.A.R.A.S flips a fair 50/50 coin!

---

## 6. Secret Dads & Paternity Bombshells 🕵️‍♂️💣

What happens when a married (or dating/engaged) woman gets pregnant by someone who is **not** her committed partner?
M.A.R.A.S automatically creates a **Paternity Secret**!
- **Early Pregnancy (Keeping It Quiet)**: Right after conception, **neither her partner nor the biological father even knows she is pregnant yet**! With SkyrimNet AI, the mother can keep the pregnancy quiet while she decides what to do, tell the biological father in private, confess the affair to her partner, or **announce the pregnancy to her partner while letting him believe the baby is his**.
- **When the Belly Shows (2nd Trimester)**: Pregnancy isn't something you can hide forever! Once her belly becomes visibly rounded in the 2nd trimester (or she gives birth) and she still hasn't told her partner, her partner automatically notices she is pregnant and naturally assumes the baby is his—while the true biological father remains in the dark unless someone tells him!

### 🔍 How the Secret Comes Out
- **The Ticking Clock**: Every day that passes as the child grows older increases the chance that someone connects the dots.
- **Wait... Why Does Our Baby Have Cat Ears?! (`Phenotype Mismatch`)**: If the child's race/appearance obviously doesn't match the presumed father, the daily chance of discovery **skyrockets**! 🐱👀
- **With SkyrimNet AI**: The mother can confess the truth in conversation, either father can start asking pointed questions to investigate, or you can click **`Evaluate Secret`** right on the child's Dashboard profile!
- **Without SkyrimNet AI**: M.A.R.A.S rolls behind-the-scenes dice each day using your **Settings $\rightarrow$ Fertility** probabilities.

### 💥 The Fallout & "Real Dad Steps Up"
When a paternity secret blows open:
1. **Emotional Earthquake**: The deceived partner suffers a massive **`-30` to `-40` Affection** drop (while a biological father learning he has a secret child gains **`+15` Affection**!).
2. **Forgiveness or Divorce**: The betrayed partner decides whether to forgive and raise the child anyway, or **divorce the mother on the spot**.
3. **Does the Real Father Step In?**: If the deceived partner walks out, M.A.R.A.S checks whether the **true biological father steps up**! If he does (and isn't already her ex-husband!), he marries the mother and welcomes her and the child into his household.
4. **Divorce Exposes Everything**: If a couple divorces for *any* reason, **all hidden paternity secrets between them are revealed immediately**!

### 🐺 Inherited Beastblood, Intrigue Mode & Deceased Secrecy
- **Werewolf Inheritance (`50%` / `100%`)**: When a child is registered or grows up, M.A.R.A.S checks their biological parents' werewolf status: if **both** biological parents are werewolves, the child inherits **Hircine's Beastblood (`100%`)**; if **one** biological parent is a werewolf, the child has a **`50%`** inheritance chance! Children with Beastblood display a **`🐺 Beastblood`** badge and unlock the **2 Werewolf Pack training paths** (*Frostmoon Crag* & *The Underforge*).
- **Beastblood Secrecy in Intrigue Mode**: While the Dashboard is in its default **Intrigue Mode (`Secrets` hidden)**, if a child inherited Beastblood from a **secret werewolf biological father** whose paternity has not yet been discovered, their `🐺 Beastblood` badge (and Werewolf Pack training eligibility) stays hidden unless a visible parent (biological mother or presumed father) is also a known werewolf—until the truth comes out or you toggle **`Secrets`** on!
- **Deceased Partner & Child Secrecy**: Unannounced secret NPC pregnancies are hidden in Intrigue Mode *(while a pregnant Player mother's own unborn record stays listed with hidden paternity masked)*. Likewise, if a partner or child dies, M.A.R.A.S keeps Intrigue Mode active on their archived records—undiscovered secret affairs on deceased partners and undiscovered biological paternity on deceased children remain masked unless revealed!

---

## 7. Fertility Mode Reloaded (FMR) & Beeing Female NG Integration 🤰🧬

M.A.R.A.S doesn't replace your fertility mod's pregnancy cycles—instead, it listens to **Fertility Mode Reloaded (FMR)** and **Beeing Female NG** events and turns every pregnancy into a full family story:

| Life Stage Badge | What's Happening in Your Game |
| :--- | :--- |
| 🤰 **Expecting / Unborn** | Conception! M.A.R.A.S records the mother, bio-father (supporting **twins & triplets**—even multi-father twins in Beeing Female NG!), and checks if it's a Paternity Secret. Gives **`+20` Affection**! *(If a pregnancy is terminated early, the record is cleanly removed.)* |
| 🍼 **Newborn Infant** | Birth! The baby arrives (`+25` Affection, plus `+10` per extra twin/triplet!) and is tracked as a newborn infant. In **Beeing Female NG**, player-household births automatically open the **M.A.R.A.S Child Naming Modal** across all BF birth modes (Actor, Carried Baby Item, Soul Gem, or None); scaled-down BF infant actors stay non-conversational (no premature child dialogue or 8–11yo bio) while living at home until they finish scaling up to normal child height—or click **`Grow to Young Child`** on their Dashboard profile anytime to grow them early! |
| 🧸 **Child** | The baby grows into a child (`+10` Affection)! In **Fertility Mode Reloaded**, M.A.R.A.S automatically replaces UIExtensions' clunky list popup with a clean **M.A.R.A.S Child Naming Modal** where you can type any custom name or pick from lore-friendly racial names; NPC couples' kids automatically get a **lore-friendly racial name**. You can click **`Spawn Child`** in the Dashboard to bring them into your home, or send them straight to training! |
| 🎓 **In Training** | Send your child (whether unspawned *or* already walking around your house!) off to train across **22 Skyrim & Tamrielic Academies, Guilds, Temples, Daedric Shrines & Werewolf Packs** (*Arcane Evoker at College of Winterhold*, *Shield-Brother Vanguard at Jorrvaskr*, *Shadowfoot Infiltrator at The Cistern*, *Dark Brotherhood Silencer at The Sanctuary*, *Spellsword Skald at The Bards College*, *Stormcloak Shock-Trooper at Palace of the Kings*, *Imperial Praetorian at Castle Dour*, *Akaviri Dragonguard at Sky Haven Temple*, *Dawnguard Inquisitor at Fort Dawnguard*, *Whispers Necromancer at College of Whispers*, *Paladin of Stendarr at Stendarr's Beacon*, *Cleric of Kynareth at Temple of Kynareth*, *Telvanni Spellwright at House Telvanni*, *Julianos Mindweaver at School of Julianos*, *Synod Warmage at The Synod Conclave*, *Guild Wardenscout at Fighters Guild*, **4 Daedric Covenant paths**: *Meridian Dawnbringer at Shrine of Meridia*, *Boethian Shadowblade at Sacellum of Boethiah*, *Nightingale Sentinel at Nightingale Hall*, *Coldharbour Dreadknight at Shrine of Molag Bal*, plus **2 Beastblood-locked Werewolf Pack paths**: *Primal Pack Hunter at Frostmoon Crag* and *Primal Pack Berserker at The Underforge*—built on **19 distinct Skyrim class archetypes** across **5 Skill Types** and extendable via `.yaml` drop-ins in `Data/SKSE/Plugins/MARAS/childTraining/`!). Each institution has its own **tiered tuition multiplier (`1.00x` to `3.25x`)**, and parents or guardians who belong to an academy's faction/circle grant automatic tuition discounts (**`-10%` Member / `-25%` Leader**)! If your child was already spawned as a young child and you have an adult child spawner installed (*M.O.R.W.H.A*, *Fertility Mode Reloaded*, or *Beeing Female NG* with an adult actor pack), sending them to one of the **11 in-world Skyrim sanctuaries & guild halls** (*College of Winterhold, Jorrvaskr, The Cistern, Dark Brotherhood Sanctuary, Bards College, Palace of the Kings, Castle Dour, Sky Haven Temple, Fort Dawnguard, Temple of Kynareth, Nightingale Hall*) physically relocates them there so you can visit them while they study (distant/secret orders train off-map while preserving their **SkyrimNet AI** childhood biography). Training takes **14 days** by default and costs a base tuition of **2,000 gold** *(both configurable—along with **Require Faction Membership for Guild Training**—in **Settings $\rightarrow$ Children & Pets**, or click **`Complete Training Early`** anytime)*! |
| ⚔️ **Adult Offspring** | Once training finishes (`+15` Affection), click **`Spawn Adult`** on their Dashboard profile! M.A.R.A.S spawns their grown-up adult adventurer with **inherited hair/eye color & height from their biological parents**, **social class & pocket gold from their guardians**, **full class skills, combat style, spells & gear from their academy**, inherited **Beastblood** powers if applicable, plus one of **12 Daedric Champion Lineage Blessings** if you are a Daedric Champion! They also carry over their childhood **SkyrimNet AI** biography so they remember growing up with you, and set out into Skyrim as an **independent traveling adventurer** who walks between inns, cities, and family homes and is ready to be recruited as your follower! |

---

## 8. Installing Mid-Playthrough? How Migration Works 🔄💾

Already have adopted kids or FMR/Beeing Female babies on your current save? M.A.R.A.S automatically imports them when you load your game:
1. **Vanilla & Hearthfire Adopted Kids**: Automatically imports your existing adopted children, your spouse, and your home, then cleanly shuts down the old capped Hearthfire adoption quests so you can keep adopting more!
2. **Beeing Female NG & FMR Babies**: Automatically imports active pregnancies (every baby with its own father), carried baby items, existing child actors and recent births.
   - **Beeing Female NG children**: M.A.R.A.S. looks after your Beeing Female children's daily behavior (home routines, staying out of follower mode) and Beeing Female's own child conversation menu is switched off in favor of M.A.R.A.S.'s family dialogue. Beeing Female still grows them up and can turn them into adults.
   - *(One tiny FMR quirk to know: Because FMR itself only saves the most recent birth per mother and doesn't save which mother gave birth to which older named child in its list, if you had lots of kids across multiple wives *before* installing M.A.R.A.S, double-check their assigned mothers in the Dashboard!)* 😉
