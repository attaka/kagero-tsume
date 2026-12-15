#!/usr/bin/env python3
"""
Kagero-Tsume 作意手順・PV 比較ベンチマークスクリプト

ローカルの看寿賞 KIF データベース（既定: ~/Documents/Codex/2026-12-15/mac-kif/看寿賞棋譜）と
ベンチマークマニフェスト（既定: /tmp/kagero-bench/rt_bench_manifest.json）を参照し、
kagero_tsume の出力 PV（厳密 PV / 無駄合除外 PV）を作意手順と 1 手単位で比較・保存する。

※ 非公開 SFEN / KIF データはリポジトリに含めず、ローカルパス参照＋/tmp 出力のみを行う。
"""

import argparse
import json
import os
import pwd
import re
import subprocess
import sys
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

KIF_REL_PATH = os.path.join("Documents", "Codex", "2026-12-15", "mac-kif", "看寿賞棋譜")


def _default_kif_dir() -> str:
    env_dir = os.environ.get("KAGERO_KIF_DIR")
    if env_dir:
        return env_dir
    for base in (os.path.expanduser("~"), pwd.getpwuid(os.getuid()).pw_dir):
        cand = os.path.join(base, KIF_REL_PATH)
        if os.path.isdir(cand):
            return cand
    return os.path.join(os.path.expanduser("~"), KIF_REL_PATH)


DEFAULT_KIF_DIR = _default_kif_dir()
DEFAULT_MANIFEST = os.environ.get(
    "KAGERO_BENCH_MANIFEST",
    "/tmp/kagero-bench/rt_bench_manifest.json",
)
DEFAULT_BIN = os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "kagero_tsume"
)

FW_FILE = str.maketrans("１２３４５６７８９", "123456789")
KANJI_RANK = {
    "一": "a", "二": "b", "三": "c", "四": "d", "五": "e",
    "六": "f", "七": "g", "八": "h", "九": "i",
}
NUM_RANK = {
    "1": "a", "2": "b", "3": "c", "4": "d", "5": "e",
    "6": "f", "7": "g", "8": "h", "9": "i",
}
DROP_PIECE = {"歩": "P", "香": "L", "桂": "N", "銀": "S", "金": "G", "角": "B", "飛": "R"}

KIF_MOVE_RE = re.compile(r"^\s*(\d+)\s+([^\s(]+(?:\u3000[^\s(]+)?)(?:\((\d)(\d)\))?")

VERDICT_RE = re.compile(
    r"Verdict\s*:\s*(\S+)\s*\(verified=(\S+),\s*plies=(\d+),\s*shortest=(\S+)\)\s*claim=(\S+)\s*surplus=(\S+)(?:\s*surplus_r=(\d+))?"
)
VERDICT_OTHER_RE = re.compile(r"Verdict\s*:\s*(NO_MATE|UNKNOWN)")
NOMUDAAI_RE = re.compile(
    r"NoMudaai:\s*plies=(\d+)\s*claim=(\S+)\s*method=(\S+)\s*surplus=(\S+)\s*\(removed_pairs=(\d+),\s*cut_plies=(\d+),\s*nominal_nodes=(\d+)\)(?:\s*surplus_r=(\d+))?"
)
PV_JP_RE = re.compile(r"^PV \(JP\)\s*:\s*(.*)$", re.MULTILINE)
PV_USI_RE = re.compile(r"^PV \(USI\):\s*(.*)$", re.MULTILINE)
NM_PV_JP_RE = re.compile(r"^PV \(NoMudaai JP\)\s*:\s*(.*)$", re.MULTILINE)
NM_PV_USI_RE = re.compile(r"^PV \(NoMudaai USI\):\s*(.*)$", re.MULTILINE)
STATS_RE = re.compile(r"Stats\s*:.*time=([0-9.]+)ms")


