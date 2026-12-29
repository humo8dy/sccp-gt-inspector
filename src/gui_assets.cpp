// gui_assets.cpp
//
// Front-end assets for the optional GUI, embedded as raw string literals. Only
// same-origin resources are referenced: no CDN, no inline scripts, no inline
// event handlers. The script builds every data-bearing node with textContent, so
// report values are never interpreted as HTML.

#include "gui_assets.hpp"

namespace gti::gui {

const char kIndexHtmlTemplate[] = R"GUIHTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="referrer" content="no-referrer">
<meta name="sccp-gui-mermaid" content="__GUI_MERMAID__">
<title>sccp-gt-inspector</title>
<link rel="stylesheet" href="/app.css">
</head>
<body>
<header class="top">
  <h1>sccp-gt-inspector <span class="ver">v1.0.2</span></h1>
  <p class="badge">Localhost only. Use synthetic or sanitized dumps.</p>
</header>
<main>
  <section class="panel">
    <h2>Input</h2>
    <div class="grid2">
      <div>
        <label for="hex">Hex dump, one record per line</label>
        <textarea id="hex" rows="8" spellcheck="false" placeholder="02 48 00 51 12 06 00 12 08 99 09 10 21 32 43"></textarea>
        <input type="file" id="hex-file" accept=".txt,.hex,text/plain">
      </div>
      <div>
        <label for="prefix">Prefix table CSV (optional): prefix,target[,note]</label>
        <textarea id="prefix" rows="8" spellcheck="false" placeholder="99900,ROUTE-CHARLIE,synthetic"></textarea>
        <input type="file" id="prefix-file" accept=".csv,text/csv,text/plain">
      </div>
    </div>
    <div class="controls">
      <label>Header offset unit
        <select id="offset-unit"><option value="bytes" selected>bytes</option><option value="nibbles">nibbles</option></select>
      </label>
      <label>Header offset
        <input type="number" id="offset-value" min="0" max="8192" value="0">
      </label>
      <label>Framing
        <select id="framing"><option value="auto" selected>auto</option><option value="raw">raw SCCP address</option><option value="mtp3-itu">mtp3-itu (4-byte label)</option><option value="mtp3-ansi">mtp3-ansi (7-byte label)</option><option value="legacy">legacy (offset + optional MTP3)</option></select>
      </label>
      <label class="check"><input type="checkbox" id="strict"> Strict (reject odd nibble offsets)</label>
      <label class="check"><input type="checkbox" id="mask-identifiers"> Mask GT digits in results and exports</label>
      <label>Diagram style
        <select id="mermaid-style"><option value="flow">flow</option><option value="sequence">sequence</option><option value="both" selected>both</option></select>
      </label>
      <button id="analyze" type="button">Analyze now</button>
    </div>
    <p id="status" role="status" aria-live="polite"></p>
  </section>

  <section class="panel" aria-label="Summary">
    <div id="kpis" class="kpis"></div>
  </section>

  <div class="actions">
    <button type="button" id="copy-md">Copy Markdown</button>
    <button type="button" id="download-md">Download .md</button>
    <button type="button" id="download-json">Download JSON</button>
  </div>

  <nav class="tabs" role="tablist" aria-label="Views">
    <button type="button" role="tab" class="tab" data-tab="records" aria-selected="true">Records</button>
    <button type="button" role="tab" class="tab" data-tab="preview" aria-selected="false">Report preview</button>
    <button type="button" role="tab" class="tab" data-tab="source" aria-selected="false">Markdown source</button>
  </nav>

  <section id="tab-records" class="panel" role="tabpanel">
    <div id="filters" class="filters" role="group" aria-label="Record filter">
      <button type="button" class="chip" data-filter="all" aria-pressed="true">All</button>
      <button type="button" class="chip" data-filter="matched" aria-pressed="false">Matched</button>
      <button type="button" class="chip" data-filter="unmatched" aria-pressed="false">Unmatched</button>
      <button type="button" class="chip" data-filter="invalid" aria-pressed="false">Invalid</button>
      <button type="button" class="chip" data-filter="duplicate" aria-pressed="false">Duplicate</button>
    </div>
    <p id="record-count" class="muted"></p>
    <div class="table-wrap">
      <table class="records">
        <thead>
          <tr><th>Line</th><th>Valid</th><th>Format</th><th>Digits</th><th>OPC</th><th>DPC</th><th>SLS</th><th>Prefix</th><th>Target</th><th>Dup</th><th>Framing</th><th>Issues</th></tr>
        </thead>
        <tbody id="records-body"></tbody>
      </table>
    </div>
  </section>

