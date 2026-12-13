// vazamento-zero — painel web + simulador sem hardware.
//
// O mesmo motor do firmware (simulator/src) roda aqui: escolha o
// cenário, avance o tempo e veja o detector decidir e a válvula cortar.
// Frame-buster (A7/A39): o GitHub Pages não permite header
// Content-Security-Policy com frame-ancestors; sem essa diretiva na
// meta (ela geraria mensagem no console) e com esta trava, o site
// nunca roda dentro de um iframe de terceiros.
if (window.top !== null && window.top !== window.self) {
  window.top.location.href = window.self.location.href;
}

import {
  CasaEngine,
  EXAMPLE_TARIFF_BRL_M3,
  SCENARIOS,
  formatBRL,
  formatLiters,
  leakAction,
  leakLabel,
  scenarioByKey,
  valveLabel,
  wasteCostBRL,
  wasteLiters,
  type ScenarioKey,
} from "../../simulator/src/index.js";

// ---------------------------------------------------------------------------
// Estado
// ---------------------------------------------------------------------------

let engine = new CasaEngine();
let scenarioKey: ScenarioKey = "descarga";
let tariff = EXAMPLE_TARIFF_BRL_M3;
let playing = false;
let playTimer: number | null = null;
let lastFlow = 0;
let notice = "";
// Vazão manual do slider: vive fora do DOM para o render (a cada
// 250 ms no play) não zerar o slider nem roubar o foco (auditoria
// 13/12 — acessibilidade).
let manualFlow = 0;

function resetEngine(): void {
  engine = new CasaEngine();
  const scenario = scenarioByKey(scenarioKey);
  engine.detector.setAbsenceMode(scenario.absenceMode);
  lastFlow = 0;
  notice = "";
  manualFlow = 0;
}
resetEngine();

// ---------------------------------------------------------------------------
// Utilidades de DOM (só textContent — nunca innerHTML com dado variável)
// ---------------------------------------------------------------------------

function el<K extends keyof HTMLElementTagNameMap>(
  tag: K,
  text?: string,
  className?: string,
): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  if (className) node.className = className;
  return node;
}

function formatTime(minuteOfDay: number): string {
  const hh = String(Math.floor(minuteOfDay / 60)).padStart(2, "0");
  const mm = String(minuteOfDay % 60).padStart(2, "0");
  return `${hh}:${mm}`;
}

// ---------------------------------------------------------------------------
// Simulação
// ---------------------------------------------------------------------------

function advance(minutes: number): void {
  const scenario = scenarioByKey(scenarioKey);
  for (let i = 0; i < minutes; i++) {
    lastFlow = engine.stepMinute(scenario.flowAt(engine.minuteOfDay));
  }
  render();
}

function setPlaying(on: boolean): void {
  playing = on;
  if (playTimer !== null) {
    window.clearInterval(playTimer);
    playTimer = null;
  }
  if (on) {
    playTimer = window.setInterval(() => advance(1), 250);
  }
  render();
}

// ---------------------------------------------------------------------------
// Renderização
// ---------------------------------------------------------------------------

const app = document.getElementById("app");

function kpi(label: string, value: string, hint: string): HTMLElement {
  const box = el("div", undefined, "kpi");
  box.append(el("div", label, "label"), el("div", value, "value"), el("div", hint, "hint"));
  return box;
}

function chartSvg(): SVGSVGElement {
  const hourly = engine.history.hourlyLiters();
  const max = Math.max(10, ...hourly);
  const width = 720;
  const height = 180;
  const barW = width / 24;
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", `0 0 ${width} ${height + 22}`);
  svg.setAttribute("class", "chart");
  svg.setAttribute("role", "img");
  svg.setAttribute("aria-label", "Consumo por hora do dia, em litros");
  hourly.forEach((liters, hour) => {
    const h = Math.max(liters > 0 ? 2 : 0, (liters / max) * height);
    const rect = document.createElementNS("http://www.w3.org/2000/svg", "rect");
    rect.setAttribute("x", String(hour * barW + 2));
    rect.setAttribute("y", String(height - h));
    rect.setAttribute("width", String(barW - 4));
    rect.setAttribute("height", String(h));
    rect.setAttribute("rx", "3");
    const night = hour >= 2 && hour < 5;
    rect.setAttribute("fill", night && liters > 1 ? "#dc2626" : hour % 2 === 0 ? "#1e40d8" : "#22d3ee");
    const title = document.createElementNS("http://www.w3.org/2000/svg", "title");
    title.textContent = `${String(hour).padStart(2, "0")}:00 — ${Math.round(liters)} L`;
    rect.append(title);
    svg.append(rect);
    if (hour % 3 === 0) {
      const text = document.createElementNS("http://www.w3.org/2000/svg", "text");
      text.setAttribute("x", String(hour * barW + barW / 2));
      text.setAttribute("y", String(height + 16));
      text.setAttribute("text-anchor", "middle");
      text.setAttribute("font-size", "11");
      text.setAttribute("fill", "#64748b");
      text.textContent = `${String(hour).padStart(2, "0")}h`;
      svg.append(text);
    }
  });
  return svg;
}