def parse_kif_main_line(path: str):
    """KIF ファイルから本手順（変化以前）の USI リストと日本語表記リストを抽出する。"""
    with open(path, "rb") as f:
        raw = f.read()
    txt = None
    for enc in ("cp932", "shift_jis", "utf-8"):
        try:
            txt = raw.decode(enc)
            break
        except UnicodeDecodeError:
            pass
    if txt is None:
        return None, None

    moves_usi = []
    moves_jp = []
    prev_to = None
    in_moves = False
    for line in txt.splitlines():
        s = line.strip()
        if s.startswith("手数----"):
            in_moves = True
            continue
        if not in_moves:
            continue
        if s.startswith("変化：") or s.startswith("変化:"):
            break
        if not s or s.startswith("*") or s.startswith("#"):
            continue
        m = KIF_MOVE_RE.match(line)
        if not m:
            continue
        ply = int(m.group(1))
        body = m.group(2).replace("\u3000", "")
        ff, fr = m.group(3), m.group(4)
        if body in ("詰み", "投了", "中断", "千日手", "持将棋", "反則勝ち", "反則負け"):
            break

        if body.startswith("同"):
            to_sq = prev_to
            rest = body[1:]
        else:
            f_ch = body[0].translate(FW_FILE)
            r_ch = KANJI_RANK.get(body[1])
            if not r_ch or not f_ch.isdigit():
                raise ValueError(f"Cannot parse destination in {path}: {line!r}")
            to_sq = f_ch + r_ch
            rest = body[2:]
        prev_to = to_sq

        if "打" in rest:
            p_char = rest[0]
            usi = f"{DROP_PIECE[p_char]}*{to_sq}"
        else:
            if not ff or not fr:
                raise ValueError(f"Missing origin square in {path}: {line!r}")
            from_sq = ff + NUM_RANK[fr]
            promo = "+" if rest.endswith("成") and not rest.endswith("不成") else ""
            usi = f"{from_sq}{to_sq}{promo}"

        moves_usi.append(usi)
        moves_jp.append(("▲" if ply % 2 == 1 else "△") + body)
    return moves_usi, moves_jp


