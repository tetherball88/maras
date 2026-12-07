#!/usr/bin/env python3
"""
M.A.R.A.S Plugin & Follower Mod Inspector

Inspects a Skyrim SE plugin (.esp/.esm/.esl), extracted mod directory, or archive
(.zip/.7z/.rar) to report:
  - FOMOD ModuleConfig.xml plugin rename rules
  - TES4 masters and ESL/Small plugin flag
  - Base TESNPC records (local FormID, EditorID, Name, VoiceType, key factions)
  - Placed ACHR -> Base TESNPC mappings
  - FACT, QUST (with stages & VMAD script hints), GLOB, and marriage-related DIAL
  - Optional (--decompile): extracts BSA scripts (BSArch64.exe), decompiles loose
    and BSA .pex scripts (Champollion.exe), and scans all .psc for marriage/romance logic.
"""

import argparse
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zlib

DEFAULT_7Z = r"C:\Program Files\7-Zip\7z.exe"
DEFAULT_BSARCH = r"E:\Skyrim\Tools\SSEEdit\BSArch64.exe"
DEFAULT_CHAMP = r"E:\Skyrim\Tools\Champollion\Champollion.exe"

VANILLA_FACTION_NAMES = {
    0x00019809: "PotentialMarriageFaction",
    0x0005C84D: "PotentialFollowerFaction",
    0x0005C84E: "CurrentFollowerFaction",
    0x000C6472: "PlayerMarriedFaction",
    0x0007431A: "RelationshipCourtingFaction",
    0x00000DB1: "PlayerFaction",
}

ROMANCE_RE = re.compile(
    r"(marry|marri|wedd|spouse|roman|lover|amulet|potentialmarriage|relationshipmarriage|"
    r"playermarried|c6472|19809|propos|courting|engage|fiance|breakup|divorce|matrimon|getmarried)",
    re.I,
)


def parse_esp(path):
    data = open(path, "rb").read()
    masters = []
    tes4_flags = 0
    recs = {"NPC_": [], "QUST": [], "FACT": [], "ACHR": [], "DIAL": [], "GLOB": []}

    def parse_subrecords(buf, rtype, fid, rec_flags):
        nonlocal tes4_flags
        if rtype == "TES4":
            tes4_flags = rec_flags
        p = 0
        edid = ""
        full = ""
        base_fid = None
        factions = []
        voice = 0
        vmad_scripts = []
        stages = []
        fltv = None
        while p + 6 <= len(buf):
            stype = buf[p : p + 4].decode("ascii", errors="replace")
            ssize = struct.unpack_from("<H", buf, p + 4)[0]
            p += 6
            if stype == "XXXX":
                ssize = struct.unpack_from("<I", buf, p)[0]
                p += 4
                stype = buf[p : p + 4].decode("ascii", errors="replace")
                p += 6
            sdata = buf[p : p + ssize]
            p += ssize
            if stype == "MAST" and rtype == "TES4":
                masters.append(sdata.rstrip(b"\x00").decode("utf-8", errors="replace"))
            elif stype == "EDID":
                edid = sdata.rstrip(b"\x00").decode("utf-8", errors="replace")
            elif stype == "FULL" and len(sdata) >= 1 and rtype in ("NPC_", "QUST", "FACT", "DIAL"):
                if len(sdata) == 4 and any(b < 32 or b > 126 for b in sdata[:-1]):
                    full = f"STRID:{struct.unpack('<I', sdata)[0]:08X}"
                else:
                    full = sdata.rstrip(b"\x00").decode("utf-8", errors="replace")
            elif stype == "NAME" and rtype == "ACHR" and len(sdata) == 4:
                base_fid = struct.unpack("<I", sdata)[0]
            elif stype == "SNAM" and rtype == "NPC_" and len(sdata) >= 5:
                factions.append(struct.unpack_from("<Ib", sdata, 0))
            elif stype == "VTCK" and rtype == "NPC_" and len(sdata) == 4:
                voice = struct.unpack("<I", sdata)[0]
            elif stype == "INDX" and rtype == "QUST" and len(sdata) >= 2:
                stages.append(struct.unpack_from("<H", sdata, 0)[0])
            elif stype == "FLTV" and rtype == "GLOB" and len(sdata) == 4:
                fltv = struct.unpack("<f", sdata)[0]
            elif stype == "VMAD":
                vmad_scripts = re.findall(r"[A-Za-z0-9_]{4,60}", sdata.decode("latin1"))
        if rtype in recs:
            recs[rtype].append(
                {
                    "fid": fid,
                    "edid": edid,
                    "full": full,
                    "base": base_fid,
                    "factions": factions,
                    "voice": voice,
                    "stages": sorted(set(stages)),
                    "fltv": fltv,
                    "vmad": vmad_scripts,
                }
            )

    def walk(start, end):
        p = start
        while p + 24 <= end:
            tag = data[p : p + 4].decode("ascii", errors="replace")
            size = struct.unpack_from("<I", data, p + 4)[0]
            if tag == "GRUP":
                walk(p + 24, p + size)
                p += size
            else:
                flags, fid = struct.unpack_from("<II", data, p + 8)
                body = data[p + 24 : p + 24 + size]
                if flags & 0x00040000:
                    try:
                        body = zlib.decompress(body[4:])
                    except zlib.error:
                        p += 24 + size
                        continue
                if tag in ("TES4", "NPC_", "QUST", "FACT", "ACHR", "DIAL", "GLOB"):
                    parse_subrecords(body, tag, fid, flags)
                p += 24 + size

    walk(0, len(data))
    is_esl = bool(tes4_flags & 0x00000200)
    is_esm = bool(tes4_flags & 0x00000001)
    return {"masters": masters, "is_esl": is_esl, "is_esm": is_esm, "recs": recs}


