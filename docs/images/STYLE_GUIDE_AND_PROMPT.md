# M.A.R.A.S — Showcase Image Style Guide & Prompt

Use this prompt and style spec to generate additional showcase cards (for Nexus Mods, GitHub, or release notes) that match `hero_banner.png` and sister mod **M.O.R.W.H.A** while keeping all in-game screenshots **100% authentic and unaltered**.

---

## Reusable Generation Prompt

Copy-paste the prompt below when giving an AI agent a folder of new in-game screenshots:

```text
Create crisp, authentic 2560×1440 (16:9) PNG showcase images (and optional 1300×372 Nexus header) from the unedited in-game screenshots in <FOLDER_PATH> using HTML/CSS/SVG rendered via headless Chrome (zero AI alteration of faces, UI, or textures).

Match the official M.A.R.A.S visual style (sister aesthetic to M.O.R.W.H.A):
- Canvas: 2560×1440, deep obsidian slate gradient (#0d0f15 -> #090b10 -> #07080c) with a subtle warm antique-gold radial top glow (rgba(204, 156, 74, 0.12)) and deep burgundy bottom ambient tint (rgba(44, 24, 30, 0.35)).
- Outer Frame: Double hairline inset border (22px outer + 5px inner) in antique gold (rgba(212, 175, 99, 0.30) and 0.11).
- Typography:
  - Titles / Card Headings / Badges: Cinzel (fallback: Palatino Linotype, Book Antiqua, Georgia, serif), uppercase, wide tracking.
  - Main titles use vertical antique-gold text gradient (#f8e6b8 -> #d8b263 -> #a88038) with a centered fading gold hairline rule underneath.
  - Subtitles / Descriptions / Feature Pills: Inter (fallback: Segoe UI, sans-serif), parchment white (#f4efe6) and muted warm silver (#b7b0a2).
  - Top-right corner watermark: `M.A.R.A.S` in Cinzel, rgba(216, 178, 99, 0.78), letter-spacing 4px.
- Copy & Tone:
  - Keep wording player-friendly and non-technical (avoid technical jargon like "autonomous" or leading with underlying UI requirements like "Magelight UI").
  - Lead with core player features: Romance Anyone, Family & Homes, Living NPC Couples, Dynasty Dashboard (Alt + B), and Integrations (SkyrimNet • Fertility • M.O.R.W.H.A).
- Framing & UI Slicing Rules:
  - Keep 100% of real in-game pixels sharp and unedited.
  - For dashboard screenshots, either frame the full UI window cleanly with `object-fit: contain` (zero clipped edges) OR cut tight, large, readable UI slices (e.g. individual pregnancy/newborn/parent/training cards) rather than shrinking full dashboards into unreadable thumbnails.
  - Crop out stray HUD/compass clutter when framing character portraits, and visually inspect every rendered PNG before finalizing.
```

---

## Established Layout Templates

1. **Hero Family Banner (`hero_banner.png` — `2560×1440` & `nexus_header_1300x372.png`)**
   - Full family/scene portrait with dark obsidian top/bottom scrims, glowing gold `M.A.R.A.S` serif title, subtitle (`Marriage, Affairs, Relationships, Ancestry & Society`), and 4 feature pills.
2. **Before → After Comparison (e.g. Proposals Rejected → Accepted)**
   - Two side-by-side framed scenes joined by a gold `→` medallion with bottom quote bars and status chips.
3. **3- or 4-Stage Lifecycle Flow (e.g. Childhood → Academies → Adult / Pregnancy → Newborn → Naming → M.O.R.W.H.A Adult)**
   - Connected vertical story columns with gold `→` arrows, combining real in-game portraits with tight, readable UI slices.
4. **Dashboard & Society Showcase (2-Column, 2×2 Grid, or Full-Width)**
   - Crisp gold-bordered dashboard frames with bottom caption bars, key-binding badges (`ALT + B`), and 4 bottom feature pills.