def solve_one(case: dict, args) -> dict:
    cid = case["id"]
    sakui = int(case.get("sakui_plies", case.get("nominal", 0)))
    band = case.get("band", "")
    cmd = [
        args.bin,
        "--sfen", case["sfen"],
        "--shortest",
        "--nodes", str(args.nodes),
    ]
    if args.threads > 1:
        cmd.extend(["--threads", str(args.threads)])
    if args.tt_mb:
        cmd.extend(["--tt-mb", str(args.tt_mb)])
    if args.extra_args:
        cmd.extend(args.extra_args.split())

    t0 = time.monotonic()
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=args.timeout)
        elapsed_ms = (time.monotonic() - t0) * 1000.0
        out = p.stdout
        vm = VERDICT_RE.search(out)
        vo = VERDICT_OTHER_RE.search(out)
        nm = NOMUDAAI_RE.search(out)
        sm = STATS_RE.search(out)
        m_pv_jp = PV_JP_RE.search(out)
        m_pv_usi = PV_USI_RE.search(out)
        m_nm_jp = NM_PV_JP_RE.search(out)
        m_nm_usi = NM_PV_USI_RE.search(out)

        res = {
            "id": cid,
            "band": band,
            "sakui": sakui,
            "timeout": False,
            "rc": p.returncode,
            "wall_ms": round(elapsed_ms, 1),
            "stat_ms": float(sm.group(1)) if sm else round(elapsed_ms, 1),
        }
        if vm:
            res.update({
                "verdict": vm.group(1),
                "verified": vm.group(2),
                "strict_plies": int(vm.group(3)),
                "shortest": vm.group(4),
                "strict_claim": vm.group(5),
                "strict_surplus": vm.group(6),
                "strict_surplus_r": int(vm.group(7)) if vm.group(7) is not None else None,
            })
        else:
            res.update({
                "verdict": vo.group(1) if vo else "PARSE_ERR",
                "verified": "NO",
                "strict_plies": 0,
                "shortest": "NO",
                "strict_claim": "",
                "strict_surplus": "",
                "strict_surplus_r": None,
            })
        res["pv_jp"] = m_pv_jp.group(1).strip() if m_pv_jp else ""
        res["pv_usi"] = m_pv_usi.group(1).strip() if m_pv_usi else ""

        if nm:
            res.update({
                "nm_plies": int(nm.group(1)),
                "nm_claim": nm.group(2),
                "method": nm.group(3),
                "nm_surplus": nm.group(4),
                "removed_pairs": int(nm.group(5)),
                "cut_plies": int(nm.group(6)),
                "nom_nodes": int(nm.group(7)),
                "nm_surplus_r": int(nm.group(8)) if nm.group(8) is not None else None,
                "nm_pv_jp": m_nm_jp.group(1).strip() if m_nm_jp else res["pv_jp"],
                "nm_pv_usi": m_nm_usi.group(1).strip() if m_nm_usi else res["pv_usi"],
            })
        else:
            res.update({
                "nm_plies": res["strict_plies"],
                "nm_claim": "",
                "method": "none",
                "nm_surplus": res["strict_surplus"],
                "removed_pairs": 0,
                "cut_plies": 0,
                "nom_nodes": 0,
                "nm_surplus_r": res["strict_surplus_r"],
                "nm_pv_jp": res["pv_jp"],
                "nm_pv_usi": res["pv_usi"],
            })
    except subprocess.TimeoutExpired:
        res = {
            "id": cid,
            "band": band,
            "sakui": sakui,
            "timeout": True,
            "rc": -1,
            "wall_ms": round(args.timeout * 1000.0, 1),
            "stat_ms": round(args.timeout * 1000.0, 1),
            "verdict": "TIMEOUT",
            "verified": "NO",
            "strict_plies": 0,
            "shortest": "NO",
            "strict_claim": "",
            "strict_surplus": "",
            "strict_surplus_r": None,
            "pv_jp": "",
            "pv_usi": "",
            "nm_plies": 0,
            "nm_claim": "",
            "method": "timeout",
            "nm_surplus": "",
            "removed_pairs": 0,
            "cut_plies": 0,
            "nom_nodes": 0,
            "nm_surplus_r": None,
            "nm_pv_jp": "",
            "nm_pv_usi": "",
        }

    if res["timeout"]:
        res["cause"] = "TIMEOUT"
    elif res["verdict"] != "MATE" or res["verified"] != "YES":
        res["cause"] = "UNPROVED"
    elif res["nm_plies"] == sakui:
        res["cause"] = "MATCH_SURPLUS_YES" if res["nm_surplus"] == "YES" else "EXACT_MATCH"
    else:
        if res["shortest"] != "YES":
            res["cause"] = "NOT_SHORTEST"
        elif res["method"] == "post_filter":
            res["cause"] = "POST_FILTER_FALLBACK"
        elif res["nm_plies"] < sakui:
            res["cause"] = "SHORTER_THAN_SAKUI"
        else:
            res["cause"] = "LONGER_THAN_SAKUI"
    return res


def attach_kif_comparison(results: list, kif_dir: str) -> list:
    rows = []
    for r in results:
        cid = r["id"]
        sakui_plies = r.get("sakui", r.get("sakui_plies", 0))
        kif_path = os.path.join(kif_dir, f"{cid}.kif")
        sakui_usi, sakui_jp = None, None
        if os.path.exists(kif_path):
            sakui_usi, sakui_jp = parse_kif_main_line(kif_path)

        nm_usi = r.get("nm_pv_usi", "").split()
        nm_jp_list = r.get("nm_pv_jp", "").split()
        cmp_info = {}
        if sakui_usi and nm_usi:
            cp = 0
            for a, b in zip(sakui_usi, nm_usi):
                if a == b:
                    cp += 1
                else:
                    break
            exact_seq = sakui_usi == nm_usi
            equiv_final = False
            if not exact_seq and len(sakui_usi) == len(nm_usi) and cp == len(sakui_usi) - 1:
                if sakui_usi[-1].rstrip("+") == nm_usi[-1].rstrip("+"):
                    equiv_final = True
            first_div_ply = None if exact_seq else cp + 1
            div_side = None if exact_seq else ("attacker" if first_div_ply % 2 == 1 else "defender")
            cmp_info = {
                "exact_seq": exact_seq,
                "equiv_final": equiv_final,
                "common_prefix": cp,
                "first_div_ply": first_div_ply,
                "div_side": div_side,
                "sakui_move_at_div": sakui_usi[cp] if cp < len(sakui_usi) else None,
                "kt_move_at_div": nm_usi[cp] if cp < len(nm_usi) else None,
                "sakui_jp_at_div": sakui_jp[cp] if cp < len(sakui_jp) else None,
                "kt_jp_at_div": nm_jp_list[cp] if cp < len(nm_jp_list) else None,
            }

        row = dict(r)
        row["sakui"] = sakui_plies
        row["kif_found"] = sakui_usi is not None
        row["sakui_usi"] = " ".join(sakui_usi) if sakui_usi else ""
        row["sakui_jp"] = " ".join(sakui_jp) if sakui_jp else ""
        row.update(cmp_info)
        rows.append(row)
    return rows