def format_local_id(fid, masters, is_esl):
    mod_idx = (fid >> 24) & 0xFF
    if mod_idx < len(masters):
        return f"{masters[mod_idx]}|0x{fid & 0xFFFFFF:06X}"
    local = fid & 0xFFF if is_esl else fid & 0xFFFFFF
    return f"0x{local:06X}"


def check_fomod_renames(root_dir):
    renames = []
    for r, _, fs in os.walk(root_dir):
        for f in fs:
            if f.lower() == "moduleconfig.xml":
                fp = os.path.join(r, f)
                try:
                    tree = ET.parse(fp)
                    for elem in tree.iter():
                        if elem.tag.lower().endswith("file"):
                            src = elem.attrib.get("source", "")
                            dst = elem.attrib.get("destination", "")
                            if any(src.lower().endswith(ext) for ext in (".esp", ".esm", ".esl")):
                                renames.append((os.path.relpath(fp, root_dir), src, dst or os.path.basename(src)))
                except Exception as exc:
                    renames.append((os.path.relpath(fp, root_dir), f"PARSE_ERROR: {exc}", ""))
    return renames


def print_plugin_report(esp_path, show_all_npcs=False):
    info = parse_esp(esp_path)
    masters = info["masters"]
    is_esl = info["is_esl"]
    recs = info["recs"]

    kind = "ESL/ESPFE" if is_esl else ("ESM" if info["is_esm"] else "ESP")
    print(f"\n==================== {os.path.basename(esp_path)} [{kind}] ====================")
    print(f"Path:    {esp_path}")
    print(f"Masters: {masters}")

    # Build ACHR -> Base map
    base_to_refs = {}
    for achr in recs["ACHR"]:
        if achr["base"] is not None:
            base_to_refs.setdefault(achr["base"], []).append(achr)

    npcs = recs["NPC_"]
    print(f"\n[NPC_ Base Records: {len(npcs)}]")
    shown = 0
    for npc in npcs:
        is_interesting = (
            show_all_npcs
            or len(npcs) <= 25
            or bool(npc["full"])
            and any(f in VANILLA_FACTION_NAMES for f, _ in npc["factions"])
            or npc["fid"] in base_to_refs
        )
        if not is_interesting:
            continue
        shown += 1
        key_facs = [
            f"{VANILLA_FACTION_NAMES[f]}({r})"
            for f, r in npc["factions"]
            if f in VANILLA_FACTION_NAMES
        ]
        voice_str = (
            format_local_id(npc["voice"], masters, is_esl)
            if npc["voice"]
            else "None"
        )
        refs = base_to_refs.get(npc["fid"], [])
        ref_str = ", ".join(
            f"{format_local_id(a['fid'], masters, is_esl)}({a['edid'] or 'Ref'})"
            for a in refs[:4]
        )
        print(
            f"  {format_local_id(npc['fid'], masters, is_esl)} | {npc['edid']} | "
            f"Name={npc['full']!r} | Voice={voice_str} | "
            f"KeyFactions={key_facs}" + (f" | ACHR=[{ref_str}]" if ref_str else "")
        )
    if shown < len(npcs):
        print(f"  ... ({len(npcs) - shown} unnamed/unplaced NPCs omitted; pass --all-npcs to print all)")

    if recs["FACT"]:
        print(f"\n[Custom FACT Records: {len(recs['FACT'])}]")
        for fac in recs["FACT"]:
            print(f"  {format_local_id(fac['fid'], masters, is_esl)} | {fac['edid']} | {fac['full']!r}")

    if recs["QUST"]:
        print(f"\n[QUST Records: {len(recs['QUST'])}]")
        for q in recs["QUST"]:
            st = f"Stages={q['stages']}" if q["stages"] else ""
            vm = f"VMAD={q['vmad'][:5]}" if q["vmad"] else ""
            print(
                f"  {format_local_id(q['fid'], masters, is_esl)} | {q['edid']} | "
                f"Name={q['full']!r} | {st} {vm}".rstrip()
            )

    m_globs = [g for g in recs["GLOB"] if ROMANCE_RE.search(g["edid"])]
    if m_globs:
        print(f"\n[Marriage/Romance GLOB Records: {len(m_globs)} / {len(recs['GLOB'])}]")
        for g in m_globs:
            print(f"  {format_local_id(g['fid'], masters, is_esl)} | {g['edid']} | default={g['fltv']}")

    m_dials = [d for d in recs["DIAL"] if ROMANCE_RE.search(d["edid"] + " " + d["full"])]
    if m_dials:
        print(f"\n[Marriage/Romance DIAL Records: {len(m_dials)}]")
        for d in m_dials[:25]:
            print(f"  {format_local_id(d['fid'], masters, is_esl)} | {d['edid']} | {d['full']!r}")
        if len(m_dials) > 25:
            print(f"  ... ({len(m_dials) - 25} more)")


