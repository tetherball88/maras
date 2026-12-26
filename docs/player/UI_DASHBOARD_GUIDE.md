# 🖥️✨ The M.A.R.A.S Dashboard Guide — Your Romance & Household Command Center

Remember the dark ages of Skyrim modding, when checking on your spouses meant scrolling through 47 laggy SkyUI MCM pages while waiting three seconds for each slider to load? 🐢

Say goodbye to all of that! **M.A.R.A.S** features a fast, modern, interactive **In-Game Dashboard** powered by **Magelight UI**. Whether you want to check why your spouse is grumpy, move your family to a new manor, play Cupid with two townsfolk in Whiterun, or inspect the entire province's soap-opera gossip, it's all one keypress away.

---

> [!TIP]
> **Related Player Guides**
> - [💞 Relationship Overview](RELATIONSHIP_OVERVIEW.md) — Dating, marriage, open relationships, cheating drama, and matchmaking rules.
> - [❤️ Affection System Guide](AFFECTION_SYSTEM.md) — How daily moods, gifts, and loneliness decay work.
> - [🎭 Archetypes & Buffs](ARCHETYPES_AND_BUFFS.md) — Social Classes, Skill Types, Temperaments, and how buffs scale.
> - [👶 Fertility Mode Reloaded Guide](FERTILITY_MODE_RELOADED_INTEGRATION_USER_GUIDE.md) — Pregnancy, biological children, and paternity secrets.

---

## 1. Opening & Navigating the Dashboard ⌨️🖱️

- **Open / Close Hotkey**: Press **`Alt + B`** during gameplay (default) to pop open the M.A.R.A.S Dashboard right over your game!
  - *Want a different key?* You can toggle **`Ctrl`**, **`Shift`**, or **`Alt`** modifiers in **Settings $\rightarrow$ General** inside the Dashboard, or set any custom key combo in `Data/SKSE/Plugins/MARAS.ini` (`ToggleUI = Alt+B`) so it never clashes with your other mods!
  - *Using Risa's All In One Menu?* M.A.R.A.S automatically registers its Dashboard with **Risa's All In One Menu** when installed—allowing you to launch M.A.R.A.S from Risa's unified menu and freeing up your native `Alt + B` hotkey automatically without editing `MARAS.ini` (closing with `Escape` still works as usual).
  - *What happened to SkyUI MCM?* On new games, M.A.R.A.S **does not register** a SkyUI MCM menu—every setting lives right here in the M.A.R.A.S Dashboard. *(Legacy saves where `TTM_MCM` was already registered keep a minimal stub displaying your current hotkey and an **Open M.A.R.A.S Dashboard** button.)*