def write_markdown(rows: list, out_md: str, wall_s: float, kif_dir: str):
    compared = [x for x in rows if "exact_seq" in x]
    len_eq = [x for x in compared if x["nm_plies"] == x["sakui"]]
    exact_n = sum(1 for x in compared if x["exact_seq"])
    equiv_n = sum(1 for x in compared if x["equiv_final"])
    div_def = sum(1 for x in len_eq if not x["exact_seq"] and not x["equiv_final"] and x["div_side"] == "defender")
    div_att = sum(1 for x in len_eq if not x["exact_seq"] and not x["equiv_final"] and x["div_side"] == "attacker")

    with open(out_md, "w", encoding="utf-8") as f:
        f.write("# Kagero-Tsume PV vs 作意手順 比較レポート\n\n")
        f.write(f"- KIF データベース: `{kif_dir}`\n")
        f.write(f"- 対象: {len(rows)}問 / 比較済(MATEかつKIFあり): {len(compared)}問 / wall: {wall_s:.2f}s\n")
        f.write(
            f"- 手数一致: **{len(len_eq)}/{len(compared)}** "
            f"(全手完全一致={exact_n}, 最終手成不成同値={equiv_n}, 玉方分岐={div_def}, 攻め方分岐={div_att})\n\n"
        )
        for x in rows:
            if not x["kif_found"]:
                status = "NO_KIF"
            elif not x.get("nm_pv_usi"):
                status = "UNPROVED"
            elif x.get("exact_seq"):
                status = "EXACT_SEQ"
            elif x.get("equiv_final"):
                status = "EQUIV_FINAL"
            else:
                status = f"DIV@{x['first_div_ply']}({x['div_side']})"

            f.write(f"## {x['id']} ({x.get('band', '')} / 作意{x['sakui']}手) — {status} / {x.get('cause', '')}\n")
            f.write(
                f"- strict={x.get('strict_plies')} (shortest={x.get('shortest')}), "
                f"nm={x.get('nm_plies')} (method={x.get('method')}, surplus_r={x.get('nm_surplus_r')}, wall={x.get('wall_ms')}ms)\n"
            )
            if x.get("first_div_ply"):
                f.write(
                    f"- 初回分岐: {x['first_div_ply']}手目 ({x['div_side']}) "
                    f"作意 `{x['sakui_jp_at_div']}` (`{x['sakui_move_at_div']}`) "
                    f"vs kt `{x['kt_jp_at_div']}` (`{x['kt_move_at_div']}`)\n"
                )
            if x["sakui_jp"]:
                f.write(f"- 作意 (JP): {x['sakui_jp']}\n")
            if x.get("nm_pv_jp"):
                f.write(f"- kt PV (JP): {x['nm_pv_jp']}\n")
            if x.get("pv_jp") and x.get("pv_jp") != x.get("nm_pv_jp"):
                f.write(f"- kt Strict PV (JP): {x['pv_jp']}\n")
            f.write("\n")