def scan_and_decompile_scripts(root_dir, work_dir, bsarch_path, champ_path):
    bsas, loose_pex, loose_psc = [], [], []
    for r, _, fs in os.walk(root_dir):
        for f in fs:
            fl = f.lower()
            full = os.path.join(r, f)
            if fl.endswith(".bsa") and "textures" not in fl:
                bsas.append(full)
            elif fl.endswith(".pex"):
                loose_pex.append(full)
            elif fl.endswith(".psc"):
                loose_psc.append(full)

    dec_dir = os.path.join(work_dir, "decompiled_psc")
    os.makedirs(dec_dir, exist_ok=True)

    bsa_pex = []
    if bsas and os.path.isfile(bsarch_path):
        for i, bsa in enumerate(sorted(bsas)):
            unp = os.path.join(work_dir, f"bsa_unpacked_{i}")
            os.makedirs(unp, exist_ok=True)
            subprocess.run([bsarch_path, "unpack", bsa, unp, "-f:scripts"], capture_output=True)
            for r, _, fs in os.walk(unp):
                for f in fs:
                    if f.lower().endswith(".pex"):
                        bsa_pex.append(os.path.join(r, f))
    elif bsas:
        print(f"[WARN] BSArch64 not found at {bsarch_path}; skipping {len(bsas)} BSA(s).")

    all_pex = loose_pex + bsa_pex
    if all_pex and os.path.isfile(champ_path):
        for pex in all_pex:
            subprocess.run([champ_path, pex, "-p", dec_dir], capture_output=True)
    elif all_pex:
        print(f"[WARN] Champollion not found at {champ_path}; skipping {len(all_pex)} .pex file(s).")

    dec_psc = sorted(glob.glob(os.path.join(dec_dir, "*.psc")))
    print(
        f"\n=== SCRIPT SCAN (loose .psc={len(loose_psc)}, loose .pex={len(loose_pex)}, "
        f"BSA .pex={len(bsa_pex)}, decompiled={len(dec_psc)}) ==="
    )
    print(f"Decompiled .psc folder: {dec_dir}")

    seen_names = set()
    for fp in sorted(loose_psc) + dec_psc:
        bn = os.path.basename(fp).lower()
        if bn in seen_names:
            continue
        seen_names.add(bn)
        txt = open(fp, "r", encoding="utf-8", errors="replace").read()
        hits = [
            f"L{idx}: {line.strip()}"
            for idx, line in enumerate(txt.splitlines(), 1)
            if ROMANCE_RE.search(line)
        ]
        if hits:
            print(f"  {os.path.basename(fp)} ({len(hits)} hits):")
            for h in hits[:15]:
                print(f"    {h}")
            if len(hits) > 15:
                print(f"    ... ({len(hits) - 15} more hits)")


