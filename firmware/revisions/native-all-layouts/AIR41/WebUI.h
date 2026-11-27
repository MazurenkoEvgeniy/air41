#pragma once
#include <Arduino.h>

static const char WEB_UI[] PROGMEM = R"AIR41HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light dark">
<title>AIR 41</title>
<style>
  #air41-local {
    color-scheme: light dark;
    --bg: light-dark(#f3f4ef, #17201c);
    --panel: light-dark(#fbfcf8, #202b25);
    --line: light-dark(#d8e0d7, #35453b);
    --ink: light-dark(#192c23, #e7efe8);
    --muted: light-dark(#526759, #a8bcae);
    --accent: light-dark(#255c43, #a0d7b0);
    --accent-bg: light-dark(#e0eee3, #304638);
    --warn: light-dark(#a43229, #ff9e8e);
    --warn-bg: light-dark(#fae9e4, #4c302b);
    --white-on-accent: light-dark(#fff, #17281e);
    color: var(--ink);
    background: var(--bg);
    border: 1px solid var(--line);
    border-radius: 18px;
    overflow: hidden;
    font: 15px/1.45 system-ui, sans-serif;
    box-sizing: border-box;
  }
  #air41-local *, #air41-local *::before, #air41-local *::after { box-sizing: inherit; }
  #air41-local [hidden] { display: none !important; }
  #air41-local h1, #air41-local h2, #air41-local p, #air41-local figure { margin: 0; }
  #air41-local header {
    display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap;
    gap: 12px 20px; padding: 13px clamp(13px, 3vw, 30px);
    background: var(--panel); border-bottom: 1px solid var(--line);
  }
  #air41-local .brand { display:flex; align-items:center; gap:9px; font-weight: 820; letter-spacing: .11em; }
  #air41-local .brand-mark {
    display: grid; place-content: center; align-items: end; grid-auto-flow: column;
    gap: 2px; width: 28px; height: 28px; background: var(--accent); border-radius: 7px;
  }
  #air41-local .brand-mark i { display:block; width: 2px; height: 5px; background: var(--white-on-accent); }
  #air41-local .brand-mark i:nth-child(2) { height: 9px; }
  #air41-local .brand-mark i:nth-child(3) { height: 13px; }
  #air41-local .navigation { display:flex; align-items:center; flex-wrap: wrap; gap: 3px; }
  #air41-local button, #air41-local select, #air41-local input {
    font: inherit; min-height: 36px; color: inherit;
  }
  #air41-local button { border: 1px solid transparent; background: transparent; }
  #air41-local button:focus-visible, #air41-local select:focus-visible, #air41-local input:focus-visible {
    outline: 2px solid var(--accent); outline-offset: 2px;
  }
  #air41-local .navigation button, #air41-local .segment button {
    color: var(--muted); border-radius: 7px; padding: 5px 11px; font-size: 13px; font-weight: 680;
  }
  #air41-local .navigation button[aria-selected="true"], #air41-local .segment button[aria-pressed="true"] {
    color: var(--accent); background: var(--accent-bg);
  }
  #air41-local .connection {
    display: flex; align-items: center; gap: 7px; color: var(--muted); font-size: 13px;
    white-space: nowrap;
  }
  #air41-local .connection::before { content:""; background: var(--accent); border-radius: 50%; width:7px; height:7px; }
  #air41-local[data-wifi="ap"] .connection::before { background: var(--warn); }
  #air41-local .area { padding: clamp(15px, 3vw, 30px); }
  #air41-local .headline {
    display: flex; align-items: flex-end; justify-content: space-between; flex-wrap: wrap;
    column-gap: 15px; row-gap: 5px; margin-bottom: 19px;
  }
  #air41-local .headline h1 { font-size: clamp(24px, 3.7vw, 34px); letter-spacing:-.045em; line-height:1.12; }
  #air41-local .headline p, #air41-local .subtle { font-size:13px; color:var(--muted); }
  #air41-local .measurements { display:grid; grid-template-columns:repeat(3,minmax(0,1fr)); gap:10px; margin-bottom: 15px; }
  #air41-local .meter {
    text-align:left; background:var(--panel); border:1px solid var(--line);
    border-radius:12px; min-width:0; padding:13px 14px 12px;
  }
  #air41-local .meter[aria-pressed="true"] { border-color:var(--accent); }
  #air41-local .meter-label { display:block; color:var(--muted); font-size:13px; font-weight:650; }
  #air41-local .reading { display:flex; align-items:baseline; gap:5px; flex-wrap:wrap; }
  #air41-local .value {
    font-size:clamp(22px, 4.1vw, 38px); letter-spacing:-.045em; font-weight:740;
    line-height:1.23; font-variant-numeric:tabular-nums;
  }
  #air41-local .meter small { color:var(--muted); font-weight:650; }
  #air41-local .meter-note { display:block; color:var(--muted); font-size:12px; padding-top:4px; }
  #air41-local .meter-alert, #air41-local .alert-reading { color:var(--warn); }
  #air41-local .box { min-width: 0; background:var(--panel); border:1px solid var(--line); border-radius:12px; padding:15px; }
  #air41-local .box h2 { font-size:17px; letter-spacing:-.02em; }
  #air41-local .chart-head { display:flex; align-items:center; justify-content:space-between; flex-wrap:wrap; gap:7px 10px; }
  #air41-local .segment { display:flex; flex-wrap:wrap; align-items:center; gap:3px; }
  #air41-local .chart { width:100%; height:222px; display:block; margin-top:10px; overflow:visible; }
  #air41-local .chart text { font-family: system-ui,sans-serif; font-size:11px; fill:var(--muted); }
  #air41-local .chart .chart-label { font-size:11px; font-weight:700; fill:var(--ink); }
  #air41-local .chart .threshold-label { font-size:11px; fill:var(--warn); }
  #air41-local .chart .grid-line { stroke:var(--line); stroke-width:1; }
  #air41-local .chart .series-line { fill:none; stroke:var(--accent); stroke-width:2.4; stroke-linecap:round; stroke-linejoin:round; }
  #air41-local .chart .threshold-line { stroke:var(--warn); stroke-width:1; stroke-dasharray:4 4; opacity:.75; }
  #air41-local .chart .data-point { fill:transparent; pointer-events:all; }
  #air41-local .axis-detail { font-size:12px; color:var(--muted); min-height:20px; padding-top:1px; }
  #air41-local .form-grid { display:grid; grid-template-columns:minmax(205px, .75fr) minmax(0,1.25fr); gap:13px; }
  #air41-local form { display:grid; gap:13px; align-content:start; }
  #air41-local label.field { display:grid; gap:5px; font-size:13px; font-weight:670; }
  #air41-local select, #air41-local input {
    width:100%; background:var(--bg); border:1px solid var(--line); border-radius:7px; padding:6px 9px;
  }
  #air41-local .action {
    justify-self:start; min-height:40px; padding:8px 13px; background:var(--accent);
    color:var(--white-on-accent); border-radius:8px; font-weight:720; font-size:13px;
  }
  #air41-local .result { font-size:13px; min-height:19px; color:var(--accent); }
  #air41-local .epaper-box { display:grid; align-content:start; gap:12px; }
  #air41-local .epaper {
    position:relative; width:100%; max-width:500px; aspect-ratio:296/128; container-type:inline-size;
    color:#171915; background:#f5f2e5; border:1px solid #22281f; border-radius:4px; overflow:hidden;
  }
  #air41-local .paper-lead { position:absolute; top:3cqw; left:3.7cqw; right:52cqw; }
  #air41-local .paper-caption { font-size:3.8cqw; font-weight:750; }
  #air41-local .paper-number { font-size:14.5cqw; font-weight:830; letter-spacing:-.06em; line-height:1; }
  #air41-local .epaper[data-alert="true"] .paper-number, #air41-local .epaper[data-alert="true"] .paper-status { color:#ad201f; }
  #air41-local .paper-status { font-size:3.8cqw; font-weight:750; margin-top:.7cqw; }
  #air41-local .paper-mini {
    position:absolute; top:32.8cqw; left:3.7cqw; right:52cqw;
    padding-top:.8cqw; border-top:1px solid #171915; display:flex; gap:3cqw;
    font-size:4.15cqw; font-weight:750;
  }
  #air41-local .paper-history {
    position:absolute; top:3cqw; bottom:2.1cqw; left:50cqw; right:3.7cqw;
    padding-left:2.5cqw; border-left:1px solid #171915; font-size:3.6cqw; font-weight:750;
  }
  #air41-local .paper-history svg { display:block; width:100%; height:auto; margin-top:1cqw; }
  #air41-local .paper-climate { display:none; }
  #air41-local .epaper[data-layout="large"] .paper-lead { right:37cqw; top:5cqw; }
  #air41-local .epaper[data-layout="large"] .paper-number { font-size:21.3cqw; }
  #air41-local .epaper[data-layout="large"] .paper-mini, #air41-local .epaper[data-layout="large"] .paper-history { display:none; }
  #air41-local .epaper[data-layout="large"] .paper-climate {
    display:grid; gap:5cqw; position:absolute; top:6.3cqw; left:66cqw; right:4cqw;
    padding-left:3cqw; border-left:1px solid #171915; font-size:3.7cqw; font-weight:650;
  }
  #air41-local .epaper[data-layout="co2"] .paper-lead { inset:6.8cqw 2.7cqw 1.8cqw; text-align:center; }
  #air41-local .epaper[data-layout="co2"] .paper-number {
    font-size:26cqw; line-height:1; letter-spacing:-.04em; font-variant-numeric:tabular-nums;
  }
  #air41-local .epaper[data-layout="co2"] :is(.paper-status,.paper-mini,.paper-history) { display:none; }
  #air41-local .paper-climate strong { display:block; font-size:5.65cqw; line-height:1.15; }
  #air41-local .network-mode { margin-bottom:12px; }
  #air41-local .network-info { display:grid; gap:9px; align-content:start; }
  #air41-local .network-info dl {
    margin:5px 0 0; display:grid; grid-template-columns:auto minmax(0,1fr); gap:9px 12px; align-items:baseline;
  }
  #air41-local .network-info dt { color:var(--muted); font-size:13px; }
  #air41-local .network-info dd { margin:0; overflow-wrap:anywhere; font-weight:680; }
  #air41-local .network-info code { font-size:13px; }
  @media (max-width:650px) {
    #air41-local .form-grid { grid-template-columns:1fr; }
    #air41-local .epaper-box { grid-row:1; }
  }
  @media (max-width:450px) {
    #air41-local header { gap:8px; }
    #air41-local .navigation { order:3; flex-basis:100%; }
    #air41-local .meter { padding:9px 6px; }
    #air41-local .meter-label { font-size:11px; white-space:nowrap; }
    #air41-local .meter-note { font-size:11px; }
    #air41-local .measurements { gap:5px; }
    #air41-local .box { padding:11px; }
    #air41-local .chart { height:194px; }
  }
  @media (pointer:coarse) {
    #air41-local button, #air41-local select, #air41-local input { min-height:44px; }
  }

  body { margin:0; min-height:100vh; padding:clamp(6px,2vw,20px); background:light-dark(#e8eee8,#101714); }
  #air41-local { max-width:1080px; margin:0 auto; }
  #air41-local button, #air41-local select { cursor:pointer; }
  #air41-local button:disabled { opacity:.65; cursor:wait; }
  #air41-local .epaper-header {
    position:absolute; top:0; left:3.5cqw; right:3.5cqw; height:4.9cqw; display:flex;
    align-items:center; justify-content:space-between; gap:2cqw; color:#171915;
    border-bottom:1px solid #171915; font-size:2.9cqw; font-weight:750;
  }
  #air41-local .epaper-header span:last-child { font-family:ui-monospace,monospace; }
  #air41-local .paper-lead, #air41-local .paper-history { top:7cqw; }
  #air41-local .paper-mini { top:35cqw; }
  #air41-local .epaper[data-layout="large"] .paper-lead { top:7.5cqw; }
  #air41-local .epaper[data-layout="large"] .paper-climate { top:8.5cqw; }
  #air41-local .chart .range { fill:var(--accent-bg); opacity:.87; }
  #air41-local .chart .sample-line { stroke:var(--accent); stroke-dasharray:4 4; opacity:.6; }
  #air41-local .chart { touch-action:pan-y; }
  #air41-local .choice-label { font-size:12px; color:var(--muted); }
</style>
</head>
<body>
<div id="air41-local" data-wifi="waiting">
  <header>
    <div class="brand"><span class="brand-mark" aria-hidden="true"><i></i><i></i><i></i></span>AIR 41</div>
    <nav class="navigation" aria-label="Разделы" role="tablist">
      <button type="button" role="tab" id="tab-main" aria-controls="panel-main" aria-selected="true">Показания</button>
      <button type="button" role="tab" id="tab-screen" aria-controls="panel-screen" aria-selected="false">Экран</button>
      <button type="button" role="tab" id="tab-wifi" aria-controls="panel-wifi" aria-selected="false">Wi-Fi</button>
    </nav>
    <span class="connection" id="network-indicator">Подключение…</span>
  </header>
  <main>
    <section class="area" id="panel-main" role="tabpanel" aria-labelledby="tab-main">
      <div class="headline"><h1>Воздух дома</h1><p id="sample-status" aria-live="polite">Ожидание данных</p></div>
      <div class="measurements" role="group" aria-label="Выбрать показатель для графика">
        <button type="button" class="meter" data-metric="co2" aria-pressed="true">
          <span class="meter-label">CO₂</span>
          <span class="reading"><span id="co2-value" class="value">—</span><small>ppm</small></span>
          <span class="meter-note" id="co2-note"></span>
        </button>
        <button type="button" class="meter" data-metric="temperature" aria-pressed="false">
          <span class="meter-label">Температура</span>
          <span class="reading"><span id="temperature-value" class="value">—</span><small>°C</small></span>
        </button>
        <button type="button" class="meter" data-metric="humidity" aria-pressed="false">
          <span class="meter-label">Влажность</span>
          <span class="reading"><span id="humidity-value" class="value">—</span><small>%</small></span>
        </button>
      </div>
      <figure class="box">
        <div class="chart-head">
          <h2 id="chart-title">История CO₂</h2>
          <div class="segment" role="group" aria-label="Период графика">
            <button type="button" data-hours="6" aria-pressed="true">6 часов</button>
            <button type="button" data-hours="24" aria-pressed="false">24 часа</button>
          </div>
        </div>
        <svg class="chart" id="chart" role="img" aria-labelledby="chart-title"></svg>
        <figcaption class="axis-detail" id="chart-detail">Загрузка истории…</figcaption>
        <p class="choice-label" id="history-storage"></p>
      </figure>
    </section>

    <section class="area" id="panel-screen" role="tabpanel" aria-labelledby="tab-screen" hidden>
      <div class="headline"><h1>Настройки экрана</h1><p>E-Paper 296 × 128</p></div>
      <div class="form-grid">
        <form class="box" id="screen-form">
          <label class="field">Вид экрана
            <select name="layout"><option value="0">Показания и график</option><option value="1">Крупные цифры</option><option value="2">Только CO₂ на весь экран</option></select>
          </label>
          <label class="field">Обновление экрана
            <select name="interval"><option value="3">Раз в 3 минуты</option><option value="5">Раз в 5 минут</option><option value="10">Раз в 10 минут</option></select>
          </label>
          <label class="field">Красный цвет от, ppm
            <input name="threshold" type="number" min="400" max="6000" step="1" value="1000" required>
          </label>
          <button class="action" type="submit">Применить к экрану</button>
          <p class="result" id="screen-result" aria-live="polite"></p>
        </form>
        <figure class="box epaper-box">
          <h2>Предпросмотр</h2>
          <div class="epaper" data-layout="graph" data-alert="false" id="epaper">
            <div class="epaper-header"><span id="epaper-mode">Подключение</span><span id="epaper-ip">—</span></div>
            <div class="paper-lead">
              <div class="paper-caption">CO₂ · ppm</div>
              <div class="paper-number" id="epaper-co2">—</div>
              <div class="paper-status" id="epaper-status">Ожидание замера</div>
            </div>
            <div class="paper-mini"><span data-temperature>—</span><span data-humidity>—</span></div>
            <div class="paper-history">CO₂ за 6 часов
              <svg viewBox="0 0 130 80" role="img" aria-label="График CO₂ на дисплее">
                <path d="M6 8V69H125" fill="none" stroke="#171915" stroke-width="1"/>
                <path id="epaper-threshold" fill="none" stroke="#ad201f" stroke-dasharray="3 3" stroke-width="1"/>
                <path id="epaper-line" fill="none" stroke="#171915" stroke-width="2"/>
                <circle id="epaper-point" r="2.1" fill="#171915" visibility="hidden"/>
              </svg>
            </div>
            <div class="paper-climate"><span>Температура<strong data-temperature>—</strong></span><span>Влажность<strong data-humidity>—</strong></span></div>
          </div>
          <figcaption class="subtle">Полное обновление дисплея занимает около 19 секунд.</figcaption>
        </figure>
      </div>
    </section>

    <section class="area" id="panel-wifi" role="tabpanel" aria-labelledby="tab-wifi" hidden>
      <div class="headline"><h1>Подключение</h1></div>
      <div class="form-grid">
        <div class="box network-info" aria-live="polite">
          <h2 id="wifi-title">Проверка подключения</h2>
          <dl>
            <dt>Сеть</dt><dd id="wifi-name">—</dd>
            <dt>IP устройства</dt><dd><a id="wifi-link"><code id="wifi-address">—</code></a></dd>
            <dt id="wifi-host-label" hidden>Имя устройства</dt><dd id="wifi-host" hidden><code>air41.local</code></dd>
          </dl>
          <p class="subtle" id="wifi-help"></p>
        </div>
        <form class="box" id="wifi-form">
          <h2>Подключить к домашней сети</h2>
          <label class="field">Имя сети Wi-Fi, 2,4 ГГц
            <input name="ssid" maxlength="32" placeholder="Имя сети (SSID)" required>
          </label>
          <label class="field">Пароль сети
            <input name="password" type="password" maxlength="63" autocomplete="new-password">
          </label>
          <button type="submit" class="action">Подключить</button>
          <p class="result" id="wifi-result" aria-live="polite"></p>
        </form>
      </div>
    </section>
  </main>
</div>

<script>
(() => {
  const root = document.getElementById("air41-local");
  const find = selector => root.querySelector(selector);
  const all = selector => Array.from(root.querySelectorAll(selector));
  const metrics = {
    co2: {title:"История CO₂", unit:"ppm", scale:1, nominal:[400,1600], step:400},
    temperature: {title:"История температуры", unit:"°C", scale:100, nominal:[18,30], step:3},
    humidity: {title:"История влажности", unit:"%", scale:100, nominal:[20,70], step:10}
  };
  const plot = find("#chart");
  const screenForm = find("#screen-form");
  const wifiForm = find("#wifi-form");
  const primaryTab = find("#tab-main");
  const ns = "http://www.w3.org/2000/svg";
  const formatted = new Intl.NumberFormat("ru-RU",{maximumFractionDigits:1});
  let state = null, metric = "co2", hours = 6, history = null, paperHistory = null;
  let loading = false, generation = 0, haveSettings = false, awaitingNetwork = false;
  let trace = null, previousMode = null;
  const fmt = v => formatted.format(v);

  async function api(path, options) {
    const response = await fetch(path, {cache:"no-store", ...options});
    const result = await response.json();
    if (!response.ok) throw Error(result.error || "Ошибка запроса");
    return result;
  }

  function selectTab(tab) {
    for (const button of all(".navigation button")) {
      const selected = button === tab;
      button.setAttribute("aria-selected", String(selected));
      find("#"+button.getAttribute("aria-controls")).hidden = !selected;
    }
    if (tab === primaryTab) {
      requestAnimationFrame(drawHistory);
      loadHistory();
    } else if (tab.id === "tab-screen") {
      refreshPreview();
      loadPaper();
    }
  }

  const tabs = all(".navigation button");
  tabs.forEach((tab,index) => {
    tab.addEventListener("click", () => selectTab(tab));
    tab.addEventListener("keydown", (event) => {
      if (event.key !== "ArrowLeft" && event.key !== "ArrowRight") return;
      event.preventDefault();
      const next = tabs[(index + (event.key === "ArrowLeft" ? -1 : 1) + tabs.length) % tabs.length];
      selectTab(next);
      next.focus();
    });
  });

  function setActive(selector, chosen) {
    all(selector).forEach(button => button.setAttribute("aria-pressed", String(button === chosen)));
  }

  all("[data-metric]").forEach(button => button.addEventListener("click", () => {
    metric = button.dataset.metric;
    setActive("[data-metric]",button);
    history = null;
    loadHistory();
  }));
  all("[data-hours]").forEach(button => button.addEventListener("click", () => {
    hours = +button.dataset.hours;
    setActive("[data-hours]",button);
    history = null;
    loadHistory();
  }));

  async function loadHistory() {
    const request = ++generation;
    loading = true;
    drawHistory();
    try {
      const result = await api("/api/history?hours="+hours+"&metric="+metric);
      if (request !== generation) return;
      history = result;
    } catch {
      if (request !== generation) return;
      history = null;
    }
    loading = false;
    drawHistory();
  }
  async function loadPaper() {
    try {
      paperHistory = await api("/api/history?hours=6&metric=co2");
      refreshPreview();
    } catch {}
  }

  function lineGroups(rows) {
    const lists = [];
    for (const row of rows) {
      const last = lists.at(-1);
      if (last && last.at(-1)[0] + 1 === row[0]) last.push(row);
      else lists.push([row]);
    }
    return lists;
  }

  function addGraphic(parent, tag, attrs, text) {
    const element = document.createElementNS(ns,tag);
    Object.entries(attrs).forEach(([key,v]) => element.setAttribute(key,v));
    if (text !== undefined) element.textContent = text;
    parent.append(element);
    return element;
  }

  function drawHistory() {
    const width=plot.clientWidth, height=plot.clientHeight;
    if (!width || !height) return;
    const type=metrics[metric];
    find("#chart-title").textContent=type.title;
    const rows=history?.rows || [];
    plot.setAttribute("viewBox","0 0 "+width+" "+height);
    plot.replaceChildren();
    trace=null;
    if (!rows.length) {
      addGraphic(plot,"text",{x:width/2,y:height/2,"text-anchor":"middle"},
        loading?"Загрузка истории…":history?"Пока нет измерений":"История недоступна");
      find("#chart-detail").textContent="";
      return;
    }

    const bottom=height-25, top=19, left=42, right=width-11;
    const low=Math.min(...rows.map(row=>row[2]))/type.scale;
    const high=Math.max(...rows.map(row=>row[3]))/type.scale;
    let lower=Math.min(type.nominal[0],Math.floor(low/type.step)*type.step);
    let upper=Math.max(type.nominal[1],Math.ceil(high/type.step)*type.step);
    let step=type.step;
    while ((upper-lower)/step>6) step*=2;
    const newest=history.now;
    const px = number => right-(newest-number)*(right-left)/(hours*60-1);
    const py = value => bottom-(value/type.scale-lower)*(bottom-top)/(upper-lower);
    const points=(rows,i)=>rows.map(row=>px(row[0]).toFixed(1)+","+py(row[i]).toFixed(1)).join(" ");
    const timeLabel=ago=>ago?"−"+ago+" ч":"сейчас";

    for (let v=lower;v<=upper;v+=step) {
      const yy=py(v*type.scale);
      addGraphic(plot,"line",{x1:left,x2:right,y1:yy,y2:yy,class:"grid-line"});
      addGraphic(plot,"text",{x:left-6,y:yy+4,"text-anchor":"end"},fmt(v));
    }
    if (metric==="co2" && state && state.threshold>lower && state.threshold<upper) {
      const yy=py(state.threshold);
      addGraphic(plot,"line",{x1:left,x2:right,y1:yy,y2:yy,class:"threshold-line"});
      addGraphic(plot,"text",{x:left+5,y:yy-5,class:"threshold-label"},"Порог "+state.threshold);
    }
    for (const group of lineGroups(rows)) {
      if (group.length===1) {
        const [n,avg,min,max]=group[0];
        addGraphic(plot,"line",{x1:px(n),x2:px(n),y1:py(min),y2:py(max),class:"sample-line"});
        addGraphic(plot,"circle",{cx:px(n),cy:py(avg),r:3,fill:"var(--accent)"});
        continue;
      }
      addGraphic(plot,"polygon",{points:points(group,3)+" "+points(group.slice().reverse(),2),class:"range"});
      addGraphic(plot,"polyline",{points:points(group,1),class:"series-line"});
    }
    const steps=width<360?2:4;
    for(let i=0;i<=steps;i++) {
      addGraphic(plot,"text",{x:left+(right-left)*i/steps,y:height-5,
        "text-anchor":i===0?"start":i===steps?"end":"middle"},timeLabel(hours*(steps-i)/steps));
    }
    const detail = "Мин. "+fmt(low)+" "+type.unit+" · макс. "+fmt(high)+" "+type.unit;
    find("#chart-detail").textContent=detail;
    const cursor=addGraphic(plot,"line",{x1:0,x2:0,y1:top,y2:bottom,class:"sample-line",opacity:0});
    trace = {rows,newest,left,right,px,type,cursor,detail};
  }

  function inspectPoint(event) {
    if (!trace) return;
    const {rows,newest,left,right,px,type,cursor}=trace;
    const visualX = event.clientX-plot.getBoundingClientRect().left;
    const fraction = Math.max(0,Math.min(1,(right-visualX)/(right-left)));
    const minute = newest-Math.round(fraction*(hours*60-1));
    const row = rows.reduce((best,current)=>Math.abs(current[0]-minute)<Math.abs(best[0]-minute)?current:best);
    if (Math.abs(row[0]-minute)>Math.max(1,Math.ceil((hours*60)/(right-left)*5))) {
      cursor.setAttribute("opacity","0");
      find("#chart-detail").textContent="Нет замеров в этом интервале";
      return;
    }
    const at = px(row[0]);
    cursor.setAttribute("x1",at);
    cursor.setAttribute("x2",at);
    cursor.setAttribute("opacity","1");
    const label = newest-row[0]===0 ? "Сейчас" : (newest-row[0])+" мин назад";
    find("#chart-detail").textContent=label+" · "+fmt(row[1]/type.scale)+" "+type.unit+
      " · мин. "+fmt(row[2]/type.scale)+" · макс. "+fmt(row[3]/type.scale);
  }
  plot.addEventListener("pointermove",inspectPoint);
  plot.addEventListener("click",inspectPoint);
  plot.addEventListener("pointerleave",()=>{
    if (!trace) return;
    trace.cursor.setAttribute("opacity","0");
    find("#chart-detail").textContent=trace.detail;
  });
  new ResizeObserver(drawHistory).observe(plot);

  function refreshPreview() {
    if (!state) return;
    const sample = state.sample;
    const threshold = +screenForm.elements.threshold.value || 1000;
    const paper = find("#epaper");
    paper.dataset.layout=["graph","large","co2"][Number(screenForm.elements.layout.value)] || "graph";
    const high=sample && sample.co2>=threshold;
    paper.dataset.alert=String(Boolean(high));
    find("#epaper-co2").textContent=sample?.co2 ?? "—";
    find("#epaper-status").textContent=!sample?"Ожидание замера":high?"Проветрить":"В норме";
    all("[data-temperature]").forEach(value=>value.textContent=sample?fmt(sample.temperature)+" °C":"—");
    all("[data-humidity]").forEach(value=>value.textContent=sample?fmt(sample.humidity)+" %":"—");
    find("#epaper-mode").textContent=state.mode==="station"?"● Wi-Fi подключён":state.mode==="ap"?"○ Точка доступа":"Подключение";
    find("#epaper-ip").textContent=state.mode==="waiting"?"—":state.ip;
    const rows=paperHistory?.rows || [];
    const maximum=Math.max(1600,...rows.map(row=>row[1]));
    const minimum=Math.min(400,...rows.map(row=>row[1]));
    const x=n=>125-(paperHistory.now-n)*119/359;
    const y=v=>69-(v-minimum)*61/(maximum-minimum);
    find("#epaper-line").setAttribute("d",lineGroups(rows).map(group=>group.map((row,i)=>
      (i?"L":"M")+x(row[0]).toFixed(1)+" "+y(row[1]).toFixed(1)).join(" ")).join(" "));
    const limit = find("#epaper-threshold");
    limit.setAttribute("d",threshold>minimum&&threshold<maximum?"M7 "+y(threshold)+"H125":"");
    const point=find("#epaper-point");
    const last=rows.at(-1);
    point.setAttribute("visibility",last?"visible":"hidden");
    if (last) {
      point.setAttribute("cx",x(last[0]));
      point.setAttribute("cy",y(last[1]));
    }
  }

  screenForm.addEventListener("input",refreshPreview);

  async function updateState() {
    try {
      state=await api("/api/state");
    } catch {
      find("#network-indicator").textContent="Нет связи с устройством";
      find("#sample-status").textContent="Последние загруженные данные";
      return;
    }
    if (!haveSettings) {
      for (const field of ["layout","interval","threshold"]) screenForm.elements[field].value=state[field];
      haveSettings=true;
      if (state.mode==="ap") selectTab(find("#tab-wifi"));
    }
    const sample = state.sample;
    const high = sample && sample.co2>=state.threshold;
    root.dataset.wifi=state.mode==="ap"?"ap":"home";
    find("#co2-value").textContent=sample?.co2 ?? "—";
    find("#co2-value").classList.toggle("alert-reading",Boolean(high));
    find("#co2-note").textContent=!sample?"":high?"Проветрить":"Ниже порога";
    find("#co2-note").classList.toggle("meter-alert",Boolean(high));
    find("#temperature-value").textContent=sample?fmt(sample.temperature):"—";
    find("#humidity-value").textContent=sample?fmt(sample.humidity):"—";
    find("#sample-status").textContent=sample?"Последний замер · "+state.age+" с назад":"Нет свежих показаний";
    find("#history-storage").textContent=state.persistent
      ?"Минутные средние и диапазоны · время работы устройства"
      :"История в памяти до перезапуска";

    const ap=state.mode==="ap", station=state.mode==="station";
    find("#network-indicator").textContent=station?"В сети":ap?"Точка доступа":"Подключение";
    find("#wifi-title").textContent=station?"Подключён к роутеру":ap?"Точка доступа активна":"Подключение к роутеру";
    find("#wifi-name").textContent=state.ssid||"—";
    find("#wifi-address").textContent=state.mode==="waiting"?"—":state.ip;
    const addressLink=find("#wifi-link");
    if (station && /^\d{1,3}(\.\d{1,3}){3}$/.test(state.ip)) {
      addressLink.href="http://"+state.ip+"/";
      addressLink.target="_blank";
      addressLink.rel="noopener";
    } else addressLink.removeAttribute("href");
    find("#wifi-host-label").hidden=find("#wifi-host").hidden=!(station&&state.mdns);
    find("#wifi-help").textContent=ap
      ?"AIR41-SETUP открыта. Подключись через QR на дисплее или в настройках Wi-Fi."
      :state.networkSaved?"Сеть сохранена в памяти ESP32.":"";
    const result=find("#wifi-result");
    if (state.connecting) {
      if (state.pending || awaitingNetwork) result.textContent="Настройки записаны. Проверяю подключение к роутеру…";
    } else if (state.message) {
      awaitingNetwork=false;
      result.textContent=state.message+(state.pending&&!station?" Настройки сохранены для повторной проверки.":"");
    } else if (station && (awaitingNetwork || previousMode==="ap")) {
      awaitingNetwork=false;
      result.textContent="Подключено. Вернись в домашнюю сеть и открой "+state.ip+".";
    }
    previousMode=state.mode;
    refreshPreview();
  }

  async function submit(event, route, output, after) {
    event.preventDefault();
    if (!state?.token) {
      output.textContent="Нет связи с устройством.";
      return;
    }
    const form=event.currentTarget;
    const button=form.querySelector("button[type=submit]");
    button.disabled=true;
    const body=new URLSearchParams(new FormData(form));
    body.set("token",state.token);
    try {
      await api(route,{method:"POST",body});
      after();
      await updateState();
      drawHistory();
    } catch(error) { output.textContent=error.message; }
    finally { button.disabled=false; }
  }
  screenForm.addEventListener("submit",event=>submit(event,"/api/screen",find("#screen-result"),()=>{
    find("#screen-result").textContent="Сохранено. Экран обновится автоматически.";
  }));
  wifiForm.addEventListener("submit",event=>submit(event,"/api/network",find("#wifi-result"),()=>{
    awaitingNetwork=true;
    wifiForm.elements.password.value="";
    find("#wifi-result").textContent="Настройки записаны. Проверяю подключение к роутеру…";
  }));

  updateState();
  loadHistory();
  setInterval(updateState,5000);
  setInterval(()=>{
    if (!find("#panel-main").hidden) loadHistory();
    if (!find("#panel-screen").hidden) loadPaper();
  },30000);
})();
</script>
</body></html>
)AIR41HTML";
