#!/usr/bin/env python3
"""
Kagero-Tsume 作意手順 vs kt PV インタラクティブ比較ビューア生成スクリプト

bench/run_sakui_compare.py の出力 JSON とマニフェスト（SFEN）を結合し、
外部ネットワーク依存ゼロの単一 HTML 比較ツール（既定: web/sakui_compare.html）を生成する。

※ 生成物にはローカル SFEN / 作意手順が含まれるため、git 管理外の web/ または /tmp に出力すること。
"""

import argparse
import json
import os
import sys

DEFAULT_INPUT = "/tmp/kagero-bench/sakui_compare_check.json"
DEFAULT_MANIFEST = "/tmp/kagero-bench/rt_bench_manifest.json"
DEFAULT_OUT = os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
    "web",
    "sakui_compare.html",
)

HTML_TEMPLATE = r"""<!DOCTYPE html>
<html lang="ja">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>陽炎詰（Kagero-Tsume）作意 vs PV 比較ツール</title>
  <style>
    :root {
      --bg: #0b1120;
      --panel: #131c2e;
      --panel-2: #1c2840;
      --panel-3: #24334f;
      --border: #2c3e5e;
      --text: #f1f5f9;
      --muted: #94a3b8;
      --accent: #f59e0b;
      --accent-soft: rgba(245, 158, 11, 0.16);
      --green: #10b981;
      --green-soft: rgba(16, 185, 129, 0.15);
      --blue: #38bdf8;
      --blue-soft: rgba(56, 189, 248, 0.15);
      --red: #f87171;
      --red-soft: rgba(248, 113, 113, 0.16);
      --purple: #c084fc;
      --purple-soft: rgba(192, 132, 252, 0.16);
      --board-bg: #edd095;
      --board-line: #5c4018;
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      font-family: -apple-system, BlinkMacSystemFont, "Hiragino Kaku Gothic ProN", "Segoe UI", sans-serif;
      background: var(--bg);
      color: var(--text);
      line-height: 1.45;
      min-height: 100vh;
    }
    .app-header {
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
      padding: 12px 18px;
      background: var(--panel);
      border-bottom: 1px solid var(--border);
      position: sticky;
      top: 0;
      z-index: 20;
    }
    .header-left { display: flex; align-items: center; gap: 10px; flex-wrap: wrap; }
    .header-left h1 { margin: 0; font-size: 1.12rem; font-weight: 700; letter-spacing: 0.01em; }
    .pill {
      font-size: 0.72rem;
      padding: 2px 8px;
      border-radius: 999px;
      font-weight: 600;
      border: 1px solid transparent;
      white-space: nowrap;
    }
    .pill-amber { background: var(--accent-soft); color: #fde68a; border-color: rgba(245,158,11,0.35); }
    .pill-green { background: var(--green-soft); color: #6ee7b7; border-color: rgba(16,185,129,0.35); }
    .pill-blue { background: var(--blue-soft); color: #7dd3fc; border-color: rgba(56,189,248,0.35); }
    .pill-red { background: var(--red-soft); color: #fca5a5; border-color: rgba(248,113,113,0.35); }
    .pill-purple { background: var(--purple-soft); color: #d8b4fe; border-color: rgba(192,132,252,0.35); }
    .pill-muted { background: var(--panel-2); color: var(--muted); border-color: var(--border); }

    .header-actions { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }
    .btn {
      background: var(--panel-2);
      color: var(--text);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 6px 11px;
      font-size: 0.82rem;
      font-weight: 600;
      cursor: pointer;
      transition: border-color 0.15s, background 0.15s;
    }
    .btn:hover:not(:disabled) { border-color: var(--accent); color: #fde68a; }
    .btn:disabled { opacity: 0.4; cursor: not-allowed; }
    .btn-primary { background: var(--accent); color: #111827; border-color: var(--accent); }
    .btn-primary:hover:not(:disabled) { background: #fbbf24; color: #111827; }
    .btn-active { background: var(--accent-soft); color: #fde68a; border-color: var(--accent); }
    .file-label {
      display: inline-flex;
      align-items: center;
      gap: 4px;
      cursor: pointer;
    }
    .file-label input { display: none; }

    .layout {
      display: grid;
      grid-template-columns: 300px minmax(0, 1fr);
      min-height: calc(100vh - 57px);
    }
    @media (max-width: 1020px) {
      .layout { grid-template-columns: 1fr; }
    }

    .sidebar {
      background: var(--panel);
      border-right: 1px solid var(--border);
      display: flex;
      flex-direction: column;
      max-height: calc(100vh - 57px);
      position: sticky;
      top: 57px;
    }
    @media (max-width: 1020px) {
      .sidebar { position: static; max-height: 360px; border-right: none; border-bottom: 1px solid var(--border); }
    }
    .stats-grid {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 6px;
      padding: 10px;
      border-bottom: 1px solid var(--border);
    }
    .stat-box {
      background: var(--panel-2);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 6px 8px;
      text-align: center;
    }
    .stat-val { font-size: 1rem; font-weight: 700; }
    .stat-lbl { font-size: 0.68rem; color: var(--muted); }

    .sidebar-controls {
      padding: 10px;
      border-bottom: 1px solid var(--border);
      display: flex;
      flex-direction: column;
      gap: 8px;
    }
    .search-input {
      width: 100%;
      background: var(--bg);
      color: var(--text);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 7px 10px;
      font-size: 0.84rem;
    }
    .filter-bar { display: flex; flex-wrap: wrap; gap: 5px; }
    .filter-chip {
      background: var(--panel-2);
      color: var(--muted);
      border: 1px solid var(--border);
      border-radius: 6px;
      padding: 3px 7px;
      font-size: 0.72rem;
      font-weight: 600;
      cursor: pointer;
    }
    .filter-chip.active { background: var(--accent-soft); color: #fde68a; border-color: var(--accent); }

    .problem-list {
      overflow-y: auto;
      flex: 1;
      padding: 6px;
      display: flex;
      flex-direction: column;
      gap: 4px;
    }
    .prob-item {
      width: 100%;
      text-align: left;
      background: transparent;
      border: 1px solid transparent;
      border-radius: 8px;
      padding: 8px 10px;
      color: var(--text);
      cursor: pointer;
      display: flex;
      flex-direction: column;
      gap: 3px;
    }
    .prob-item:hover { background: var(--panel-2); border-color: var(--border); }
    .prob-item.active { background: var(--panel-2); border-color: var(--accent); }
    .prob-top { display: flex; align-items: center; justify-content: space-between; gap: 6px; }
    .prob-id { font-weight: 700; font-size: 0.88rem; }
    .prob-meta { font-size: 0.74rem; color: var(--muted); display: flex; gap: 8px; flex-wrap: wrap; }

    .workspace {
      padding: 16px 18px;
      display: flex;
      flex-direction: column;
      gap: 14px;
      min-width: 0;
    }
    .problem-banner {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 12px 16px;
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
    }
    .banner-title { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }
    .banner-title h2 { margin: 0; font-size: 1.15rem; }
    .div-alert {
      background: var(--accent-soft);
      border: 1px solid rgba(245, 158, 11, 0.4);
      border-radius: 10px;
      padding: 9px 14px;
      font-size: 0.86rem;
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
    }
    .div-alert.exact { background: var(--green-soft); border-color: rgba(16, 185, 129, 0.4); color: #a7f3d0; }
    .div-alert.err { background: var(--red-soft); border-color: rgba(248, 113, 113, 0.4); color: #fecaca; }

    .sync-bar {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 10px 14px;
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
    }
    .sync-group { display: flex; align-items: center; gap: 6px; flex-wrap: wrap; }

    .boards-grid {
      display: grid;
      grid-template-columns: repeat(2, minmax(0, 1fr));
      gap: 14px;
    }
    @media (max-width: 820px) {
      .boards-grid { grid-template-columns: 1fr; }
    }
    .board-card {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 12px 14px;
      display: flex;
      flex-direction: column;
      gap: 8px;
    }
    .board-card.diverged { border-color: rgba(245, 158, 11, 0.65); }
    .board-card-hdr {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 8px;
      flex-wrap: wrap;
    }
    .board-card-hdr h3 { margin: 0; font-size: 0.96rem; display: flex; align-items: center; gap: 6px; }
    .mode-switch { display: inline-flex; gap: 4px; }
    .mode-btn {
      background: var(--panel-2);
      color: var(--muted);
      border: 1px solid var(--border);
      border-radius: 6px;
      padding: 3px 8px;
      font-size: 0.74rem;
      font-weight: 600;
      cursor: pointer;
    }
    .mode-btn.active { background: var(--blue-soft); color: #7dd3fc; border-color: var(--blue); }

    .hand-box {
      background: var(--panel-2);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 6px 10px;
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 8px;
      min-height: 36px;
      font-size: 0.84rem;
    }
    .hand-label { color: var(--muted); font-weight: 600; font-size: 0.76rem; white-space: nowrap; }
    .hand-pieces { display: flex; flex-wrap: wrap; gap: 5px; justify-content: flex-end; }
    .hand-chip {
      background: #f5dfb2;
      color: #1c1917;
      border-radius: 4px;
      padding: 1px 6px;
      font-weight: 700;
      font-size: 0.8rem;
    }
    .board-wrap { display: flex; justify-content: center; }
    .board-outer {
      display: inline-grid;
      grid-template-columns: repeat(9, 1fr) 18px;
      grid-template-rows: 18px repeat(9, 1fr);
      user-select: none;
    }
    .file-hdr { text-align: center; font-size: 0.7rem; color: var(--muted); line-height: 18px; }
    .rank-hdr { text-align: center; font-size: 0.7rem; color: var(--muted); display: flex; align-items: center; justify-content: center; }
    .sq {
      width: clamp(28px, 3.6vw, 40px);
      height: clamp(31px, 4.0vw, 44px);
      background: var(--board-bg);
      border: 0.5px solid var(--board-line);
      display: flex;
      align-items: center;
      justify-content: center;
      font-size: clamp(0.92rem, 1.55vw, 1.2rem);
      font-weight: 700;
      color: #1c1917;
    }
    .sq.hl-to { background: #f3c46b; box-shadow: inset 0 0 0 2px #d97706; }
    .sq.hl-from { background: #f0d8a8; box-shadow: inset 0 0 0 1.5px rgba(217,119,6,0.55); }
    .piece-w { transform: rotate(180deg); display: inline-block; }
    .piece-promo { color: #b91c1c; }

    .mini-ctrl {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 6px;
      flex-wrap: wrap;
      font-size: 0.8rem;
      color: var(--muted);
    }
    .mini-btns { display: flex; gap: 4px; }
    .mini-btns .btn { padding: 4px 8px; font-size: 0.76rem; }

    .diff-card {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 12px;
      padding: 12px 14px;
    }
    .diff-card-hdr {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 8px;
      margin-bottom: 10px;
      flex-wrap: wrap;
    }
    .diff-card-hdr h3 { margin: 0; font-size: 0.94rem; }
    .table-wrap {
      max-height: 290px;
      overflow-y: auto;
      border: 1px solid var(--border);
      border-radius: 8px;
    }
    table.move-table {
      width: 100%;
      border-collapse: collapse;
      font-size: 0.83rem;
    }
    .move-table th {
      position: sticky;
      top: 0;
      background: var(--panel-2);
      color: var(--muted);
      font-weight: 600;
      text-align: left;
      padding: 7px 10px;
      border-bottom: 1px solid var(--border);
      z-index: 2;
    }
    .move-table td {
      padding: 6px 10px;
      border-bottom: 1px solid rgba(44, 62, 94, 0.55);
      cursor: pointer;
    }
    .move-table tr:hover td { background: var(--panel-2); }
    .move-table tr.row-active td { background: rgba(56, 189, 248, 0.16); }
    .move-table tr.row-first-div td { background: rgba(245, 158, 11, 0.18); }
    .move-table tr.row-first-div.row-active td { background: rgba(245, 158, 11, 0.30); }
    .usi-sub { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 0.72rem; color: var(--muted); margin-left: 6px; }

    .cli-bar {
      margin-top: 10px;
      background: var(--bg);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 8px 10px;
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
      flex-wrap: wrap;
    }
    .cli-text {
      font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
      font-size: 0.76rem;
      color: #cbd5e1;
      word-break: break-all;
    }

    .modal-backdrop {
      position: fixed;
      inset: 0;
      background: rgba(2, 6, 23, 0.72);
      display: none;
      align-items: center;
      justify-content: center;
      z-index: 50;
      padding: 16px;
    }
    .modal-backdrop.open { display: flex; }
    .modal {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 12px;
      max-width: 640px;
      width: 100%;
      padding: 16px 18px;
      display: flex;
      flex-direction: column;
      gap: 10px;
    }
    .modal h3 { margin: 0; font-size: 1rem; }
    .field label { display: block; font-size: 0.78rem; color: var(--muted); margin-bottom: 4px; font-weight: 600; }
    .field input, .field textarea {
      width: 100%;
      background: var(--bg);
      color: var(--text);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 8px 10px;
      font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
      font-size: 0.8rem;
    }
    .modal-err { color: #fca5a5; font-size: 0.8rem; min-height: 16px; }
    .modal-actions { display: flex; justify-content: flex-end; gap: 8px; }

    .toast {
      position: fixed;
      bottom: 18px;
      right: 18px;
      background: var(--green);
      color: #052e16;
      font-weight: 700;
      padding: 8px 14px;
      border-radius: 8px;
      font-size: 0.84rem;
      opacity: 0;
      pointer-events: none;
      transition: opacity 0.2s;
      z-index: 60;
    }
    .toast.show { opacity: 1; }
  </style>
</head>
<body>
  <header class="app-header">
    <div class="header-left">
      <h1>陽炎詰（Kagero-Tsume）作意 vs PV 比較ツール</h1>
      <span class="pill pill-amber">オフライン完結・2盤面同期</span>
      <span class="pill pill-muted" id="datasetMeta">読込中...</span>
    </div>
    <div class="header-actions">
      <button class="btn" id="btnManual" type="button">手動 SFEN/手順 比較</button>
      <label class="btn file-label">
        JSON 読込
        <input id="fileInput" type="file" accept=".json" />
      </label>
    </div>
  </header>

  <div class="layout">
    <aside class="sidebar">
      <div class="stats-grid" id="statsGrid"></div>
      <div class="sidebar-controls">
        <input class="search-input" id="searchInput" type="text" placeholder="問題 ID / 帯域で検索（例: z086, 中編）" />
        <div class="filter-bar" id="filterBar"></div>
      </div>
      <div class="problem-list" id="problemList"></div>
    </aside>

    <main class="workspace">
      <section class="problem-banner">
        <div class="banner-title">
          <h2 id="probTitle">-</h2>
          <span class="pill pill-muted" id="probBand">-</span>
          <span class="pill pill-blue" id="probPlies">-</span>
          <span class="pill pill-muted" id="probSurplus">-</span>
          <span class="pill pill-muted" id="probMethod">-</span>
        </div>
        <div class="sync-group">
          <button class="btn" id="btnPrevProb" type="button">← 前の問題</button>
          <button class="btn" id="btnNextProb" type="button">次の問題 →</button>
        </div>
      </section>

      <div class="div-alert" id="divAlert"></div>

      <section class="sync-bar">
        <div class="sync-group">
          <button class="btn" id="btnFirst" type="button">|&lt; 初期</button>
          <button class="btn" id="btnPrev" type="button">&lt; 1手戻る</button>
          <button class="btn" id="btnNext" type="button">1手進む &gt;</button>
          <button class="btn" id="btnLast" type="button">終局 &gt;|</button>
          <button class="btn btn-primary" id="btnJumpDivPrev" type="button">分岐1手前</button>
          <button class="btn btn-primary" id="btnJumpDiv" type="button">分岐手へ (D)</button>
        </div>
        <div class="sync-group">
          <button class="btn btn-active" id="btnSyncToggle" type="button">2盤面同期: ON</button>
          <span style="font-size:0.75rem;color:var(--muted);">キー: ←/→ 手数, D 分岐, [/] 問題切替</span>
        </div>
      </section>

      <section class="boards-grid">
        <div class="board-card" id="cardSakui">
          <div class="board-card-hdr">
            <h3>作意手順（看寿賞 KIF）<span class="pill pill-green" id="sakuiCountBadge">0手</span></h3>
          </div>
          <div class="hand-box">
            <span class="hand-label">△ 玉方持駒</span>
            <div class="hand-pieces" id="sakuiWhiteHand"></div>
          </div>
          <div class="board-wrap"><div class="board-outer" id="sakuiBoard"></div></div>
          <div class="hand-box">
            <span class="hand-label">▲ 攻方持駒</span>
            <div class="hand-pieces" id="sakuiBlackHand"></div>
          </div>
          <div class="mini-ctrl">
            <span id="sakuiStatus">0 / 0 手目</span>
            <div class="mini-btns">
              <button class="btn" id="sakuiPrevBtn" type="button">&lt;</button>
              <button class="btn" id="sakuiNextBtn" type="button">&gt;</button>
            </div>
          </div>
        </div>

        <div class="board-card" id="cardKt">
          <div class="board-card-hdr">
            <h3>kt PV <span class="pill pill-blue" id="ktCountBadge">0手</span></h3>
            <div class="mode-switch">
              <button class="mode-btn active" id="modeNm" type="button">NoMudaai</button>
              <button class="mode-btn" id="modeStrict" type="button">Strict</button>
            </div>
          </div>
          <div class="hand-box">
            <span class="hand-label">△ 玉方持駒</span>
            <div class="hand-pieces" id="ktWhiteHand"></div>
          </div>
          <div class="board-wrap"><div class="board-outer" id="ktBoard"></div></div>
          <div class="hand-box">
            <span class="hand-label">▲ 攻方持駒</span>
            <div class="hand-pieces" id="ktBlackHand"></div>
          </div>
          <div class="mini-ctrl">
            <span id="ktStatus">0 / 0 手目</span>
            <div class="mini-btns">
              <button class="btn" id="ktPrevBtn" type="button">&lt;</button>
              <button class="btn" id="ktNextBtn" type="button">&gt;</button>
            </div>
          </div>
        </div>
      </section>

      <section class="diff-card">
        <div class="diff-card-hdr">
          <h3>1手単位 対照表（行クリックで該当手数へジャンプ）</h3>
          <span class="pill pill-muted" id="diffSummaryPill">-</span>
        </div>
        <div class="table-wrap">
          <table class="move-table">
            <thead>
              <tr>
                <th style="width:56px;">手目</th>
                <th>作意手順</th>
                <th>kt PV</th>
                <th style="width:110px;">一致状態</th>
              </tr>
            </thead>
            <tbody id="moveTableBody"></tbody>
          </table>
        </div>
        <div class="cli-bar">
          <span class="cli-text" id="cliText"></span>
          <button class="btn" id="btnCopyCli" type="button">CLI コピー</button>
        </div>
      </section>
    </main>
  </div>

  <div class="modal-backdrop" id="manualModal">
    <div class="modal">
      <h3>任意の SFEN・作意手順・kt PV を手動比較</h3>
      <div class="field">
        <label for="mId">タイトル / ID</label>
        <input id="mId" type="text" value="custom-1" />
      </div>
      <div class="field">
        <label for="mSfen">初期局面 SFEN</label>
        <input id="mSfen" type="text" spellcheck="false" />
      </div>
      <div class="field">
        <label for="mSakui">作意手順 (USI 空白区切り)</label>
        <textarea id="mSakui" rows="2" spellcheck="false"></textarea>
      </div>
      <div class="field">
        <label for="mNm">kt NoMudaai PV (USI 空白区切り)</label>
        <textarea id="mNm" rows="2" spellcheck="false"></textarea>
      </div>
      <div class="field">
        <label for="mStrict">kt Strict PV (USI 空白区切り・任意)</label>
        <textarea id="mStrict" rows="2" spellcheck="false"></textarea>
      </div>
      <div class="modal-err" id="manualErr"></div>
      <div class="modal-actions">
        <button class="btn" id="btnManualCancel" type="button">キャンセル</button>
        <button class="btn btn-primary" id="btnManualApply" type="button">この手順で比較</button>
      </div>
    </div>
  </div>

  <div class="toast" id="toast">コピーしました</div>

  <script>
    const EMBEDDED_DATA = __EMBEDDED_DATA_JSON__;

    const KANJI_PT = {
      P: "歩", L: "香", N: "桂", S: "銀", G: "金", B: "角", R: "飛", K: "玉",
      "+P": "と", "+L": "杏", "+N": "圭", "+S": "全", "+B": "馬", "+R": "龍"
    };
    const FILE_JP = ["", "１", "２", "３", "４", "５", "６", "７", "８", "９"];
    const RANK_JP = ["", "一", "二", "三", "四", "五", "六", "七", "八", "九"];
    const TOTAL_PIECES = { P: 18, L: 4, N: 4, S: 4, G: 4, B: 2, R: 2 };
    const HAND_ORDER = ["R", "B", "G", "S", "N", "L", "P"];

    const FILTERS = [
      { id: "all", label: "すべて" },
      { id: "exact", label: "完全一致" },
      { id: "div_def_0", label: "玉方分岐(r=0)" },
      { id: "div_def_r", label: "玉方分岐(r>=1)" },
      { id: "div_att", label: "攻め方分岐" },
      { id: "len_diff", label: "手数不一致" },
      { id: "unproved", label: "未証明" }
    ];

    let state = {
      items: [],
      filtered: [],
      selectedId: "",
      filter: "all",
      query: "",
      ktMode: "nm",
      sync: true,
      sakuiPly: 0,
      ktPly: 0,
      sakuiTl: [],
      ktTl: [],
      firstDivPly: null,
      divSide: null
    };

    function classifyItem(x) {
      if (!x.nm_pv_usi && !x.pv_usi) return "unproved";
      if (!x.sakui_usi) return "unproved";
      if (x.nm_plies !== x.sakui) return "len_diff";
      if (x.exact_seq || x.equiv_final) return "exact";
      if (x.div_side === "attacker") return "div_att";
      return (x.nm_surplus_r || 0) > 0 ? "div_def_r" : "div_def_0";
    }

    function computeDiffMeta(sakuiUsiStr, ktUsiStr) {
      const a = sakuiUsiStr ? sakuiUsiStr.trim().split(/\s+/).filter(Boolean) : [];
      const b = ktUsiStr ? ktUsiStr.trim().split(/\s+/).filter(Boolean) : [];
      if (!a.length || !b.length) return { firstDivPly: null, divSide: null, exact: false };
      let cp = 0;
      const n = Math.min(a.length, b.length);
      while (cp < n && a[cp] === b[cp]) cp++;
      if (cp === a.length && cp === b.length) return { firstDivPly: null, divSide: null, exact: true };
      const ply = cp + 1;
      return { firstDivPly: ply, divSide: ply % 2 === 1 ? "attacker" : "defender", exact: false };
    }

    function parseSfen(sfen) {
      const parts = (sfen || "").trim().split(/\s+/);
      if (parts.length < 3) throw new Error("SFEN 形式が不正です");
      const [boardStr, sideStr, handStr] = parts;
      const rows = boardStr.split("/");
      if (rows.length !== 9) throw new Error("盤面は 9 段必要です");
      const board = Array.from({ length: 9 }, () => Array(9).fill(null));
      const used = { P: 0, L: 0, N: 0, S: 0, G: 0, B: 0, R: 0 };
      for (let y = 0; y < 9; y++) {
        let x = 0, promo = false;
        for (const ch of rows[y]) {
          if (ch >= "1" && ch <= "9") { x += parseInt(ch, 10); promo = false; }
          else if (ch === "+") { promo = true; }
          else {
            const isBlack = ch >= "A" && ch <= "Z";
            const base = ch.toUpperCase();
            board[y][x] = { color: isBlack ? "b" : "w", pt: promo ? `+${base}` : base };
            if (base !== "K" && used[base] !== undefined) used[base]++;
            x++; promo = false;
          }
        }
      }
      const handB = { P: 0, L: 0, N: 0, S: 0, G: 0, B: 0, R: 0 };
      const handW = { P: 0, L: 0, N: 0, S: 0, G: 0, B: 0, R: 0 };
      if (handStr !== "-") {
        let num = 0;
        for (const ch of handStr) {
          if (ch >= "0" && ch <= "9") num = num * 10 + parseInt(ch, 10);
          else {
            const cnt = num === 0 ? 1 : num; num = 0;
            const isBlack = ch >= "A" && ch <= "Z";
            const base = ch.toUpperCase();
            if (isBlack && handB[base] !== undefined) handB[base] += cnt;
          }
        }
      }
      for (const pt of HAND_ORDER) {
        handW[pt] = Math.max(0, TOTAL_PIECES[pt] - used[pt] - handB[pt]);
      }
      return { board, side: sideStr.toLowerCase() === "w" ? "w" : "b", handB, handW };
    }

    function clonePos(p) {
      return {
        board: p.board.map(r => r.map(c => c ? { ...c } : null)),
        side: p.side,
        handB: { ...p.handB },
        handW: { ...p.handW }
      };
    }

    function usiSqToXY(sqStr) {
      const f = parseInt(sqStr[0], 10);
      const r = sqStr.charCodeAt(1) - 97;
      return { x: 9 - f, y: r, file: f, rank: r + 1 };
    }

    function applyUsiMove(pos, usi, prevTo) {
      const next = clonePos(pos);
      const us = pos.side;
      const hand = us === "b" ? next.handB : next.handW;
      let jp = us === "b" ? "▲" : "△";
      let fromXY = null, toXY = null;
      if (usi[1] === "*") {
        const pt = usi[0].toUpperCase();
        toXY = usiSqToXY(usi.slice(2, 4));
        if (hand[pt] > 0) hand[pt]--;
        next.board[toXY.y][toXY.x] = { color: us, pt };
        jp += (prevTo && prevTo.x === toXY.x && prevTo.y === toXY.y) ? "同" : FILE_JP[toXY.file] + RANK_JP[toXY.rank];
        jp += (KANJI_PT[pt] || pt) + "打";
      } else {
        fromXY = usiSqToXY(usi.slice(0, 2));
        toXY = usiSqToXY(usi.slice(2, 4));
        const promo = usi.endsWith("+");
        const src = next.board[fromXY.y][fromXY.x];
        if (!src) throw new Error(`指し手 ${usi} の移動元に駒がありません`);
        const dst = next.board[toXY.y][toXY.x];
        if (dst) {
          const baseCap = dst.pt.replace("+", "");
          if (baseCap !== "K" && hand[baseCap] !== undefined) hand[baseCap]++;
        }
        next.board[fromXY.y][fromXY.x] = null;
        next.board[toXY.y][toXY.x] = {
          color: us,
          pt: promo && !src.pt.startsWith("+") ? `+${src.pt}` : src.pt
        };
        jp += (prevTo && prevTo.x === toXY.x && prevTo.y === toXY.y) ? "同" : FILE_JP[toXY.file] + RANK_JP[toXY.rank];
        jp += (KANJI_PT[src.pt] || src.pt) + (promo ? "成" : "");
      }
      next.side = us === "b" ? "w" : "b";
      return { pos: next, jp, usi, fromXY, toXY, side: us };
    }

    function buildTimeline(sfen, usiStr) {
      if (!sfen) return [];
      const start = parseSfen(sfen);
      const tokens = usiStr ? usiStr.trim().split(/\s+/).filter(Boolean) : [];
      const frames = [{ pos: start, jp: "初期局面", usi: "", fromXY: null, toXY: null, side: null }];
      let cur = start, prevTo = null;
      for (const tk of tokens) {
        const step = applyUsiMove(cur, tk, prevTo);
        frames.push(step);
        cur = step.pos;
        prevTo = step.toXY;
      }
      return frames;
    }

    function showToast(msg) {
      const el = document.getElementById("toast");
      el.textContent = msg;
      el.classList.add("show");
      setTimeout(() => el.classList.remove("show"), 1600);
    }

    function renderStats() {
      const items = state.items;
      const compared = items.filter(x => x.sakui_usi && (x.nm_pv_usi || x.pv_usi));
      const lenEq = compared.filter(x => x.nm_plies === x.sakui);
      const exact = compared.filter(x => x.exact_seq || x.equiv_final);
      const divDef = lenEq.filter(x => !x.exact_seq && !x.equiv_final && x.div_side === "defender");
      const lenDiff = compared.filter(x => x.nm_plies !== x.sakui);
      document.getElementById("datasetMeta").textContent = `全${items.length}問 / 比較済${compared.length}問`;
      document.getElementById("statsGrid").innerHTML = `
        <div class="stat-box"><div class="stat-val" style="color:#6ee7b7;">${exact.length}</div><div class="stat-lbl">全手一致</div></div>
        <div class="stat-box"><div class="stat-val" style="color:#7dd3fc;">${lenEq.length}/${compared.length}</div><div class="stat-lbl">手数一致</div></div>
        <div class="stat-box"><div class="stat-val" style="color:#fde68a;">${divDef.length}</div><div class="stat-lbl">玉方分岐</div></div>
      `;
    }

    function renderFilters() {
      const bar = document.getElementById("filterBar");
      bar.innerHTML = FILTERS.map(f => {
        const cnt = f.id === "all" ? state.items.length : state.items.filter(x => classifyItem(x) === f.id).length;
        return `<button class="filter-chip${state.filter === f.id ? " active" : ""}" type="button" data-filter="${f.id}">${f.label} (${cnt})</button>`;
      }).join("");
      bar.querySelectorAll(".filter-chip").forEach(btn => {
        btn.addEventListener("click", () => {
          state.filter = btn.dataset.filter;
          applyFilter();
        });
      });
    }

    function badgeFor(x) {
      const c = classifyItem(x);
      if (c === "exact") return `<span class="pill pill-green">EXACT</span>`;
      if (c === "div_def_0") return `<span class="pill pill-blue">${x.first_div_ply}手目△ r=0</span>`;
      if (c === "div_def_r") return `<span class="pill pill-amber">${x.first_div_ply}手目△ r=${x.nm_surplus_r}</span>`;
      if (c === "div_att") return `<span class="pill pill-purple">${x.first_div_ply}手目▲</span>`;
      if (c === "len_diff") return `<span class="pill pill-red">${x.cause || "手数差"}</span>`;
      return `<span class="pill pill-muted">未証明</span>`;
    }

    function applyFilter() {
      const q = state.query.trim().toLowerCase();
      state.filtered = state.items.filter(x => {
        if (state.filter !== "all" && classifyItem(x) !== state.filter) return false;
        if (q) {
          const hay = `${x.id} ${x.band || ""} ${x.cause || ""}`.toLowerCase();
          if (!hay.includes(q)) return false;
        }
        return true;
      });
      renderFilters();
      renderProblemList();
      if (state.filtered.length && !state.filtered.some(x => x.id === state.selectedId)) {
        selectProblem(state.filtered[0].id);
      }
    }

    function renderProblemList() {
      const el = document.getElementById("problemList");
      if (!state.filtered.length) {
        el.innerHTML = `<div style="padding:14px;color:var(--muted);font-size:0.84rem;">該当する問題がありません</div>`;
        return;
      }
      el.innerHTML = state.filtered.map(x => `
        <button class="prob-item${x.id === state.selectedId ? " active" : ""}" type="button" data-id="${x.id}">
          <div class="prob-top">
            <span class="prob-id">${x.id}</span>
            ${badgeFor(x)}
          </div>
          <div class="prob-meta">
            <span>${x.band || "-"}</span>
            <span>作意 ${x.sakui}手</span>
            <span>kt ${x.nm_plies || "-"}手 (厳密${x.strict_plies || "-"})</span>
          </div>
        </button>
      `).join("");
      el.querySelectorAll(".prob-item").forEach(btn => {
        btn.addEventListener("click", () => selectProblem(btn.dataset.id));
      });
    }

    function selectProblem(id) {
      const item = state.items.find(x => x.id === id);
      if (!item) return;
      state.selectedId = id;
      state.sakuiPly = 0;
      state.ktPly = 0;
      rebuildActiveTimelines(item);
      renderProblemList();
      renderWorkspace(item);
    }

    function rebuildActiveTimelines(item) {
      const ktUsi = state.ktMode === "nm" ? (item.nm_pv_usi || item.pv_usi || "") : (item.pv_usi || "");
      try {
        state.sakuiTl = item.sfen ? buildTimeline(item.sfen, item.sakui_usi || "") : [];
      } catch (e) {
        state.sakuiTl = [];
      }
      try {
        state.ktTl = item.sfen ? buildTimeline(item.sfen, ktUsi) : [];
      } catch (e) {
        state.ktTl = [];
      }
      const dm = computeDiffMeta(item.sakui_usi || "", ktUsi);
      state.firstDivPly = dm.firstDivPly;
      state.divSide = dm.divSide;
      if (state.sakuiPly >= state.sakuiTl.length) state.sakuiPly = Math.max(0, state.sakuiTl.length - 1);
      if (state.ktPly >= state.ktTl.length) state.ktPly = Math.max(0, state.ktTl.length - 1);
    }

    function renderSingleBoard(boardId, wHandId, bHandId, statusId, tl, ply) {
      const grid = document.getElementById(boardId);
      const wEl = document.getElementById(wHandId);
      const bEl = document.getElementById(bHandId);
      const stEl = document.getElementById(statusId);
      if (!tl.length) {
        grid.innerHTML = `<div style="padding:24px;color:var(--muted);font-size:0.84rem;">手順データがありません</div>`;
        wEl.innerHTML = `<span style="color:var(--muted);font-size:0.78rem;">-</span>`;
        bEl.innerHTML = `<span style="color:var(--muted);font-size:0.78rem;">-</span>`;
        stEl.textContent = "0 / 0 手目";
        return;
      }
      const frame = tl[Math.min(ply, tl.length - 1)];
      const pos = frame.pos;
      const drawHand = (el, hand) => {
        const chips = [];
        for (const pt of HAND_ORDER) {
          if (hand[pt] > 0) chips.push(`<span class="hand-chip">${KANJI_PT[pt]}${hand[pt] > 1 ? hand[pt] : ""}</span>`);
        }
        el.innerHTML = chips.length ? chips.join("") : `<span style="color:var(--muted);font-size:0.78rem;">なし</span>`;
      };
      drawHand(wEl, pos.handW);
      drawHand(bEl, pos.handB);

      let html = "";
      for (let f = 9; f >= 1; f--) html += `<div class="file-hdr">${FILE_JP[f]}</div>`;
      html += `<div></div>`;
      for (let y = 0; y < 9; y++) {
        for (let x = 0; x < 9; x++) {
          const isTo = frame.toXY && frame.toXY.x === x && frame.toXY.y === y;
          const isFrom = frame.fromXY && frame.fromXY.x === x && frame.fromXY.y === y;
          const cell = pos.board[y][x];
          let inner = "";
          if (cell) {
            const cls = [cell.color === "w" ? "piece-w" : "", cell.pt.startsWith("+") ? "piece-promo" : ""].filter(Boolean).join(" ");
            inner = `<span class="${cls}">${KANJI_PT[cell.pt] || cell.pt}</span>`;
          }
          html += `<div class="sq${isTo ? " hl-to" : isFrom ? " hl-from" : ""}">${inner}</div>`;
        }
        html += `<div class="rank-hdr">${RANK_JP[y + 1]}</div>`;
      }
      grid.innerHTML = html;
      const total = tl.length - 1;
      stEl.textContent = ply === 0 ? `0 / ${total} 手目（初期局面）` : `${Math.min(ply, total)} / ${total} 手目：${frame.jp}`;
    }

    function renderWorkspace(item) {
      document.getElementById("probTitle").textContent = item.id;
      document.getElementById("probBand").textContent = item.band || "-";
      document.getElementById("probPlies").textContent = `作意 ${item.sakui}手 / kt ${item.nm_plies || "-"}手 (厳密 ${item.strict_plies || "-"}手)`;
      document.getElementById("probSurplus").textContent = `駒余り r=${item.nm_surplus_r ?? "-"}`;
      document.getElementById("probMethod").textContent = `${item.method || "-"} / ${item.cause || "-"}`;

      document.getElementById("sakuiCountBadge").textContent = `${Math.max(0, state.sakuiTl.length - 1)}手`;
      document.getElementById("ktCountBadge").textContent = `${Math.max(0, state.ktTl.length - 1)}手`;
      document.getElementById("modeNm").classList.toggle("active", state.ktMode === "nm");
      document.getElementById("modeStrict").classList.toggle("active", state.ktMode === "strict");

      const alertEl = document.getElementById("divAlert");
      alertEl.className = "div-alert";
      if (!item.sakui_usi) {
        alertEl.classList.add("err");
        alertEl.innerHTML = `<span>この問題はローカル KIF に作意手順が見つかりませんでした。</span>`;
      } else if (!state.ktTl.length || state.ktTl.length <= 1) {
        alertEl.classList.add("err");
        alertEl.innerHTML = `<span>kt がこの局面を未証明（${item.verdict || "UNKNOWN"}）のため、作意手順のみ表示しています。</span>`;
      } else if (state.firstDivPly === null) {
        alertEl.classList.add("exact");
        alertEl.innerHTML = `<span><strong>全手完全一致</strong>（1手目〜${state.sakuiTl.length - 1}手目まで作意と 1 手も差異なし）</span>`;
      } else {
        const sStep = state.sakuiTl[state.firstDivPly];
        const kStep = state.ktTl[state.firstDivPly];
        const sideLabel = state.divSide === "attacker" ? "攻め方（▲）" : "玉方（△）";
        alertEl.innerHTML = `
          <span><strong>${state.firstDivPly}手目（${sideLabel}）で初回分岐</strong>：
            作意 <strong>${sStep ? sStep.jp : "(終局)"}</strong> vs kt <strong>${kStep ? kStep.jp : "(終局)"}</strong>
          </span>
          <span class="pill pill-amber">共通接頭辞 ${state.firstDivPly - 1}手</span>
        `;
      }

      document.getElementById("btnJumpDiv").disabled = state.firstDivPly === null;
      document.getElementById("btnJumpDivPrev").disabled = state.firstDivPly === null;
      document.getElementById("cardSakui").classList.toggle("diverged", state.firstDivPly !== null && state.sakuiPly >= state.firstDivPly);
      document.getElementById("cardKt").classList.toggle("diverged", state.firstDivPly !== null && state.ktPly >= state.firstDivPly);

      renderSingleBoard("sakuiBoard", "sakuiWhiteHand", "sakuiBlackHand", "sakuiStatus", state.sakuiTl, state.sakuiPly);
      renderSingleBoard("ktBoard", "ktWhiteHand", "ktBlackHand", "ktStatus", state.ktTl, state.ktPly);

      const maxLen = Math.max(state.sakuiTl.length - 1, state.ktTl.length - 1, 0);
      const tbody = document.getElementById("moveTableBody");
      let rowsHtml = "";
      let matchCount = 0;
      for (let i = 1; i <= maxLen; i++) {
        const s = state.sakuiTl[i];
        const k = state.ktTl[i];
        const same = s && k && s.usi === k.usi;
        if (same) matchCount++;
        const isFirstDiv = state.firstDivPly === i;
        const isActive = (state.sync && state.sakuiPly === i) || (!state.sync && (state.sakuiPly === i || state.ktPly === i));
        let stTag = `<span class="pill pill-muted">片側のみ</span>`;
        if (same) stTag = `<span class="pill pill-green">一致</span>`;
        else if (isFirstDiv) stTag = `<span class="pill pill-amber">初回分岐</span>`;
        else if (s && k) stTag = `<span class="pill pill-red">分岐後</span>`;
        rowsHtml += `
          <tr data-ply="${i}" class="${isFirstDiv ? "row-first-div" : ""} ${isActive ? "row-active" : ""}">
            <td>${i}</td>
            <td>${s ? `${s.jp}<span class="usi-sub">${s.usi}</span>` : `<span style="color:var(--muted);">-</span>`}</td>
            <td>${k ? `${k.jp}<span class="usi-sub">${k.usi}</span>` : `<span style="color:var(--muted);">-</span>`}</td>
            <td>${stTag}</td>
          </tr>
        `;
      }
      tbody.innerHTML = rowsHtml || `<tr><td colspan="4" style="color:var(--muted);text-align:center;">手順がありません</td></tr>`;
      tbody.querySelectorAll("tr[data-ply]").forEach(tr => {
        tr.addEventListener("click", () => {
          const p = parseInt(tr.dataset.ply, 10);
          state.sakuiPly = Math.min(p, Math.max(0, state.sakuiTl.length - 1));
          state.ktPly = Math.min(p, Math.max(0, state.ktTl.length - 1));
          renderWorkspace(item);
        });
      });
      document.getElementById("diffSummaryPill").textContent = maxLen ? `手数一致率 ${matchCount}/${maxLen}` : "-";
      document.getElementById("cliText").textContent = item.sfen
        ? `./kagero_tsume --sfen "${item.sfen}" --shortest --eval --nodes 5000000`
        : "";
    }

    function stepBoth(delta) {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      const maxS = Math.max(0, state.sakuiTl.length - 1);
      const maxK = Math.max(0, state.ktTl.length - 1);
      if (state.sync) {
        const cur = Math.max(state.sakuiPly, state.ktPly);
        const nxt = Math.max(0, Math.min(Math.max(maxS, maxK), cur + delta));
        state.sakuiPly = Math.min(nxt, maxS);
        state.ktPly = Math.min(nxt, maxK);
      } else {
        state.sakuiPly = Math.max(0, Math.min(maxS, state.sakuiPly + delta));
        state.ktPly = Math.max(0, Math.min(maxK, state.ktPly + delta));
      }
      renderWorkspace(item);
    }

    function jumpToPly(p) {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.sakuiPly = Math.max(0, Math.min(p, Math.max(0, state.sakuiTl.length - 1)));
      state.ktPly = Math.max(0, Math.min(p, Math.max(0, state.ktTl.length - 1)));
      renderWorkspace(item);
    }

    function switchProblem(offset) {
      const idx = state.filtered.findIndex(x => x.id === state.selectedId);
      if (idx < 0) return;
      const nxt = idx + offset;
      if (nxt >= 0 && nxt < state.filtered.length) selectProblem(state.filtered[nxt].id);
    }

    document.getElementById("searchInput").addEventListener("input", (e) => {
      state.query = e.target.value;
      applyFilter();
    });
    document.getElementById("btnPrevProb").addEventListener("click", () => switchProblem(-1));
    document.getElementById("btnNextProb").addEventListener("click", () => switchProblem(1));
    document.getElementById("btnFirst").addEventListener("click", () => jumpToPly(0));
    document.getElementById("btnPrev").addEventListener("click", () => stepBoth(-1));
    document.getElementById("btnNext").addEventListener("click", () => stepBoth(1));
    document.getElementById("btnLast").addEventListener("click", () => {
      jumpToPly(Math.max(state.sakuiTl.length - 1, state.ktTl.length - 1, 0));
    });
    document.getElementById("btnJumpDiv").addEventListener("click", () => {
      if (state.firstDivPly !== null) jumpToPly(state.firstDivPly);
    });
    document.getElementById("btnJumpDivPrev").addEventListener("click", () => {
      if (state.firstDivPly !== null) jumpToPly(Math.max(0, state.firstDivPly - 1));
    });
    document.getElementById("btnSyncToggle").addEventListener("click", (e) => {
      state.sync = !state.sync;
      e.currentTarget.textContent = `2盤面同期: ${state.sync ? "ON" : "OFF"}`;
      e.currentTarget.classList.toggle("btn-active", state.sync);
    });
    document.getElementById("sakuiPrevBtn").addEventListener("click", () => {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.sakuiPly = Math.max(0, state.sakuiPly - 1);
      if (state.sync) state.ktPly = Math.min(state.sakuiPly, Math.max(0, state.ktTl.length - 1));
      renderWorkspace(item);
    });
    document.getElementById("sakuiNextBtn").addEventListener("click", () => {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.sakuiPly = Math.min(Math.max(0, state.sakuiTl.length - 1), state.sakuiPly + 1);
      if (state.sync) state.ktPly = Math.min(state.sakuiPly, Math.max(0, state.ktTl.length - 1));
      renderWorkspace(item);
    });
    document.getElementById("ktPrevBtn").addEventListener("click", () => {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.ktPly = Math.max(0, state.ktPly - 1);
      if (state.sync) state.sakuiPly = Math.min(state.ktPly, Math.max(0, state.sakuiTl.length - 1));
      renderWorkspace(item);
    });
    document.getElementById("ktNextBtn").addEventListener("click", () => {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.ktPly = Math.min(Math.max(0, state.ktTl.length - 1), state.ktPly + 1);
      if (state.sync) state.sakuiPly = Math.min(state.ktPly, Math.max(0, state.sakuiTl.length - 1));
      renderWorkspace(item);
    });
    document.getElementById("modeNm").addEventListener("click", () => {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.ktMode = "nm";
      rebuildActiveTimelines(item);
      renderWorkspace(item);
    });
    document.getElementById("modeStrict").addEventListener("click", () => {
      const item = state.items.find(x => x.id === state.selectedId);
      if (!item) return;
      state.ktMode = "strict";
      rebuildActiveTimelines(item);
      renderWorkspace(item);
    });
    document.getElementById("btnCopyCli").addEventListener("click", () => {
      const text = document.getElementById("cliText").textContent;
      if (!text) return;
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(() => showToast("CLI コマンドをコピーしました")).catch(() => {});
      } else {
        const ta = document.createElement("textarea");
        ta.value = text;
        document.body.appendChild(ta);
        ta.select();
        document.execCommand("copy");
        document.body.removeChild(ta);
        showToast("CLI コマンドをコピーしました");
      }
    });

    document.getElementById("fileInput").addEventListener("change", (e) => {
      const file = e.target.files && e.target.files[0];
      if (!file) return;
      const reader = new FileReader();
      reader.onload = () => {
        try {
          const parsed = JSON.parse(String(reader.result));
          const arr = Array.isArray(parsed) ? parsed : (parsed.results || []);
          if (!arr.length) throw new Error("有効な問題データがありません");
          const sfenMap = new Map(state.items.map(x => [x.id, x.sfen]));
          state.items = arr.map(x => ({ ...x, sfen: x.sfen || sfenMap.get(x.id) || "" }));
          renderStats();
          applyFilter();
          if (state.filtered.length) selectProblem(state.filtered[0].id);
          showToast(`${state.items.length} 問を読み込みました`);
        } catch (err) {
          showToast("JSON 読込エラー: " + (err.message || String(err)));
        }
      };
      reader.readAsText(file);
    });

    const modal = document.getElementById("manualModal");
    document.getElementById("btnManual").addEventListener("click", () => {
      const cur = state.items.find(x => x.id === state.selectedId);
      if (cur) {
        document.getElementById("mId").value = cur.id + "-custom";
        document.getElementById("mSfen").value = cur.sfen || "";
        document.getElementById("mSakui").value = cur.sakui_usi || "";
        document.getElementById("mNm").value = cur.nm_pv_usi || "";
        document.getElementById("mStrict").value = cur.pv_usi || "";
      }
      document.getElementById("manualErr").textContent = "";
      modal.classList.add("open");
    });
    document.getElementById("btnManualCancel").addEventListener("click", () => modal.classList.remove("open"));
    document.getElementById("btnManualApply").addEventListener("click", () => {
      const errEl = document.getElementById("manualErr");
      errEl.textContent = "";
      try {
        const id = document.getElementById("mId").value.trim() || "custom";
        const sfen = document.getElementById("mSfen").value.trim();
        const sakuiUsi = document.getElementById("mSakui").value.trim();
        const nmUsi = document.getElementById("mNm").value.trim();
        const strictUsi = document.getElementById("mStrict").value.trim() || nmUsi;
        parseSfen(sfen);
        const sTl = buildTimeline(sfen, sakuiUsi);
        const nTl = buildTimeline(sfen, nmUsi);
        const stTl = buildTimeline(sfen, strictUsi);
        const dm = computeDiffMeta(sakuiUsi, nmUsi);
        const customItem = {
          id,
          band: "手動",
          sfen,
          sakui: sTl.length - 1,
          nm_plies: nTl.length - 1,
          strict_plies: stTl.length - 1,
          nm_surplus_r: 0,
          method: "manual",
          cause: dm.exact ? "EXACT_MATCH" : "MANUAL_DIFF",
          sakui_usi: sakuiUsi,
          nm_pv_usi: nmUsi,
          pv_usi: strictUsi,
          exact_seq: dm.exact,
          equiv_final: false,
          first_div_ply: dm.firstDivPly,
          div_side: dm.divSide
        };
        state.items = [customItem, ...state.items.filter(x => x.id !== id)];
        modal.classList.remove("open");
        state.filter = "all";
        state.query = "";
        document.getElementById("searchInput").value = "";
        renderStats();
        applyFilter();
        selectProblem(id);
        showToast(`手動データ「${id}」を読み込みました`);
      } catch (err) {
        errEl.textContent = err.message || String(err);
      }
    });

    document.addEventListener("keydown", (e) => {
      if (["INPUT", "TEXTAREA"].includes(document.activeElement.tagName)) return;
      if (modal.classList.contains("open")) {
        if (e.key === "Escape") modal.classList.remove("open");
        return;
      }
      if (e.key === "ArrowLeft") { e.preventDefault(); stepBoth(-1); }
      else if (e.key === "ArrowRight") { e.preventDefault(); stepBoth(1); }
      else if (e.key === "d" || e.key === "D") { if (state.firstDivPly !== null) jumpToPly(state.firstDivPly); }
      else if (e.key === "[") { switchProblem(-1); }
      else if (e.key === "]") { switchProblem(1); }
    });

    state.items = EMBEDDED_DATA;
    renderStats();
    applyFilter();
    if (state.filtered.length) selectProblem(state.filtered[0].id);
  </script>
</body>
</html>
"""