function render(): void {
  if (app === null) return;
  // Com o slider ou a tarifa em uso, o render espera: recriar o DOM
  // no meio do arraste/digitação perde foco e estado. O blur/change
  // desses campos chama render() de novo.
  const active = document.activeElement;
  const activeKey =
    active instanceof HTMLElement ? active.dataset.focusKey : undefined;
  if (activeKey === "slider" || activeKey === "tarifa") return;
  app.replaceChildren();
  const scenario = scenarioByKey(scenarioKey);
  const leak = engine.detector.current;
  const valve = engine.valve.current;

  // --- hero ---
  const hero = el("header", undefined, "hero");
  const heroWrap = el("div", undefined, "wrap");
  heroWrap.append(
    el("h1", "Vazamento Zero"),
    el(
      "p",
      "A água corta sozinha antes de alagar: sensor de fluxo no registro geral, detector que entende o comportamento do consumo e válvula normalmente fechada que fecha no vazamento — mesmo sem internet.",
      "tagline",
    ),
  );
  const badges = el("div", undefined, "badges");
  for (const b of ["ESP32 + YF-S201", "Válvula fail-safe", "Corte local, sem nuvem", "Simulador sem hardware"]) {
    badges.append(el("span", b, "badge"));
  }
  heroWrap.append(badges);
  hero.append(heroWrap);
  app.append(hero);

  const wrap = el("main", undefined, "wrap");

  // --- alerta ---
  const alertClass =
    valve === "FECHADA_CORTE" || leak === "ROMPIMENTO"
      ? "danger"
      : leak !== "SEM_VAZAMENTO"
        ? "warn"
        : "ok";
  const alert = el("div", undefined, `alert-box ${alertClass}`);
  alert.setAttribute("role", "status");
  alert.append(
    el("strong", `${leakLabel(leak)} · Válvula: ${valveLabel(valve)}`),
    el("div", notice !== "" ? notice : leakAction(leak)),
  );
  wrap.append(alert);

  // --- KPIs ---
  const kpis = el("section", undefined, "kpis");
  const today = engine.history.dayLiters(engine.dateKey);
  kpis.append(
    kpi("Relógio da simulação", `Dia ${engine.day} · ${formatTime(engine.minuteOfDay)}`, scenario.label),
    kpi("Vazão agora", `${lastFlow.toFixed(2)} L/min`, engine.valve.isOpen ? "válvula aberta" : "água cortada"),
    kpi("Consumo de hoje", formatLiters(today), `total ${formatLiters(engine.history.totalLiters)}`),
    kpi("Custo estimado", formatBRL(engine.history.costBRL(tariff)), `tarifa de exemplo ${formatBRL(tariff)}/m³`),
    kpi(
      "Madrugada (02–05h)",
      formatLiters(engine.history.nightLitersTotal),
      "onde o microvazamento aparece",
    ),
  );
  wrap.append(kpis);

  const grid = el("div", undefined, "grid");

  // --- cenário + tempo ---
  const simCard = el("section", undefined, "card");
  simCard.append(el("h2", "Simulador — escolha o cenário"));
  const scenarioRow = el("div", undefined, "btn-row");
  for (const s of SCENARIOS) {
    const btn = el("button", s.label, s.key === scenarioKey ? "active" : "secondary");
    btn.type = "button";
    btn.dataset.focusKey = `cenario-${s.key}`;
    btn.addEventListener("click", () => {
      scenarioKey = s.key;
      setPlayingSilent();
      resetEngine();
      render();
    });
    scenarioRow.append(btn);
  }
  simCard.append(scenarioRow, el("p", scenario.description, "scenario-desc"));
  const timeRow = el("div", undefined, "btn-row");
  const playBtn = el("button", playing ? "Pausar" : "▶ Rodar (1 min a cada 0,25 s)");
  playBtn.type = "button";
  playBtn.dataset.focusKey = "play";
  playBtn.addEventListener("click", () => setPlaying(!playing));
  timeRow.append(playBtn);
  for (const [label, minutes] of [
    ["+10 min", 10],
    ["+1 h", 60],
    ["+6 h", 360],
    ["+24 h", 1440],
  ] as Array<[string, number]>) {
    const btn = el("button", label, "secondary");
    btn.type = "button";
    btn.dataset.focusKey = `avancar-${label}`;
    btn.addEventListener("click", () => advance(minutes));
    timeRow.append(btn);
  }
  const resetBtn = el("button", "Reiniciar", "secondary");
  resetBtn.type = "button";
  resetBtn.dataset.focusKey = "reiniciar";
  resetBtn.addEventListener("click", () => {
    setPlayingSilent();
    resetEngine();
    render();
  });
  timeRow.append(resetBtn);
  simCard.append(timeRow);

  const flowLabel = el(
    "label",
    manualFlow > 0
      ? `Vazão manual (sobrepõe o cenário): ${manualFlow.toFixed(1)} L/min`
      : "Vazão manual desligada (vale o cenário)",
    "field",
  );
  const slider = document.createElement("input");
  slider.type = "range";
  slider.min = "0";
  slider.max = "20";
  slider.step = "0.1";
  slider.value = String(manualFlow);
  slider.dataset.focusKey = "slider";
  slider.setAttribute("aria-label", "Vazão manual em litros por minuto");
  slider.addEventListener("input", () => {
    const v = Number(slider.value);
    manualFlow = Number.isFinite(v) && v > 0 ? v : 0;
    flowLabel.firstChild?.replaceWith(
      document.createTextNode(
        manualFlow > 0
          ? `Vazão manual (sobrepõe o cenário): ${manualFlow.toFixed(1)} L/min`
          : "Vazão manual desligada (vale o cenário)",
      ),
    );
    engine.setManualFlow(manualFlow > 0 ? manualFlow : null);
  });
  slider.addEventListener("blur", () => render());
  flowLabel.append(slider);
  simCard.append(
    flowLabel,
    el(
      "p",
      "Experimente: arraste para 1,8 L/min e avance 1 h (corta), ou 0,12 L/min de madrugada (alerta sem corte).",
      "muted",
    ),
  );
  grid.append(simCard);

  // --- válvula ---
  const valveCard = el("section", undefined, "card");
  valveCard.append(el("h2", "Válvula solenoide (normalmente fechada)"));
  const statusClass = engine.valve.isOpen ? "status-ok" : "status-danger";
  valveCard.append(
    el("div", valveLabel(valve), `status-big ${statusClass}`),
    el(
      "p",
      engine.valve.energized
        ? "Energizada = aberta. Se faltar energia, a mola fecha: o erro seguro é ficar sem água, nunca alagar."
        : "Desenergizada = fechada por mola (fail-safe). Reabrir exige confirmação de que a casa foi conferida.",
      "muted",
    ),
  );
  const bypassLeft = engine.bypassRemainingMin();
  if (bypassLeft > 0) {
    valveCard.append(el("p", `Bypass ativo: corte suspenso por mais ${bypassLeft} min.`, "muted"));
  }
  const valveRow = el("div", undefined, "btn-row");
  const closeBtn = el("button", "Fechar agora (manual)", "danger");
  closeBtn.type = "button";
  closeBtn.dataset.focusKey = "fechar";
  closeBtn.addEventListener("click", () => {
    engine.manualClose();
    notice = "Válvula fechada manualmente. Reabra só depois de conferir a casa.";
    render();
  });
  const reopenBtn = el("button", "Conferi a casa — reabrir");
  reopenBtn.type = "button";
  reopenBtn.dataset.focusKey = "reabrir";
  reopenBtn.addEventListener("click", () => {
    const r = engine.reopen(true);
    notice = r.ok
      ? "Válvula reaberta com confirmação manual."
      : `Não reabriu: ${r.error ?? "estado inválido"}`;
    render();
  });
  const bypassBtn = el("button", "Bypass 60 min (irrigação)", "secondary");
  bypassBtn.type = "button";
  bypassBtn.dataset.focusKey = "bypass";
  bypassBtn.addEventListener("click", () => {
    const r = engine.startBypass(60);
    notice = r.ok
      ? "Bypass de 60 min: uso longo consciente sem corte. Expira sozinho."
      : `Bypass recusado: ${r.error ?? "estado inválido"}`;
    render();
  });
  const absenceBtn = el(
    "button",
    engine.detector.absenceMode ? "Modo ausência: LIGADO" : "Modo ausência: desligado",
    engine.detector.absenceMode ? "active" : "secondary",
  );
  absenceBtn.type = "button";
  absenceBtn.dataset.focusKey = "ausencia";
  absenceBtn.addEventListener("click", () => {
    engine.detector.setAbsenceMode(!engine.detector.absenceMode);
    notice = engine.detector.absenceMode
      ? "Modo ausência ligado: qualquer fluxo por 5 min corta a água."
      : "Modo ausência desligado.";
    render();
  });
  valveRow.append(closeBtn, reopenBtn, bypassBtn, absenceBtn);
  valveCard.append(valveRow);

  const tariffLabel = el("label", "Tarifa da sua cidade (R$/m³, exemplo): ", "field");
  const tariffInput = document.createElement("input");
  tariffInput.type = "number";
  tariffInput.min = "0";
  tariffInput.step = "0.5";
  tariffInput.value = String(tariff);
  tariffInput.dataset.focusKey = "tarifa";
  tariffInput.setAttribute("aria-label", "Tarifa em reais por metro cúbico");
  tariffInput.addEventListener("change", () => {
    const v = Number(tariffInput.value);
    tariff = Number.isFinite(v) && v >= 0 ? v : EXAMPLE_TARIFF_BRL_M3;
    tariffInput.blur();
    render();
  });
  tariffInput.addEventListener("blur", () => render());
  tariffLabel.append(tariffInput);
  valveCard.append(tariffLabel);
  grid.append(valveCard);

  // --- histórico ---
  const histCard = el("section", undefined, "card");
  histCard.append(
    el("h2", "Histórico de consumo por hora"),
    chartSvg(),
    el(
      "p",
      "Barras vermelhas de madrugada (02–05h) com consumo são o sinal clássico de microvazamento: ninguém usa água dormindo.",
      "muted",
    ),
  );
  grid.append(histCard);

  // --- eventos ---
  const logCard = el("section", undefined, "card");
  logCard.append(el("h2", "Eventos"));
  const list = el("ul", undefined, "log");
  const events = [...engine.events].reverse().slice(0, 40);
  if (events.length === 0) {
    list.append(el("li", "Nenhum evento ainda — avance o tempo."));
  }
  for (const ev of events) {
    const li = el("li", undefined, ev.kind);
    li.append(
      el("span", `dia ${ev.day} ${formatTime(ev.minuteOfDay)}`, "when"),
      document.createTextNode(ev.text),
    );
    list.append(li);
  }
  logCard.append(list);
  grid.append(logCard);

  // --- quanto custa não perceber ---
  const wasteCard = el("section", undefined, "card");
  wasteCard.append(el("h2", "Quanto custa não perceber (30 dias)"));
  const table = el("table");
  const head = el("tr");
  for (const h of ["Vazamento", "Desperdício/mês", "Custo/mês*"]) head.append(el("th", h));
  table.append(head);
  for (const [label, flow] of [
    ["Gotejamento 0,12 L/min", 0.12],
    ["Descarga vazando 1,8 L/min", 1.8],
    ["Torneira aberta 6 L/min", 6],
  ] as Array<[string, number]>) {
    const row = el("tr");
    row.append(
      el("td", label),
      el("td", formatLiters(wasteLiters(flow, 30))),
      el("td", formatBRL(wasteCostBRL(flow, 30, tariff))),
    );
    table.append(row);
  }
  wasteCard.append(
    table,
    el(
      "p",
      "* Com a tarifa de exemplo acima — ajuste para a sua concessionária. Fora o dano: piso, móvel e vizinho de baixo não entram nessa conta.",
      "muted",
    ),
  );
  grid.append(wasteCard);

  // --- como funciona / limites ---
  const howCard = el("section", undefined, "card");
  howCard.append(el("h2", "Como funciona (e os limites honestos)"));
  const rules = el("ul");
  for (const text of [
    "Rompimento (≥ 12 L/min por 3 min), fluxo contínuo (≥ 0,5 L/min por 30 min) e fluxo com a casa vazia cortam a água automaticamente.",
    "Microvazamento noturno e gotejamento alertam sem cortar — não deixar a casa sem água por um gotejo.",
    "Uso legítimo longo (irrigação, encher caixa) usa bypass temporário que expira sozinho.",
    "Não substitui encanador, registro manual nem seguro residencial. Sensor mede depois do registro: vazamento antes dele não é visto.",
    "Materiais estimados em ~R$ 84 (pesquisa de 11/12/2026, estimativa — não é preço garantido). Lista e fiação no README do repositório.",
  ]) {
    rules.append(el("li", text));
  }
  howCard.append(rules);
  const repoLink = el("a", "Código, firmware, materiais e montagem no GitHub");
  repoLink.href = "https://github.com/ManoelVictorD/vazamento-zero";
  repoLink.rel = "noopener noreferrer";
  howCard.append(repoLink);
  grid.append(howCard);

  wrap.append(grid);
  wrap.append(
    el(
      "footer",
      "Vazamento Zero — projeto aberto (MIT). A detecção e o corte rodam no ESP32, na sua rede local: nenhum dado sai da casa sem você configurar MQTT/webhook locais.",
    ),
  );
  app.append(wrap);
  // Devolve o foco a quem estava com ele antes do render (botões):
  // o play recria o DOM a cada 250 ms e o foco não pode sumir.
  if (activeKey !== undefined) {
    const target = app.querySelector<HTMLElement>(`[data-focus-key="${activeKey}"]`);
    target?.focus({ preventScroll: true });
  }
}

function setPlayingSilent(): void {
  playing = false;
  if (playTimer !== null) {
    window.clearInterval(playTimer);
    playTimer = null;
  }
}

render();