  <section id="tab-preview" class="panel" role="tabpanel" hidden>
    <p id="mermaid-note" class="muted"></p>
    <article id="report-preview" class="md"></article>
  </section>

  <section id="tab-source" class="panel" role="tabpanel" hidden>
    <pre id="markdown-source" class="source"></pre>
  </section>
</main>
__GUI_MERMAID_SCRIPT__
<script src="/app.js"></script>
</body>
</html>
)GUIHTML";

const char kAppCss[] = R"GUICSS(:root {
  color-scheme: light dark;
  --bg: #f6f7f9; --fg: #1b1f24; --panel: #ffffff; --muted: #59636e;
  --border: #d0d7de; --accent: #2f6fde; --ok: #1a7f37; --bad: #cf222e;
  --warn: #9a6700; --code: #f0f3f6;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #0d1117; --fg: #e6edf3; --panel: #161b22; --muted: #9198a1;
    --border: #30363d; --accent: #4493f8; --ok: #3fb950; --bad: #f85149;
    --warn: #d29922; --code: #1f262e;
  }
}
* { box-sizing: border-box; }
[hidden] { display: none !important; }
body { margin: 0; font: 14px/1.45 system-ui, -apple-system, "Segoe UI", sans-serif; background: var(--bg); color: var(--fg); }
header.top { padding: 12px 20px; border-bottom: 1px solid var(--border); background: var(--panel); display: flex; align-items: baseline; gap: 12px; flex-wrap: wrap; }
header.top h1 { font-size: 18px; margin: 0; }
.badge { margin: 0; color: var(--muted); font-size: 12px; }
main { padding: 16px 20px; max-width: 1200px; margin: 0 auto; }
.panel { background: var(--panel); border: 1px solid var(--border); border-radius: 8px; padding: 14px; margin-bottom: 14px; }
h2 { font-size: 15px; margin: 0 0 10px; }
.grid2 { display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); gap: 12px; }
label { display: block; font-weight: 600; margin: 6px 0 4px; }
textarea { width: 100%; font: 12px/1.4 ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; background: var(--code); color: var(--fg); border: 1px solid var(--border); border-radius: 6px; padding: 8px; resize: vertical; }
input[type=file] { margin: 6px 0; font-size: 12px; color: var(--muted); }
.controls { display: flex; flex-wrap: wrap; gap: 10px; align-items: flex-end; margin-top: 8px; }
.controls label { margin: 0; display: flex; flex-direction: column; gap: 3px; font-weight: 500; color: var(--muted); }
select, input[type=number], button { font: inherit; padding: 5px 8px; border-radius: 6px; border: 1px solid var(--border); background: var(--panel); color: var(--fg); }
input[type=number] { width: 90px; }
button { cursor: pointer; }
button:focus-visible, select:focus-visible, textarea:focus-visible, input:focus-visible { outline: 2px solid var(--accent); outline-offset: 1px; }
#analyze { background: var(--accent); color: #fff; border-color: transparent; font-weight: 600; }
#status { margin: 8px 0 0; min-height: 1.4em; }
#status.error { color: var(--bad); }
.muted { color: var(--muted); font-size: 12px; }
.kpis { display: grid; grid-template-columns: repeat(auto-fit, minmax(130px, 1fr)); gap: 10px; }
.kpi { border: 1px solid var(--border); border-radius: 8px; padding: 8px 10px; }
.kpi .v { font-size: 20px; font-weight: 700; }
.kpi .l { color: var(--muted); font-size: 12px; }
.actions, .filters { display: flex; flex-wrap: wrap; gap: 6px; margin-bottom: 10px; }
.tabs { display: flex; gap: 6px; margin: 0 0 10px; }
.tab { border-radius: 6px 6px 0 0; }
.tab[aria-selected="true"] { background: var(--accent); color: #fff; border-color: transparent; }
.chip[aria-pressed="true"] { background: var(--accent); color: #fff; border-color: transparent; }
.table-wrap { overflow-x: auto; }
table.records { border-collapse: collapse; width: 100%; font: 12px ui-monospace, Menlo, Consolas, monospace; }
table.records th, table.records td { border-bottom: 1px solid var(--border); padding: 5px 7px; text-align: left; white-space: nowrap; }
table.records td.issues { white-space: normal; min-width: 200px; }
tr.row-invalid td:nth-child(2) { color: var(--bad); font-weight: 700; }
tr.row-valid td:nth-child(2) { color: var(--ok); font-weight: 700; }
.dup { color: var(--warn); font-weight: 700; }
.md { overflow-wrap: anywhere; }
.table-scroll { overflow-x: auto; max-width: 100%; }
.md table { border-collapse: collapse; margin: 8px 0; font-size: 12px; }
.md th, .md td { border: 1px solid var(--border); padding: 4px 6px; vertical-align: top; }
.md code, .md pre, .source { background: var(--code); border-radius: 4px; }
.md code { padding: 1px 4px; font-size: 12px; }
.md pre { padding: 8px; overflow-x: auto; }
.md blockquote { margin: 8px 0; padding: 4px 10px; border-left: 3px solid var(--warn); color: var(--muted); }
.diagram { background: #ffffff; color: #111111; border: 1px solid var(--border); border-radius: 6px; padding: 10px; margin: 10px 0; overflow: auto; }
.diagram svg { max-width: 100%; height: auto; }
.diag-error { color: var(--bad); }
.source { padding: 10px; overflow: auto; white-space: pre; max-height: 70vh; font: 12px/1.4 ui-monospace, Menlo, Consolas, monospace; }
)GUICSS";

const char kAppJs[] = R"GUIJS((function () {
  "use strict";

  var MAX_HEX_BYTES = 1024 * 1024;        // client-side guard; the server caps the whole body at 4 MiB
  var MAX_PREFIX_BYTES = 256 * 1024;
  var ROW_LIMIT = 1000;
  var DEBOUNCE_MS = 400;

  function byId(id) { return document.getElementById(id); }

  function metaContent(name) {
    var m = document.querySelector('meta[name="' + name + '"]');
    return m ? m.getAttribute("content") : "";
  }

  // The terminal prints the session token as a URL fragment. Read it once, keep it
  // in memory, and remove it from the address bar.
  var TOKEN = (function () {
    var match = /[#&]token=([0-9a-f]{32})/.exec(window.location.hash || "");
    try {
      window.history.replaceState(null, "", window.location.pathname + window.location.search);
    } catch (err) {
      // Address-bar cleanup is best effort.
    }
    return match ? match[1] : "";
  })();

  var MERMAID_ON = metaContent("sccp-gui-mermaid") === "1";

  var ui = {
    hex: byId("hex"),
    prefix: byId("prefix"),
    hexFile: byId("hex-file"),
    prefixFile: byId("prefix-file"),
    offsetUnit: byId("offset-unit"),
    offsetValue: byId("offset-value"),
    framing: byId("framing"),
    strict: byId("strict"),
    maskIdentifiers: byId("mask-identifiers"),
    style: byId("mermaid-style"),
    analyze: byId("analyze"),
    status: byId("status"),
    kpis: byId("kpis"),
    filters: byId("filters"),
    recordCount: byId("record-count"),
    rows: byId("records-body"),
    preview: byId("report-preview"),
    previewNote: byId("mermaid-note"),
    source: byId("markdown-source"),
    copy: byId("copy-md"),
    downloadMd: byId("download-md"),
    downloadJson: byId("download-json")
  };

  var state = {
    report: null,
    markdown: "",
    filter: "all",
    requestSeq: 0,
    previewSeq: 0,
    timer: null
  };
  var diagramSeq = 0;

  if (MERMAID_ON && window.mermaid && typeof window.mermaid.initialize === "function") {
    window.mermaid.initialize({ startOnLoad: false, securityLevel: "strict", theme: "neutral" });
  }

  // ---------- small helpers (textContent only) ----------

  function el(tag, className, text) {
    var node = document.createElement(tag);
    if (className) { node.className = className; }
    if (text !== undefined && text !== null) { node.textContent = String(text); }
    return node;
  }

  function dash(value) {
    return (value === null || value === undefined || value === "") ? "-" : String(value);
  }

  function setStatus(text, isError) {
    ui.status.textContent = text;
    ui.status.className = isError ? "error" : "";
  }

  // ---------- analysis request ----------

  function scheduleAnalyze() {
    window.clearTimeout(state.timer);
    state.timer = window.setTimeout(analyze, DEBOUNCE_MS);
  }

  function clearResults() {
    state.report = null;
    state.markdown = "";
    ui.kpis.textContent = "";
    ui.rows.textContent = "";
    ui.recordCount.textContent = "";
    renderSource();
    renderPreview();
  }

  function analyze() {
    window.clearTimeout(state.timer);
    if (!ui.hex.value.trim()) {
      state.requestSeq += 1;
      clearResults();
      setStatus("Paste or load a hex dump to begin.", false);
      return;
    }
    if (!TOKEN) {
      setStatus("This page has no session token. Reopen the URL that sccp-gt-gui printed in the terminal.", true);
      return;
    }

    var seq = ++state.requestSeq;
    setStatus("Analyzing...", false);

    var form = new URLSearchParams();
    form.set("hex", ui.hex.value);
    form.set("prefix", ui.prefix.value);
    form.set("offset_unit", ui.offsetUnit.value);
    form.set("offset_value", ui.offsetValue.value || "0");
    form.set("framing", ui.framing.value);
    form.set("strict", ui.strict.checked ? "1" : "0");
    form.set("mask_identifiers", ui.maskIdentifiers.checked ? "1" : "0");
    form.set("mermaid_style", ui.style.value);

    fetch("/api/analyze", {
      method: "POST",
      headers: {
        "Content-Type": "application/x-www-form-urlencoded",
        "X-GUI-Token": TOKEN
      },
      body: form.toString(),
      cache: "no-store",
      credentials: "omit",
      redirect: "error"
    }).then(function (response) {
      return response.json().catch(function () {
        return { ok: false, error: "unreadable server response (HTTP " + response.status + ")" };
      });
    }).then(function (json) {
      if (seq !== state.requestSeq) { return; }
      if (!json || json.ok !== true) {
        clearResults();
        setStatus(json && json.error ? json.error : "analysis failed", true);
        return;
      }
      applyResult(json);
    }).catch(function (err) {
      if (seq !== state.requestSeq) { return; }
      setStatus("Request failed: " + (err && err.message ? err.message : String(err)), true);
    });
  }

  function applyResult(json) {
    state.report = json.report;
    state.markdown = json.markdown || "";
    setStatus("Analyzed " + state.report.stats.total + " record(s).", false);
    renderKpis(state.report.stats);
    renderRecords();
    renderSource();
    renderPreview();
  }

  // ---------- KPI cards and record table ----------

  function renderKpis(stats) {
    var cards = [
      ["Total", stats.total],
      ["Valid", stats.valid],
      ["Invalid", stats.invalid],
      ["Unique GT", stats.unique_digits],
      ["Duplicate hits (repeats)", stats.duplicates],
      ["Rows in duplicate groups", stats.duplicate_rows],
      ["Matched", stats.matched],
      ["Unmatched", stats.unmatched],
      ["Digit length mean", Number(stats.digit_len_mean).toFixed(2)],
      ["Digit length min", stats.digit_len_min],
      ["Digit length max", stats.digit_len_max]
    ];
    ui.kpis.textContent = "";
    cards.forEach(function (card) {
      var box = el("div", "kpi");
      box.appendChild(el("div", "v", card[1]));
      box.appendChild(el("div", "l", card[0]));
      ui.kpis.appendChild(box);
    });
  }

  // v1.0.2: duplicate rows are the First and Repeat records of the record-level rule.
  function duplicateLineSet(report) {
    var set = {};
    (report.records || []).forEach(function (rec) {
      if (rec.dup_status === "first" || rec.dup_status === "repeat") { set[rec.line] = true; }
    });
    return set;
  }

  function passesFilter(rec, filter, dups) {
    switch (filter) {
      case "matched": return rec.valid && rec.matched_prefix !== null;
      case "unmatched": return rec.valid && rec.matched_prefix === null;
      case "invalid": return !rec.valid;
      case "duplicate": return dups[rec.line] === true;
      default: return true;
    }
  }

  function recordRow(rec, isDup) {
    var tr = el("tr", rec.valid ? "row-valid" : "row-invalid");
    var mt = rec.mtp3 || {};
    tr.appendChild(el("td", "", rec.line));
    tr.appendChild(el("td", "", rec.valid ? "yes" : "no"));
    tr.appendChild(el("td", "", rec.format));
    tr.appendChild(el("td", "", dash(rec.digits)));
    tr.appendChild(el("td", "", mt.valid ? mt.opc : "-"));
    tr.appendChild(el("td", "", mt.valid ? mt.dpc : "-"));
    tr.appendChild(el("td", "", mt.valid ? mt.sls : "-"));
    tr.appendChild(el("td", "", dash(rec.matched_prefix)));
    tr.appendChild(el("td", "", dash(rec.route_target)));
    tr.appendChild(el("td", isDup ? "dup" : "", isDup ? rec.dup_status : "-"));
    var framingNotes = (rec.framing_issues || []).concat((rec.framing_notes || []).map(function (n) { return "note: " + n; }));
    var framingText = rec.framing_used ? rec.framing_used : "-";
    if (framingNotes.length) { framingText += ": " + framingNotes.join("; "); }
    tr.appendChild(el("td", "", framingText));
    var notes = (rec.issues || []).concat((rec.warnings || []).map(function (w) { return "warn: " + w; }));
    tr.appendChild(el("td", "issues", notes.length ? notes.join("; ") : "-"));
    return tr;
  }

  function renderRecords() {
    ui.rows.textContent = "";
    if (!state.report) {
      ui.recordCount.textContent = "";
      return;
    }
    var dups = duplicateLineSet(state.report);
    var records = state.report.records || [];
    var matching = 0;
    var shown = 0;
    records.forEach(function (rec) {
      if (!passesFilter(rec, state.filter, dups)) { return; }
      matching += 1;
      if (shown < ROW_LIMIT) {
        ui.rows.appendChild(recordRow(rec, dups[rec.line] === true));
        shown += 1;
      }
    });
    var text = matching + " of " + records.length + " record(s) match this filter";
    if (matching > shown) { text += "; showing the first " + shown; }
    ui.recordCount.textContent = text + ".";
  }

  // ---------- Markdown preview (the report's own subset: headings, tables, code fences, quotes, paragraphs) ----------

  function splitRow(line) {
    var s = line.trim();
    if (s.charAt(0) === "|") { s = s.slice(1); }
    if (s.charAt(s.length - 1) === "|" && s.charAt(s.length - 2) !== "\\") { s = s.slice(0, -1); }
    var cells = [];
    var cur = "";
    for (var k = 0; k < s.length; k += 1) {
      var ch = s.charAt(k);
      if (ch === "\\" && s.charAt(k + 1) === "|") {
        cur += "|";
        k += 1;
      } else if (ch === "|") {
        cells.push(cur.trim());
        cur = "";
      } else {
        cur += ch;
      }
    }
    cells.push(cur.trim());
    return cells;
  }

  function appendInline(node, text) {
    var pattern = /(`[^`]+`|_[^_]+_)/g;
    var last = 0;
    var match;
    while ((match = pattern.exec(text)) !== null) {
      if (match.index > last) {
        node.appendChild(document.createTextNode(text.slice(last, match.index)));
      }
      var token = match[0];
      if (token.charAt(0) === "`") {
        node.appendChild(el("code", "", token.slice(1, -1)));
      } else {
        node.appendChild(el("em", "", token.slice(1, -1)));
      }
      last = match.index + token.length;
    }
    if (last < text.length) {
      node.appendChild(document.createTextNode(text.slice(last)));
    }
  }

  function rowNode(cells, cellTag) {
    var tr = el("tr");
    cells.forEach(function (text) {
      var cell = el(cellTag);
      appendInline(cell, text);
      tr.appendChild(cell);
    });
    return tr;
  }

  // Returns the mermaid blocks found, each with the box that will hold its diagram.
  function renderMarkdown(md, root) {
    var lines = md.split("\n");
    var jobs = [];
    var i = 0;
    while (i < lines.length) {
      var line = lines[i];
      if (/^\s*$/.test(line)) {
        i += 1;
        continue;
      }

      var fence = /^```\s*([A-Za-z0-9_-]*)\s*$/.exec(line);
      if (fence) {
        var body = [];
        i += 1;
        while (i < lines.length && !/^```\s*$/.test(lines[i])) {
          body.push(lines[i]);
          i += 1;
        }
        i += 1;
        if (fence[1] === "mermaid") {
          var box = el("div", "diagram");
          root.appendChild(box);
          jobs.push({ box: box, code: body.join("\n") });
        } else {
          var pre = el("pre");
          pre.appendChild(el("code", "", body.join("\n")));
          root.appendChild(pre);
        }
        continue;
      }

      var heading = /^(#{1,6})\s+(.*)$/.exec(line);
      if (heading) {
        var h = el("h" + heading[1].length);
        appendInline(h, heading[2]);
        root.appendChild(h);
        i += 1;
        continue;
      }

      if (line.charAt(0) === "|" && i + 1 < lines.length && /^\|?\s*:?-{3,}/.test(lines[i + 1])) {
        var table = el("table");
        var thead = el("thead");
        thead.appendChild(rowNode(splitRow(line), "th"));
        table.appendChild(thead);
        var tbody = el("tbody");
        i += 2;
        while (i < lines.length && lines[i].charAt(0) === "|") {
          tbody.appendChild(rowNode(splitRow(lines[i]), "td"));
          i += 1;
        }
        table.appendChild(tbody);
        var scroll = el("div", "table-scroll");
        scroll.appendChild(table);
        root.appendChild(scroll);
        continue;
      }

      if (line.charAt(0) === ">") {
        var quoted = [];
        while (i < lines.length && lines[i].charAt(0) === ">") {
          quoted.push(lines[i].replace(/^>\s?/, ""));
          i += 1;
        }
        var quote = el("blockquote");
        appendInline(quote, quoted.join(" "));
        root.appendChild(quote);
        continue;
      }

      var paragraph = [];
      while (i < lines.length && !/^\s*$/.test(lines[i]) && !/^(#{1,6}\s|```|\||>)/.test(lines[i])) {
        paragraph.push(lines[i]);
        i += 1;
      }
      if (paragraph.length === 0) {
        paragraph.push(line);
        i += 1;
      }
      var p = el("p");
      appendInline(p, paragraph.join(" "));
      root.appendChild(p);
    }
    return jobs;
  }

  function drawDiagram(job, seq) {
    var box = job.box;
    function showSource(reason) {
      box.textContent = "";
      box.appendChild(el("p", "diag-error", reason));
      box.appendChild(el("pre", "", job.code));
    }

    var api = window.mermaid;
    if (!MERMAID_ON || !api || typeof api.render !== "function") {
      showSource(MERMAID_ON ? "Mermaid renderer did not load; showing source." : "Diagram rendering is off; showing source.");
      return;
    }

    diagramSeq += 1;
    var id = "sccp-diagram-" + diagramSeq;
    Promise.resolve()
      .then(function () { return api.render(id, job.code); })
      .then(function (out) {
        if (seq !== state.previewSeq) { return; }
        var svgText = (out && typeof out === "object") ? out.svg : out;
        var doc = new DOMParser().parseFromString(String(svgText), "image/svg+xml");
        var svg = doc.documentElement;
        if (!svg || svg.nodeName.toLowerCase() !== "svg") {
          throw new Error("renderer returned no SVG");
        }
        box.textContent = "";
        box.appendChild(document.importNode(svg, true));
      })
      .catch(function (err) {
        if (seq !== state.previewSeq) { return; }
        showSource("Diagram failed to render (" + (err && err.message ? err.message : String(err)) + "); showing source.");
      });
  }

  function renderPreview() {
    var seq = ++state.previewSeq;
    ui.preview.textContent = "";
    ui.previewNote.textContent = MERMAID_ON
      ? ""
      : "Diagram rendering is off. Start sccp-gt-gui with --mermaid-js PATH to draw diagrams; until then their Mermaid source is shown.";
    if (!state.markdown) { return; }
    renderMarkdown(state.markdown, ui.preview).forEach(function (job) {
      drawDiagram(job, seq);
    });
  }

  function renderSource() {
    ui.source.textContent = state.markdown || "No report yet. Paste or load a hex dump.";
  }

  // ---------- tabs, filters, actions, file loading ----------

  function selectTab(name) {
    Array.prototype.forEach.call(document.querySelectorAll(".tab"), function (tab) {
      tab.setAttribute("aria-selected", tab.getAttribute("data-tab") === name ? "true" : "false");
    });
    byId("tab-records").hidden = name !== "records";
    byId("tab-preview").hidden = name !== "preview";
    byId("tab-source").hidden = name !== "source";
  }

  function copyMarkdown() {
    if (!state.markdown) {
      setStatus("There is no report to copy yet.", true);
      return;
    }
    if (!navigator.clipboard || !navigator.clipboard.writeText) {
      setStatus("Clipboard access is unavailable here; select the text in Markdown source instead.", true);
      return;
    }
    navigator.clipboard.writeText(state.markdown).then(
      function () { setStatus("Markdown copied to the clipboard.", false); },
      function () { setStatus("The browser refused clipboard access; select the text in Markdown source instead.", true); }
    );
  }

  function download(name, type, text) {
    var url = window.URL.createObjectURL(new Blob([text], { type: type }));
    var link = el("a");
    link.href = url;
    link.download = name;
    document.body.appendChild(link);
    link.click();
    link.remove();
    window.setTimeout(function () { window.URL.revokeObjectURL(url); }, 1000);
  }

  function loadFileInto(input, target, limit) {
    input.addEventListener("change", function () {
      var file = input.files && input.files[0];
      input.value = "";
      if (!file) { return; }
      if (file.size > limit) {
        setStatus("That file is larger than " + Math.round(limit / 1024) + " KiB.", true);
        return;
      }
      var reader = new FileReader();
      reader.onload = function () {
        target.value = String(reader.result);
        scheduleAnalyze();
      };
      reader.onerror = function () { setStatus("The file could not be read.", true); };
      reader.readAsText(file);
    });
  }

  function wire() {
    [ui.hex, ui.prefix, ui.offsetValue].forEach(function (node) {
      node.addEventListener("input", scheduleAnalyze);
    });
    [ui.offsetUnit, ui.framing, ui.strict, ui.maskIdentifiers, ui.style].forEach(function (node) {
      node.addEventListener("change", scheduleAnalyze);
    });
    ui.analyze.addEventListener("click", analyze);
    loadFileInto(ui.hexFile, ui.hex, MAX_HEX_BYTES);
    loadFileInto(ui.prefixFile, ui.prefix, MAX_PREFIX_BYTES);

    ui.filters.addEventListener("click", function (ev) {
      var button = ev.target.closest ? ev.target.closest("button[data-filter]") : null;
      if (!button) { return; }
      state.filter = button.getAttribute("data-filter");
      Array.prototype.forEach.call(ui.filters.querySelectorAll("button[data-filter]"), function (b) {
        b.setAttribute("aria-pressed", b === button ? "true" : "false");
      });
      renderRecords();
    });

    Array.prototype.forEach.call(document.querySelectorAll(".tab"), function (tab) {
      tab.addEventListener("click", function () {
        selectTab(tab.getAttribute("data-tab"));
      });
    });

    ui.copy.addEventListener("click", copyMarkdown);
    ui.downloadMd.addEventListener("click", function () {
      if (!state.markdown) {
        setStatus("There is no report to download yet.", true);
        return;
      }
      download("sccp-gt-report.md", "text/markdown", state.markdown);
    });
    ui.downloadJson.addEventListener("click", function () {
      if (!state.report) {
        setStatus("There is no report to download yet.", true);
        return;
      }
      download("sccp-gt-report.json", "application/json", JSON.stringify(state.report, null, 2) + "\n");
    });
  }

  wire();
  selectTab("records");
  renderSource();
  setStatus("Paste or load a hex dump to begin.", false);
})();
)GUIJS";

}  // namespace gti::gui