def main():
    parser = argparse.ArgumentParser(description="Inspect Skyrim plugins/archives for M.A.R.A.S patching.")
    parser.add_argument("target", help="Path to .esp/.esm/.esl, extracted mod folder, or .zip/.7z/.rar archive.")
    parser.add_argument("--decompile", action="store_true", help="Unpack BSA scripts and decompile .pex via Champollion.")
    parser.add_argument("--all-npcs", action="store_true", help="List every NPC_ record, not just named/placed/factioned ones.")
    parser.add_argument("--out-dir", default="", help="Keep extracted/decompiled files in this directory instead of a temp dir.")
    parser.add_argument("--seven-zip", default=DEFAULT_7Z)
    parser.add_argument("--bsarch", default=DEFAULT_BSARCH)
    parser.add_argument("--champollion", default=DEFAULT_CHAMP)
    args = parser.parse_args()

    target = os.path.abspath(args.target)
    if not os.path.exists(target):
        print(f"ERROR: Path not found: {target}", file=sys.stderr)
        return 1

    temp_dir = None
    work_dir = os.path.abspath(args.out_dir) if args.out_dir else tempfile.mkdtemp(prefix="maras_inspect_")
    if not args.out_dir:
        temp_dir = work_dir
    os.makedirs(work_dir, exist_ok=True)

    try:
        scan_root = target
        esps = []
        if os.path.isfile(target):
            low = target.lower()
            if low.endswith((".esp", ".esm", ".esl")):
                esps = [target]
                scan_root = os.path.dirname(target)
            elif low.endswith((".zip", ".7z", ".rar")):
                if not os.path.isfile(args.seven_zip):
                    print(f"ERROR: 7z.exe not found at {args.seven_zip}", file=sys.stderr)
                    return 1
                ext_dir = os.path.join(work_dir, "extracted")
                os.makedirs(ext_dir, exist_ok=True)
                res = subprocess.run([args.seven_zip, "x", "-y", target, f"-o{ext_dir}"], capture_output=True, text=True)
                if res.returncode != 0:
                    print(f"ERROR: 7z extraction failed:\n{res.stderr}", file=sys.stderr)
                    return 1
                scan_root = ext_dir
            else:
                print(f"ERROR: Unsupported file extension: {target}", file=sys.stderr)
                return 1

        if not esps:
            for r, _, fs in os.walk(scan_root):
                for f in sorted(fs):
                    if f.lower().endswith((".esp", ".esm", ".esl")):
                        esps.append(os.path.join(r, f))

        if os.path.isdir(scan_root):
            renames = check_fomod_renames(scan_root)
            if renames:
                print("=== FOMOD ModuleConfig.xml PLUGIN RULES ===")
                for cfg, src, dst in renames:
                    print(f"  [{cfg}] {src}  -->  {dst}")

        if not esps:
            print("WARNING: No .esp/.esm/.esl files found.")
        for esp in esps:
            print_plugin_report(esp, show_all_npcs=args.all_npcs)

        if args.decompile and os.path.isdir(scan_root):
            scan_and_decompile_scripts(scan_root, work_dir, args.bsarch, args.champollion)
    finally:
        if temp_dir and os.path.isdir(temp_dir):
            shutil.rmtree(temp_dir, ignore_errors=True)

    return 0


if __name__ == "__main__":
    sys.exit(main())