def main():
    ap = argparse.ArgumentParser(description="Kagero-Tsume PV vs 看寿賞作意手順 比較ベンチマーク")
    ap.add_argument("--kif-dir", default=DEFAULT_KIF_DIR, help="看寿賞 KIF データベースディレクトリ")
    ap.add_argument("--manifest", default=DEFAULT_MANIFEST, help="問題マニフェスト JSON パス")
    ap.add_argument("--bin", default=DEFAULT_BIN, help="kagero_tsume バイナリパス")
    ap.add_argument("--out-dir", default="/tmp/kagero-bench", help="結果出力ディレクトリ（git 管理外）")
    ap.add_argument("--prefix", default="sakui_compare", help="出力ファイル接頭辞")
    ap.add_argument("--compare-only", default="", help="既存の計測結果 JSON を読み込んで KIF 比較のみ行う")
    ap.add_argument("--only", default="", help="カンマ区切りで対象 ID を絞り込む（例: z076,z086）")
    ap.add_argument("--nodes", type=int, default=5000000, help="問題ごとのノード上限")
    ap.add_argument("--timeout", type=float, default=20.0, help="問題ごとのタイムアウト秒")
    ap.add_argument("--workers", type=int, default=4, help="問題並列ワーカー数")
    ap.add_argument("--threads", type=int, default=1, help="ソルバー内スレッド数 (--threads)")
    ap.add_argument("--tt-mb", type=int, default=0, help="TT サイズ MB (0 で既定値)")
    ap.add_argument("--extra-args", default="", help="ソルバーへの追加引数")
    args = ap.parse_args()

    if not os.path.isdir(args.kif_dir):
        print(f"WARN: KIF directory not found: {args.kif_dir}", file=sys.stderr)

    only_set = {x.strip() for x in args.only.split(",") if x.strip()} if args.only else None

    if args.compare_only:
        with open(args.compare_only, encoding="utf-8") as f:
            raw = json.load(f)
        wall_s = raw.get("wall_s", 0.0) if isinstance(raw, dict) else 0.0
        results = raw["results"] if isinstance(raw, dict) and "results" in raw else raw
        if only_set:
            results = [r for r in results if r["id"] in only_set]
    else:
        with open(args.manifest, encoding="utf-8") as f:
            mdata = json.load(f)
        cases = mdata if isinstance(mdata, list) else mdata.get("cases", mdata.get("problems", []))
        if only_set:
            cases = [c for c in cases if c["id"] in only_set]
        t0 = time.monotonic()
        with ThreadPoolExecutor(max_workers=args.workers) as ex:
            results = list(ex.map(lambda c: solve_one(c, args), cases))
        wall_s = time.monotonic() - t0

    rows = attach_kif_comparison(results, args.kif_dir)

    os.makedirs(args.out_dir, exist_ok=True)
    out_json = os.path.join(args.out_dir, f"{args.prefix}.json")
    out_md = os.path.join(args.out_dir, f"{args.prefix}.md")
    with open(out_json, "w", encoding="utf-8") as f:
        json.dump(
            {"wall_s": round(wall_s, 2), "kif_dir": args.kif_dir, "results": rows},
            f,
            ensure_ascii=False,
            indent=2,
        )
    write_markdown(rows, out_md, wall_s, args.kif_dir)

    compared = [x for x in rows if "exact_seq" in x]
    len_eq = [x for x in compared if x["nm_plies"] == x["sakui"]]
    exact_n = sum(1 for x in compared if x["exact_seq"])
    equiv_n = sum(1 for x in compared if x["equiv_final"])
    div_def = sum(1 for x in len_eq if not x["exact_seq"] and not x["equiv_final"] and x["div_side"] == "defender")
    div_att = sum(1 for x in len_eq if not x["exact_seq"] and not x["equiv_final"] and x["div_side"] == "attacker")
    cnt = Counter(x.get("cause", "") for x in rows)

    print(
        f"DONE n={len(rows)} wall={wall_s:.2f}s | compared={len(compared)} | "
        f"len==sakui={len(len_eq)}/{len(compared)} (exact={exact_n}, ~final={equiv_n}, div_def={div_def}, div_att={div_att})"
    )
    print("Cause breakdown:", dict(cnt))
    print(f"Saved: {out_json}")
    print(f"Saved: {out_md}")


if __name__ == "__main__":
    main()