def main():
    ap = argparse.ArgumentParser(description="作意手順 vs kt PV 比較 HTML ビューアを生成")
    ap.add_argument("--input", default=DEFAULT_INPUT, help="run_sakui_compare.py が出力した比較 JSON")
    ap.add_argument("--manifest", default=DEFAULT_MANIFEST, help="SFEN を含むマニフェスト JSON")
    ap.add_argument("--out", default=DEFAULT_OUT, help="出力 HTML パス（git 管理外推奨）")
    args = ap.parse_args()

    with open(args.input, encoding="utf-8") as f:
        raw = json.load(f)
    rows = raw["results"] if isinstance(raw, dict) and "results" in raw else raw

    sfen_map = {}
    if args.manifest and os.path.exists(args.manifest):
        with open(args.manifest, encoding="utf-8") as f:
            mdata = json.load(f)
        mcases = mdata if isinstance(mdata, list) else mdata.get("cases", mdata.get("problems", []))
        for c in mcases:
            if "id" in c and "sfen" in c:
                sfen_map[c["id"]] = c["sfen"]

    slim = []
    for r in rows:
        cid = r["id"]
        slim.append({
            "id": cid,
            "band": r.get("band", ""),
            "sfen": r.get("sfen") or sfen_map.get(cid, ""),
            "sakui": r.get("sakui", r.get("sakui_plies", 0)),
            "verdict": r.get("verdict", ""),
            "shortest": r.get("shortest", ""),
            "strict_plies": r.get("strict_plies", 0),
            "nm_plies": r.get("nm_plies", 0),
            "nm_surplus_r": r.get("nm_surplus_r"),
            "method": r.get("method", ""),
            "cause": r.get("cause", ""),
            "wall_ms": r.get("wall_ms"),
            "sakui_usi": r.get("sakui_usi", ""),
            "nm_pv_usi": r.get("nm_pv_usi", ""),
            "pv_usi": r.get("pv_usi", ""),
            "exact_seq": r.get("exact_seq", False),
            "equiv_final": r.get("equiv_final", False),
            "first_div_ply": r.get("first_div_ply"),
            "div_side": r.get("div_side"),
        })

    payload = json.dumps(slim, ensure_ascii=False).replace("</", "<\\/")
    html = HTML_TEMPLATE.replace("__EMBEDDED_DATA_JSON__", payload)

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(html)
    print(f"Generated {args.out} ({len(slim)} problems, {len(html):,} bytes)")


if __name__ == "__main__":
    main()