- **Pause / Unpause Game (`⏸️ Pause` / `Paused` Button in Top-Right Header & Auto-Pause Setting)**: In the top-right header bar is a **Pause / Paused** button. Click it anytime to pause or unpause Skyrim while browsing the Dashboard (`Paused` badge lights up in gold when active). Prefer the game to pause automatically every time you open the Dashboard? Enable **Auto-Pause Game on Dashboard Open** in **Settings $\rightarrow$ General**!
- **Full Screen Mode (`⛶` Button & Setting)**: Want the Dashboard to fill your entire monitor instead of floating as a centered window? Click the **Full Screen Mode** toggle button in the top-right header bar (or toggle **Full Screen Mode** in **Settings $\rightarrow$ General**). Your preference is saved automatically with your game!
- **Accessibility — UI & Font Scaling (`- 100% +` Header Control & Slider)**: Playing on a 4K TV, ultrawide monitor, or Steam Deck? Use the quick **`- / 100% / +`** scale buttons in the top-right header bar (or the **UI & Font Scale (Accessibility)** slider in **Settings $\rightarrow$ General**) to scale all fonts, icons, cards, and UI elements proportionally from **75% to 150%**! (Click the percentage readout in the header at any time to reset to `100%`.)
- **In-Game Confirmation Popups (Mouse & Keyboard Navigation)**: Whenever an in-game confirmation popup appears (such as a relationship proposal, breakup/divorce prompt, home selection, or matchmaking review), you can use either your **Mouse** or **Keyboard** (**`WASD`**, **Arrow Keys**, or **`Tab` / `Shift+Tab`** to move between buttons and options, and **`Enter`**, **`Space`**, or **`E`** to select).
- **Secret Visibility Toggle (`Secrets` Button in Top-Left Header Bar)**: By default, the Dashboard launches in **Intrigue Mode (`Secrets Hidden`)** (`EyeOff` icon) so your playthrough stays full of mystery! While secrets are hidden, undiscovered affairs, unannounced NPC pregnancies *(your own unborn pregnancies as a pregnant Player mother still appear while still masking secret paternity)*, secret paternity, secret Beastblood inheritance tied to undiscovered paternity, and hidden affair/paternity records for deceased partners or children are masked across the UI and JSON exports as if no secret exists until discovered or exposed in-game. Want to peek behind the curtain? Click the **`Secrets`** button next to the **M.A.R.A.S** title to switch to **All Secrets Revealed** (`Eye` icon, highlighted bright)—and your choice is saved automatically with your game!
- **Reload Button (`🔄 Reload` Next to `Secrets`)**: Refreshes all relationships, NPC profiles, children, household buffs, and settings directly from SKSE.
- **Children Flee Button (`👶 Send Kids` Next to `Reload`)**: In the top-left header toolbar (visible on every page) is the **`Send Kids`** button. Click it to make every child in your current cell run away from you. They flee through the nearest door, and any child still stuck next to you after about 12 seconds is moved out of the way. **It resets when you change cell**: as soon as you leave the cell you pressed it in, the children go back to normal (press it again in the new cell if needed). You don't always have to press it: M.A.R.A.S **automatically** makes children in the cell flee whenever an **OStim or SexLab** scene starts there, and releases them when the scene ends. Your own children also offer the same thing as a **dialogue option**, so you can trigger it by talking to them without opening the Dashboard. The button is greyed out when you have no children; hover it for a reminder of what it does.
- **Collapsible Sidebar**: On the left side of the window, you'll find the **4 Main Tabs** (**Overview**, **My Household**, **Matchmaking**, and **Settings**), each with its own sub-pages. Click the little sidebar icon at the top-left if you want to collapse the menu into sleek icons for extra screen space!

---

## 2. Tab 1: 📊 Overview — The Skyrim Gossip & Status Hub

The **Overview** tab gives you a bird's-eye view of both your personal love life and every relationship happening across Skyrim:

### 🏠 Dashboard (Home View)
- **Relationship Scoreboard**: Quick stat cards at the top showing how many **Married**, **Dating**, **Lovers**, **Engaged**, and **Divorced** NPCs you have.
- **Top 3 Spouse Hierarchy Podium**: Spotlights your **Lead (`1st`)**, **Second (`2nd`)**, and **Third (`3rd`)** spouses along with their current affection and buffs.
- **Affection Health Overview**: A quick-glance health monitor for all of your partners' mood bars—perfect for spotting who hasn't seen you in 5 days before they slide into *Estranged*!
- **Recent Activity Feed**: Shows the 5 newest relationship events across Skyrim.

### 📜 Activity Feed (Society Chronicle)
- Want the full tea? 🍵 This sub-page logs **every major relationship, family, housing, custody, open-relationship, graduation, and bereavement milestone across Skyrim in chronological order**—filterable by scope (*All*, *My Household*, *NPC Society*), category, and search, with Intrigue Mode secret masking!

### 🔍 Browse NPCs, NPC History Tab & All Pairs
- **Browse NPCs**: A split-screen inspector! Search or filter any NPC on the left, and click them to open their full sheet with their relationship tree, housing/family details, and technical rules.
- **NPC History Tab**: Every NPC (and your Player sheet!) has a dedicated **History** tab showing their personal day-by-day timeline: affection gains/drains (plus today's pending daily breakdown), relationship & proposal events, home moves, spouse hierarchy shifts, child milestones & custody changes, OStim/SexLab/Awww intimate moments, MARAS-generated memories, and (when SkyrimNet is installed) an optional chronological toggle for general SkyrimNet memories—all respecting Intrigue Mode secret masking!
- **All Pairs**: A master table of every couple in the game (both yours and NPC-to-NPC), complete with badges showing their status (`Married`, `Dating`, `Lover`, etc.), whether they're in an **Open Relationship**, or if someone is **Cheating**!

---

## 3. Tab 2: 🏡 My Household — Partners, Kids, Properties & Buffs

Everything under your roof lives here across four sub-pages:

### 💍 Partners
Manage all of your current and former partners in one place:
- Filter by **Married**, **Engaged**, **Dating**, **Lovers**, **Affair Partners**, or **Exes**.
- Promote or demote spouses in your **Spouse Hierarchy (`1st`, `2nd`, `3rd`, `4th+`)**.
- Toggle **Open Relationships** on or off for any committed partner.
- Assign spouses to live in any of your registered **Player Houses**.
- **Remove Relationship Record (`🗑️` Button)**: Accidentally imported a custom follower as a `Lover` on an existing save, or want to completely wipe a relationship or ex-partner record without leaving breakup history behind? Click the **Remove Relationship Record** trash icon on any partner row (also available in **Overview $\rightarrow$ All Pairs**, **NPC Detail $\rightarrow$ Partner Panel**, and **Matchmaking $\rightarrow$ Manual Match**) to cleanly erase the M.A.R.A.S relationship record, history, and affair logs while keeping the NPC registered as a **Candidate**!

### 👶 Children
Your family roster! Tracks **Vanilla/Hearthfire adopted kids**, **biological children** (from *Fertility Mode Reloaded*, *BeeingFemale*, autonomous NPC family scans, or the Dashboard **Make Child** button):
- See every child's life stage badge: **🤰 Expecting / Unborn**, **🍼 Newborn Infant**, **🧸 Child**, **🎓 In Training**, or **⚔️ Adult Offspring**.
- View both their **Biological Parents** (genetic lineage) and their **Official Guardians** (who actually has custody and raises them).
- Spot **Paternity Secrets** (when a partner doesn't know who the real father is, or when a baby looks suspiciously nothing like the spouse!).
- **Make a Child (`👶` Button)**: Click the baby icon on any active opposite-sex romantic partner row in **NPC Detail** (or **+ Make Child** in **Matchmaking $\rightarrow$ Child Adoption**) to create a synthetic biological child record with **Gender** (`Random`, `Boy`, `Girl`), **Starting Stage** (`Unborn`, `Infant`, or `Child` — with automatic native day progression for `Unborn`/`Infant`), optional custom name, and contextual paternity-secret toggle!

### 🏘️ Properties (Player Houses & Shared Spouse Homes)
Your real-estate command center for both your own properties and spouse homes you share:
- **Current Location Banner & Custom House Registration**: Standing inside a modded home whose author forgot to tag `LocTypePlayerHouse`? Click **Drop Player House Marker Here** to register it right at your feet (supports both multi-cell homes with their own location and standalone custom interiors; open Tamriel wilderness is disallowed), or click **Link Current Cell to House** to attach an extra wing/basement cell to an existing home!
- **Capabilities, Beds & Multi-Spouse Shops**: Every house card inspects enabled adult beds, child beds, cooking/alchemy/enchanting/smithing stations, linked interior & outdoor yard cells, **Child Readiness** status, and a **Housed Spouse Shops** summary listing every merchant spouse living there (including shared linked chests when multiple spouses run the same shop type).
- **Tenants, Family Units, Bulk Evacuate & Quick Actions**: Assign or relocate individual spouses, individual sole-custody children, or whole family units (spouse + assigned children — or opt out in **Settings → Children & Pets → Move Spouse & Assigned Children Together** to move married spouses and children between player houses independently), **Evacuate** everyone to another home in one click, **Teleport** to a house, **Summon** tenants home, rename houses inline, move the home marker to your feet, or unregister empty/missing-mod homes.
- **3-Way Spouse Schedule (`Stay` / `Commute` / `Original`)**: In addition to **Stay at Home** and **Original Routine**, spouses living in a house inside their **Home City** unlock **Commute (Off-Work)**—they keep going to their real town shop or daytime city routine and come home to your house to sleep and relax off-work!
- **City Points of Interest & Daytime Outings**: Houses inside cities and towns list nearby markets, plazas, piers, taverns, shops, temples, guilds, and palaces; `Stay at Home` city spouses take personality-weighted daytime outings (`09:00–19:00`) and return home by evening (with live outing badges shown on their tenant row).
- **Custom Child-Support Markers**: For custom homes missing Hearthfire child markers, expand **Custom Child-Support Markers** to drop invisible markers at your feet (`Sandbox Home`, `Bedroom`, `Outside`, `Chores 1/2`, `Doll Marker`) and bind the nearest non-respawning container as a **Child Chest** so children sandbox and use chests there cleanly.
- **Shared Spouse Homes Tab**: View every spouse residence shared with you (`'SPAS'`), **Mark on Map**, **Teleport** straight inside, or **Stop Sharing** whenever you wish *(initiating sharing stays in spouse dialogue)*.

### ⚡ Household Buffs
No calculator required! This page breaks down all **14 Spouse Buffs**:
- **8 Permanent Social Class Buffs** (always active from your spouses, scaled by your Monogamy `2.0x` bonus or Polygamy Hierarchy rank + their Affection mood).
- **6 Follower Combat Skill Buffs** (active when a spouse is traveling with you).
- Shows your **exact combined bonus** for each buff, which spouses are actively contributing right now, and even which spouses sitting at home *could* give you a combat buff if you bring them along on your next dungeon run!

---

## 4. Tab 3: 💘 Matchmaking — Playing Cupid Across Skyrim

Feeling like Mara's personal assistant—or a chaotic soap-opera director? The **Matchmaking** tab has three sub-pages:

### ✨ Manual Match (Play God with Anyone's Love Life)
- Pick **NPC A** on the left and **NPC B** on the right (you can even pick **yourself** or search any NPC in Skyrim's entire database!).
- Instantly set or change their relationship status (**Lover**, **Dating**, **Engaged**, **Married**), break them up (**Ex-Lover**, **Ex-Dating**, **Jilted**, **Divorced**), toggle their **Open Relationship** status, or click **Remove Relationship Record** to wipe the pair's relationship record completely!

### 🤖 LLM Matchmaking *(Requires SkyrimNet)*
- Let the **SkyrimNet AI Game Master** scan Skyrim's singles and couples!
- Run a **Global World Scan** or pick a specific NPC to get tailored romantic suggestions based on their personalities and backgrounds, or click **Scan World Families (Births & Training)** right below it to run an on-demand world family lifecycle scan and review/apply proposed NPC conceptions and guild trainings! *(Playing without SkyrimNet? Trigger **Scan World Families Now** directly from **Settings $\rightarrow$ Matchmaking** or **Settings $\rightarrow$ Children** to review deterministic family proposals inline!)*
- Read the AI's explanation for *why* two NPCs belong together (or why they should break up!), preview or **edit the custom first-person memories** the AI writes for both characters, and click **Apply** to make it canon in your game!

### 🍼 Child Adoption & Make a Child (For You *or* NPC Couples!)
- Want to adopt an eligible child into your own household without hunting down dialogue triggers? Do it right here!
- **Bonus Feature — NPC Couple Adoption**: You can also select any **NPC-to-NPC married couple** and assign an orphan to *their* family! M.A.R.A.S automatically registers them as the child's guardians and relocates the child into the couple's shared home. 🏠💖
- **Make a Child *(Background Lineage Simulation)***: Create a biological child record (`Unborn`, `Infant`, or `Child`) for yourself or any opposite-sex couple right from **Child Adoption**, the **Household Children** card, or any partner row/drawer, with automatic background day-timer progression (`Native Pregnancy Days` / `Native Infancy Days`). *(Note: M.A.R.A.S child creation is purely background record logic—it does **not** replace **Fertility Mode Reloaded** or **Beeing Female NG** and includes no pregnancy belly/body morphs, labor/delivery animations, or fertility cycle mechanics.)*

---

## 5. Deep-Dive Profiles: Clicking on Any NPC (or Child!) 🕵️‍♀️🪪

Clicking on **any NPC's name or card** anywhere in the Dashboard opens their full **Character Detail Page**:

### 🚀 Top-Right Quick Action Bar
- 🧭 **Teleport Player To**: Instantly fast-travel yourself right to that NPC's exact spot in the world!
- 🙋 **Teleport NPC To Player**: Summon a lost spouse, follower, or child right to your feet!
- 💘 **Matchmaking**: Open a dedicated matchmaking pop-up specifically for that NPC.
- 👶 **Spawn Child / Spawn Adult** *(for biological children at Stage 2 or Stage 4)*: Turns an unspawned young child record into a real child actor living in your home, or spawns a graduated Stage 4 adult child as an independent traveling adventurer who roams Skyrim's inns and visits family homes while available for hire as a follower! Clicking spawn automatically closes the Dashboard so the newly arrived child can greet you cleanly in the world.
- ✨ **Evaluate Secret** *(for children with Paternity Secrets + SkyrimNet)*: Ask the SkyrimNet AI to evaluate whether a hidden paternity secret gets discovered!

### 🛠️ What You Can Customize Inside an NPC's Profile
- **Archetype Overrides**: Disagree with how M.A.R.A.S classified an NPC? Use the dropdowns to change their **Social Class**, **Skill Type**, or **Temperament** on the spot!
- **Affection Slider**: View their exact `0–100` Affection score, see how many days it's been since you last visited, or manually slide their affection up or down.
- **Spouse Rank & Housing**: Change a spouse's **Hierarchy Rank**, move them (and their kids!) to a different **Player House**, and choose their routine (**Stay at Home**, **Commute (Off-Work)** when living in their home city, or **Original Routine**).
- **AI Package Inspector**: See the exact Creation Engine AI package the NPC is running right now (great for checking if they're sandboxing at home, following you, or working).
- **Compatibility, Dialogue & Patch Rules**: Inspect the NPC's origin plugin, voice type, auto-detected dialogue expansion, and any bound custom marriage quest hooks, and toggle **Ignore Initial Dialogue**, **Block MARAS Proposal** *(automatically hidden once married/engaged/divorced/jilted with you so divorce & re-marriage work normally)*, and **Custom Greeting / Goodbye** live in-game.
- **Parent & Guardian Slot Swapping** *(on a Child's profile)*: Click any of the parent cards (**Guardian A**, **Guardian B**, **Biological Mother** [female NPCs], **Biological Father** [male NPCs], or **Presumed Father** [male NPCs, visible when secrets are revealed]) to open an inline searchable NPC picker and reassign or clear any guardian or lineage slot on the fly! Children who inherited lycanthropy from werewolf parents also display a **`🐺 Beastblood`** badge *(masked in Intrigue Mode when tied to undiscovered paternity unless a visible parent is a known werewolf)*.
- 🐕 **Child Pet & Critter Manager** *(on your Child's profile)*:
  - See if your child has adopted a **Follower Pet** (like Meeko or a stray dog) or dragged home a **Wild Critter** (like a mudcrab, skeever, or frostbite spider! 🕷️).
  - Click **Dismiss** if you want the critter out of your house, or toggle **Ban Pets / Ban Critters** for that specific child so they never bring another one home!

---

## 6. Tab 4: ⚙️ Settings — Make It Your Own

The **Settings** tab replaces traditional MCM pages with **12 organized sections** grouped into **6 domains** (with instant global search across all settings):

1. 🎛️ **General**: Configure **Interface & Accessibility** (**Language** selector with automatic `Skyrim.ini` detection + **Reload Localization** live-reload button, **Auto-Pause Game on Dashboard Open**, **Full Screen Mode**, and **UI & Font Scale (`75%–150%`)**), change your **Dashboard Hotkey** (and `Ctrl`/`Shift`/`Alt` modifiers), toggle **Player Polygamy**, toggle **Disable Polygamy Quest** (stops/resets *"The Flame Divides Not"* and prevents it starting upon sleep), toggle **Skip Wedding Ceremony**, and adjust the **Affection Decay Multiplier** (`0.0x`–`2.0x`) and **Loneliness Threshold (Days)** (`1d`–`14d`) sliders.
2. ☑️ **Confirmations**: Choose which relationship milestones (*Dating*, *Lover*, *Engaged*, *Married*, *Breakup/Divorce*, *Open/Close*) show an in-game confirmation prompt before happening.
3. 🔖 **Presets & Sharing**: Export your portable gameplay & UI preferences into named `.json` presets (`Data/SKSE/Plugins/MARAS/presets/<name>.json`), switch between saved presets on any save, pin a preset with the **Star** button as your automatic **New-Game Default** (stored in `MARAS.ini` `[Presets] DefaultNewGamePreset` so it applies automatically to new games and first-time saves without modifying shared preset files), **Copy / Import JSON via Windows Clipboard** to transfer settings across MO2 instances or share with other players in two clicks, **Refresh** the folder to detect externally dropped `.json` files without restarting Skyrim, or **Reset to Mod Defaults**. Machine-local hotkeys, language, onboarding, and diagnostic flags are excluded automatically.
4. 💘 **Matchmaking**: Toggle automatic background matchmaking, switch between **LLM Mode** and **Weighted Dice-Roll Mode**, toggle **Evaluation Step**, **LLM-Generated Memories**, and **Review Matchmaking Results in Modal**, set scan intervals, NPC cooldown days, **Allow Cheating / Breakups / Open-Close Modifications**, **7 Sexual Orientation filters**, customize Dice-Roll probability weights, or trigger an immediate **Manual World Scan**.
5. ❤️ **Partner Agency**: Dedicated controls for the **Player-Partner Agency & Infidelity** engine governing your active Main Partners (`Dating`, `Engaged`, `Married`)—toggle **Cheating Agency** and **Open-Relationship Agency**, **SkyrimNet AI Evaluation (Stage 2)**, modal review, **Partner Force-Greet Intents**, and **Home-Arrival Events & Letters**, plus tune temptation/open-lover/breakup multipliers, max secret lovers per partner, loyalty anchors, and relative day thresholds (scaled by your **Loneliness Threshold**).
6. 🎬 **NPC Scenes**: Toggle **Detect Cheating in Intimate Scenes** (records infidelity during active OStim/SexLab sexual scenes while automatically exempting non-consensual assault victims), **Cheating Walk-In Confrontations**, and **Open-Relationship Walk-In Interruptions**, toggle ambient couple banter in the world, set cooldown hours, choose which relationship/cheating scene types can play, and toggle the **15 Location Keyword rules** (so couples banter in taverns, temples, and towns—not in the middle of a bandit cave!).
7. 👶 **Children & Pets**: Set **Child Training Duration (Days)** (default `14` days), **Training Tuition Cost (Gold)** (default `2000` gold), and **Require Faction Membership for Guild Training**, configure **Autonomous World Family Lifecycle** (scheduled NPC couple births & guild apprenticeships, **Allow Safe Vanilla Children in Autonomous Training**, **Unlock Fjotra After *"The Heart of Dibella"***, **Protect Children in Modded Quests**, and a live **Quest-Protected Children** list showing every protected child with one-click **Unblock**, **Ignore Quest**, and **Restore** controls—also available on blocked child profiles and **Child Adoption**—plus per-couple child cap, `Native Pregnancy Days` / `Native Infancy Days` background timers, and **Scan World Families Now**), configure **Divorce Child Custody Policy** (*Prioritize Biological Parent*, *Stay with Mother* / *Stay with Father*, and *Player Custody Override*), and toggle global child pet/critter bans.
8. 🧬 **Fertility**: Tune the **Subtle Physical Trait Formula** (`Base + Days × Daily Growth ≤ Max`), **Phenotype Mismatch Birth Evaluation Chance**, **SkyrimNet AI Evaluation vs. Opt Out of LLM (Use Dice Rolls)**, **Paternity Reveal Chance**, **Presumed Father Breakup / Divorce Chance**, and **Biological Father Step-In Chance**.
9. 🤖 **AI Dialogues**: Set **Allowed Dialogue Target Gender** (*Opposite Gender Only*, *Same Gender Only*, or *All Genders*) and **Minimum Relationship Rank for Dialogue** (`-4` to `4`) for dynamic romance dialogue initiation.
10. 🛡️ **SkyrimNet**: View SkyrimNet DLL connection status, tune **Action Distance Radius (units)**, toggle **Use SkyrimNet Decisions (Jev)** and **LLM-Generated Memories**, or toggle **Simulate Non-SkyrimNet** for testing standard non-AI fallback behavior.
11. 🧩 **Compatibility & Patches**: Configure automatic greeting detection for vanilla-voiced dialogue expansions (ON by default) and all custom-voiced NPCs (OFF by default — bundled custom-marriage follower patches opt in automatically), inspect all active custom follower marriage quest patches (with live stage status, enable/disable switches, and one-click **Sync Now** for completed stages), and toggle per-NPC compatibility flags (**Ignore Initial Dialogue**, **Block MARAS Proposal**, **Custom Greeting / Goodbye**) for any Skyrim NPC—including detected custom-voiced and unregistered followers—persisted globally in `userNpcCompatibility.json`.
12. 🔧 **Cheats & Debug**: Toggle **Always Success Marriage**, **Add Debug Inspection Spell**, and **Simulate Non-SkyrimNet Environment**, configure **SKSE Logging Verbosity Level** and **Log Output Destination**, or export human-readable JSON diagnostic snapshots (**Dump All Stored Data to JSON** and **Dump NPC Index Results** to `Data/SKSE/Plugins/MARAS/dumps/`).

---

## 7. Pro Tip: Resizing & Customizing the Look (`variables.css`) 🎨📏

Playing on a massive 4K TV from the couch and want bigger text? Or playing on a compact laptop screen and want the Dashboard smaller?
- Every single panel, font, icon, and button in the M.A.R.A.S Dashboard scales proportionally from **one single setting**!
- Open `Data/Magelight/MARAS/views/MARAS/variables.css` in any text editor (like Notepad) and change `--ui-font-size: 16px;` to `20px` (bigger) or `14px` (smaller)—the entire window and every icon inside it will scale up or down automatically! You can even tweak the accent colors and panel transparency right in that same file. ✨

