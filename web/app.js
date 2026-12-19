(() => {
  const ALGO_NAMES = {
    human: "Human",
    mcts: "Plain MCTS",
    mcts_uct: "MCTS + UCT",
    mcts_rave: "MCTS + RAVE",
    alpha_beta: "Alpha-Beta",
  };

  const state = {
    boardSize: 5,
    board: [],
    legalMoves: new Set(),
    history: [],
    passMove: 25,
    currentPlayer: 1,
    isTerminal: false,
    winner: 0,
    lastMove: -1,
    hoverCell: -1,
    busy: false,
    autoPlay: false,
    simRunning: false,
    autoTimer: null,
    logs: [],
  };

  const canvas = document.getElementById("goBoard");
  const ctx = canvas.getContext("2d");

  const el = {
    turnBadge: document.getElementById("turnBadge"),
    blackCard: document.getElementById("blackCard"),
    whiteCard: document.getElementById("whiteCard"),
    blackAlgoLabel: document.getElementById("blackAlgoLabel"),
    whiteAlgoLabel: document.getElementById("whiteAlgoLabel"),
    moveCounter: document.getElementById("moveCounter"),
    gameStatus: document.getElementById("gameStatus"),
    telValue: document.getElementById("telValue"),
    telTime: document.getElementById("telTime"),
    telIters: document.getElementById("telIters"),
    blackPlayer: document.getElementById("blackPlayer"),
    whitePlayer: document.getElementById("whitePlayer"),
    aiDelay: document.getElementById("aiDelay"),
    delayVal: document.getElementById("delayVal"),
    boardSize: document.getElementById("boardSize"),
    boardSizeVal: document.getElementById("boardSizeVal"),
    sizePills: document.getElementById("sizePills"),
    maxDepth: document.getElementById("maxDepth"),
    depthVal: document.getElementById("depthVal"),
    evalMode: document.getElementById("evalMode"),
    iterations: document.getElementById("iterations"),
    iterVal: document.getElementById("iterVal"),
    rolloutLimit: document.getElementById("rolloutLimit"),
    rolloutVal: document.getElementById("rolloutVal"),
    uctC: document.getElementById("uctC"),
    raveK: document.getElementById("raveK"),
    komi: document.getElementById("komi"),
    maxMoves: document.getElementById("maxMoves"),
    randomSeed: document.getElementById("randomSeed"),
    btnPass: document.getElementById("btnPass"),
    btnUndo: document.getElementById("btnUndo"),
    btnReset: document.getElementById("btnReset"),
    btnStepAI: document.getElementById("btnStepAI"),
    btnAutoPlay: document.getElementById("btnAutoPlay"),
    evalBlackBar: document.getElementById("evalBlackBar"),
    simAlgoA: document.getElementById("simAlgoA"),
    simAlgoB: document.getElementById("simAlgoB"),
    simGames: document.getElementById("simGames"),
    simSwap: document.getElementById("simSwap"),
    simWatch: document.getElementById("simWatch"),
    btnRunSim: document.getElementById("btnRunSim"),
    simResults: document.getElementById("simResults"),
    simBarA: document.getElementById("simBarA"),
    simBarD: document.getElementById("simBarD"),
    simBarB: document.getElementById("simBarB"),
    simStats: document.getElementById("simStats"),
    moveLog: document.getElementById("moveLog"),
  };

  function getConfigPayload(algo, extra = {}) {
    return {
      board_size: parseInt(el.boardSize.value, 10),
      komi: parseFloat(el.komi.value),
      max_moves: parseInt(el.maxMoves.value, 10),
      allow_suicide: false,
      algo,
      iterations: parseInt(el.iterations.value, 10),
      rollout_limit: parseInt(el.rolloutLimit.value, 10),
      exploration_constant: parseFloat(el.uctC.value),
      random_seed: parseInt(el.randomSeed.value, 10) + state.history.length,
      equivalence_parameter: parseFloat(el.raveK.value),
      max_depth: parseInt(el.maxDepth.value, 10),
      evaluation_mode: el.evalMode.value,
      history: state.history,
      ...extra,
    };
  }

  function formatCoord(move, n) {
    if (move === n * n || move < 0) return "PASS";
    const row = Math.floor(move / n);
    const col = move % n;
    const letters = "ABCDEFGHJKLMNPQRSTUVWXYZ";
    return `${letters[col]}${n - row}`;
  }

  function getActiveAlgo() {
    return state.currentPlayer === 1 ? el.blackPlayer.value : el.whitePlayer.value;
  }

  async function apiPost(url, body) {
    const res = await fetch(url, {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(body),
    });
    return res.json();
  }

  function applyEngineResponse(data, playedBy = null) {
    state.boardSize = data.board_size;
    state.board = data.board;
    state.legalMoves = new Set(data.legal_moves);
    state.currentPlayer = data.current_player;
    state.isTerminal = data.is_terminal;
    state.winner = data.winner;
    state.passMove = data.pass_move;

    if (playedBy !== null && data.move >= 0) {
      const coord = formatCoord(data.move, state.boardSize);
      const mover = playedBy.player === 1 ? "B" : "W";
      state.logs.unshift({
        moveNum: state.history.length,
        text: `#${state.history.length} ${mover} → ${coord} (${ALGO_NAMES[playedBy.algo]})`,
        meta:
          playedBy.algo === "human"
            ? "human"
            : `val=${data.value_estimate.toFixed(3)} · ${data.time_ms.toFixed(1)}ms`,
      });
      if (playedBy.algo !== "human") {
        el.telValue.textContent = data.value_estimate.toFixed(3);
        el.telTime.textContent = `${data.time_ms.toFixed(1)} ms`;
        el.telIters.textContent = data.iterations || "—";
        const blackProb =
          playedBy.player === 1 ? data.value_estimate : 1.0 - data.value_estimate;
        const pct = Math.max(2, Math.min(98, blackProb * 100));
        el.evalBlackBar.style.width = `${pct.toFixed(1)}%`;
      }
    }

    updateUI();
    drawBoard();
  }

  async function refreshBoard() {
    state.busy = true;
    const data = await apiPost("/api/web", getConfigPayload("info"));
    state.busy = false;
    if (data.ok) {
      applyEngineResponse(data);
    } else {
      el.gameStatus.textContent = data.error || "Engine error";
    }
  }

  async function playHumanMove(move) {
    if (state.busy || state.isTerminal) return;
    if (getActiveAlgo() !== "human") return;
    if (!state.legalMoves.has(move)) return;

    const moverPlayer = state.currentPlayer;
    state.busy = true;
    const data = await apiPost("/api/web", getConfigPayload("human", { candidate_move: move }));
    state.busy = false;

    if (data.ok) {
      state.history.push(move);
      state.lastMove = move;
      applyEngineResponse(data, { player: moverPlayer, algo: "human" });
      scheduleAIIfNeeded();
    }
  }

  async function stepAI() {
    if (state.busy || state.isTerminal) return;
    const algo = getActiveAlgo();
    if (algo === "human") return;

    const moverPlayer = state.currentPlayer;
    state.busy = true;
    el.gameStatus.textContent = `Thinking (${ALGO_NAMES[algo]})...`;
    const data = await apiPost("/api/web", getConfigPayload(algo));
    state.busy = false;

    if (data.ok) {
      state.history.push(data.move);
      state.lastMove = data.move;
      applyEngineResponse(data, { player: moverPlayer, algo });
      scheduleAIIfNeeded();
    } else {
      stopAutoPlay();
      el.gameStatus.textContent = data.error || "Error";
    }
  }

  function scheduleAIIfNeeded() {
    if (state.isTerminal) {
      stopAutoPlay();
      return;
    }
    const algo = getActiveAlgo();
    if (algo === "human") return;

    const bothAI = el.blackPlayer.value !== "human" && el.whitePlayer.value !== "human";
    if (!bothAI || state.autoPlay) {
      const delay = bothAI ? parseInt(el.aiDelay.value, 10) : 120;
      clearTimeout(state.autoTimer);
      state.autoTimer = setTimeout(stepAI, delay);
    }
  }

  function stopAutoPlay() {
    state.autoPlay = false;
    state.simRunning = false;
    clearTimeout(state.autoTimer);
    el.btnAutoPlay.classList.remove("running");
    el.btnAutoPlay.textContent = "Auto-Play";
    el.btnRunSim.textContent = "Run";
    el.btnRunSim.disabled = false;
  }

  async function resetGame() {
    stopAutoPlay();
    state.history = [];
    state.lastMove = -1;
    state.logs = [];
    el.telValue.textContent = "—";
    el.telTime.textContent = "—";
    el.telIters.textContent = "—";
    el.evalBlackBar.style.width = "50%";
    await refreshBoard();
    scheduleAIIfNeeded();
  }

  function updateUI() {
    el.blackAlgoLabel.textContent = ALGO_NAMES[el.blackPlayer.value];
    el.whiteAlgoLabel.textContent = ALGO_NAMES[el.whitePlayer.value];

    el.blackCard.classList.toggle("active", !state.isTerminal && state.currentPlayer === 1);
    el.whiteCard.classList.toggle("active", !state.isTerminal && state.currentPlayer === -1);

    el.moveCounter.textContent = `Move ${state.history.length}`;

    if (state.isTerminal) {
      const wText =
        state.winner === 1 ? "Black Wins!" : state.winner === -1 ? "White Wins!" : "Draw!";
      el.turnBadge.textContent = wText;
      el.gameStatus.textContent = "Game Over";
    } else {
      const turnText = state.currentPlayer === 1 ? "Black to play" : "White to play";
      el.turnBadge.textContent = turnText;
      el.gameStatus.textContent = getActiveAlgo() === "human" ? "Your turn" : "AI ready";
    }

    el.btnPass.disabled = state.isTerminal || getActiveAlgo() !== "human";
    el.btnUndo.disabled = state.history.length === 0 || state.busy;
    el.btnStepAI.disabled = state.isTerminal || getActiveAlgo() === "human" || state.busy;

    el.moveLog.innerHTML = state.logs
      .slice(0, 60)
      .map(
        (item) =>
          `<div class="log-entry"><span>${item.text}</span><span>${item.meta}</span></div>`
      )
      .join("");
  }

  function getStarPoints(n) {
    if (n === 5) return [[2, 2]];
    if (n === 7) return [[2, 2], [2, 4], [4, 2], [4, 4], [3, 3]];
    if (n === 9) return [[2, 2], [2, 6], [6, 2], [6, 6], [4, 4]];
    if (n === 11) return [[3, 3], [3, 7], [7, 3], [7, 7], [5, 5]];
    if (n === 13) return [[3, 3], [3, 9], [9, 3], [9, 9], [6, 6]];
    return [];
  }

  let woodPatternCanvas = null;

  function getWoodCanvas(size) {
    if (woodPatternCanvas && woodPatternCanvas.width === size) return woodPatternCanvas;
    const off = document.createElement("canvas");
    off.width = size;
    off.height = size;
    const octx = off.getContext("2d");

    // Warm natural kaya / oak wood base
    const base = octx.createLinearGradient(0, 0, size, size);
    base.addColorStop(0, "#be935e");
    base.addColorStop(0.5, "#b38752");
    base.addColorStop(1, "#a67b48");
    octx.fillStyle = base;
    octx.fillRect(0, 0, size, size);

    // Organic vertical wood-grain fibers (deterministic PRNG)
    let seed = 1337;
    const rand = () => {
      seed = (seed * 16807) % 2147483647;
      return (seed - 1) / 2147483646;
    };

    for (let x = 0; x < size; x += 2) {
      const dark = rand() > 0.45;
      const alpha = 0.015 + rand() * 0.045;
      octx.strokeStyle = dark
        ? `rgba(72, 42, 14, ${alpha})`
        : `rgba(242, 210, 162, ${alpha * 0.85})`;
      octx.lineWidth = 0.8 + rand() * 1.6;
      octx.beginPath();
      let curX = x;
      octx.moveTo(curX, 0);
      const freq = 0.012 + rand() * 0.015;
      const phase = rand() * Math.PI * 2;
      const amp = 0.8 + rand() * 2.2;
      for (let y = 16; y <= size; y += 16) {
        curX = x + Math.sin(y * freq + phase) * amp;
        octx.lineTo(curX, y);
      }
      octx.stroke();
    }

    // Subtle board edge vignette
    const vig = octx.createRadialGradient(
      size * 0.5,
      size * 0.5,
      size * 0.3,
      size * 0.5,
      size * 0.5,
      size * 0.72
    );
    vig.addColorStop(0, "rgba(0,0,0,0)");
    vig.addColorStop(1, "rgba(35, 18, 4, 0.16)");
    octx.fillStyle = vig;
    octx.fillRect(0, 0, size, size);

    woodPatternCanvas = off;
    return off;
  }

  function getBoardMetrics(n, size) {
    const step = n > 1 ? size / (n + 0.35) : size * 0.5;
    const pad = (size - step * (n - 1)) * 0.5;
    const radius = step * 0.475;
    return { step, pad, radius };
  }

  function drawBoard() {
    const dpr = window.devicePixelRatio || 1;
    const displaySize = 560;
    if (canvas.width !== displaySize * dpr) {
      canvas.width = displaySize * dpr;
      canvas.height = displaySize * dpr;
    }
    ctx.save();
    ctx.scale(dpr, dpr);

    const n = state.boardSize;
    const size = displaySize;
    const { step, pad, radius } = getBoardMetrics(n, size);

    // Draw cached organic wood grain board
    ctx.drawImage(getWoodCanvas(size), 0, 0, size, size);

    // Crisp ink grid lines
    ctx.strokeStyle = "rgba(24, 16, 8, 0.85)";
    for (let i = 0; i < n; i++) {
      const pos = Math.round(pad + i * step) + 0.5;
      const isEdge = i === 0 || i === n - 1;
      ctx.lineWidth = isEdge ? 1.4 : 1.0;

      ctx.beginPath();
      ctx.moveTo(pad, pos);
      ctx.lineTo(size - pad, pos);
      ctx.stroke();

      ctx.beginPath();
      ctx.moveTo(pos, pad);
      ctx.lineTo(pos, size - pad);
      ctx.stroke();
    }

    // Hoshi star points
    ctx.fillStyle = "rgba(24, 16, 8, 0.9)";
    for (const [r, c] of getStarPoints(n)) {
      ctx.beginPath();
      ctx.arc(pad + c * step, pad + r * step, Math.max(2.6, step * 0.08), 0, Math.PI * 2);
      ctx.fill();
    }

    // Tactile satin-matte Go stones with realistic contact shadows
    for (let idx = 0; idx < n * n; idx++) {
      const val = state.board[idx];
      if (!val) continue;
      const r = Math.floor(idx / n);
      const c = idx % n;
      const cx = pad + c * step;
      const cy = pad + r * step;

      ctx.save();
      ctx.shadowColor = "rgba(15, 9, 3, 0.52)";
      ctx.shadowBlur = Math.max(4, radius * 0.32);
      ctx.shadowOffsetX = Math.max(1.5, radius * 0.1);
      ctx.shadowOffsetY = Math.max(2.5, radius * 0.16);

      const sg = ctx.createRadialGradient(
        cx - radius * 0.28,
        cy - radius * 0.28,
        radius * 0.08,
        cx + radius * 0.06,
        cy + radius * 0.06,
        radius * 1.02
      );
      if (val === 1) {
        // Satin-matte slate black stone
        sg.addColorStop(0, "#47494e");
        sg.addColorStop(0.32, "#242529");
        sg.addColorStop(0.75, "#141518");
        sg.addColorStop(1, "#0a0a0c");
      } else {
        // Satin clamshell white stone
        sg.addColorStop(0, "#fcfcfa");
        sg.addColorStop(0.45, "#efeee9");
        sg.addColorStop(0.82, "#d8d6cf");
        sg.addColorStop(1, "#bebcb4");
      }
      ctx.fillStyle = sg;
      ctx.beginPath();
      ctx.arc(cx, cy, radius, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();

      // Last-move number marker (like Sabaki / tournament diagram)
      if (idx === state.lastMove && state.history.length > 0) {
        ctx.fillStyle = val === 1 ? "#f2f1ec" : "#1c1d20";
        ctx.font = `700 ${Math.max(10, Math.round(radius * 0.72))}px -apple-system, BlinkMacSystemFont, sans-serif`;
        ctx.textAlign = "center";
        ctx.textBaseline = "middle";
        ctx.fillText(String(state.history.length), cx, cy + 0.5);
      }
    }

    // Hover preview for human
    if (
      !state.isTerminal &&
      getActiveAlgo() === "human" &&
      state.hoverCell >= 0 &&
      state.legalMoves.has(state.hoverCell)
    ) {
      const r = Math.floor(state.hoverCell / n);
      const c = state.hoverCell % n;
      ctx.save();
      ctx.globalAlpha = 0.42;
      ctx.fillStyle = state.currentPlayer === 1 ? "#141518" : "#f5f4ef";
      ctx.beginPath();
      ctx.arc(pad + c * step, pad + r * step, radius, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    }

    ctx.restore();
  }

  function eventToCell(evt) {
    const rect = canvas.getBoundingClientRect();
    const displaySize = 560;
    const scale = displaySize / rect.width;
    const x = (evt.clientX - rect.left) * scale;
    const y = (evt.clientY - rect.top) * scale;
    const n = state.boardSize;
    const { step, pad } = getBoardMetrics(n, displaySize);
    const col = Math.round((x - pad) / step);
    const row = Math.round((y - pad) / step);
    if (col < 0 || col >= n || row < 0 || row >= n) return -1;
    return row * n + col;
  }

  canvas.addEventListener("mousemove", (e) => {
    const cell = eventToCell(e);
    if (cell !== state.hoverCell) {
      state.hoverCell = cell;
      drawBoard();
    }
  });

  canvas.addEventListener("mouseleave", () => {
    state.hoverCell = -1;
    drawBoard();
  });

  canvas.addEventListener("click", (e) => {
    const cell = eventToCell(e);
    if (cell >= 0) playHumanMove(cell);
  });

  el.btnPass.addEventListener("click", () => playHumanMove(state.passMove));
  el.btnReset.addEventListener("click", resetGame);

  el.btnUndo.addEventListener("click", async () => {
    if (state.history.length === 0 || state.busy) return;
    stopAutoPlay();
    state.history.pop();
    state.logs.shift();
    state.lastMove = state.history.length > 0 ? state.history[state.history.length - 1] : -1;
    await refreshBoard();
  });

  el.btnStepAI.addEventListener("click", stepAI);

  el.btnAutoPlay.addEventListener("click", async () => {
    if (state.autoPlay) {
      stopAutoPlay();
      return;
    }
    if (el.blackPlayer.value === "human" && el.whitePlayer.value === "human") {
      el.blackPlayer.value = "mcts_uct";
      el.whitePlayer.value = "mcts";
    } else if (el.blackPlayer.value === "human") {
      el.blackPlayer.value = el.whitePlayer.value === "mcts_uct" ? "mcts" : "mcts_uct";
    } else if (el.whitePlayer.value === "human") {
      el.whitePlayer.value = el.blackPlayer.value === "mcts_uct" ? "mcts" : "mcts_uct";
    }

    if (state.isTerminal) {
      state.history = [];
      state.lastMove = -1;
      state.logs = [];
      await refreshBoard();
    }

    state.autoPlay = true;
    el.btnAutoPlay.classList.add("running");
    el.btnAutoPlay.textContent = "Pause";
    updateUI();
    stepAI();
  });

  el.aiDelay.addEventListener("input", () => {
    el.delayVal.textContent = el.aiDelay.value;
  });

  el.maxDepth.addEventListener("input", () => {
    el.depthVal.textContent = el.maxDepth.value;
  });

  el.iterations.addEventListener("input", () => {
    el.iterVal.textContent = el.iterations.value;
  });

  el.rolloutLimit.addEventListener("input", () => {
    el.rolloutVal.textContent = el.rolloutLimit.value;
  });

  function setBoardSize(n) {
    el.boardSize.value = n;
    el.boardSizeVal.textContent = `${n}×${n}`;
    for (const pill of el.sizePills.querySelectorAll(".seg-btn")) {
      pill.classList.toggle("active", parseInt(pill.dataset.size, 10) === n);
    }
    resetGame();
  }

  el.boardSize.addEventListener("input", () => {
    setBoardSize(parseInt(el.boardSize.value, 10));
  });

  el.sizePills.addEventListener("click", (e) => {
    const btn = e.target.closest(".seg-btn");
    if (btn) setBoardSize(parseInt(btn.dataset.size, 10));
  });

  el.blackPlayer.addEventListener("change", () => {
    updateUI();
    scheduleAIIfNeeded();
  });

  el.whitePlayer.addEventListener("change", () => {
    updateUI();
    scheduleAIIfNeeded();
  });

  function renderSimStats(algoA, algoB, gamesDone, aWins, bWins, draws, extraLabel) {
    el.simResults.classList.remove("hidden");
    const total = Math.max(1, gamesDone);
    const pctA = ((aWins / total) * 100).toFixed(1);
    const pctD = ((draws / total) * 100).toFixed(1);
    const pctB = ((bWins / total) * 100).toFixed(1);
    el.simBarA.style.width = `${pctA}%`;
    el.simBarD.style.width = `${pctD}%`;
    el.simBarB.style.width = `${pctB}%`;
    el.simStats.innerHTML = `
      <span><strong>${ALGO_NAMES[algoA]}:</strong> ${aWins} (${pctA}%)</span>
      <span><strong>${ALGO_NAMES[algoB]}:</strong> ${bWins} (${pctB}%)</span>
      <span><strong>Draws:</strong> ${draws}</span>
      <span>${extraLabel}</span>
    `;
  }

  el.btnRunSim.addEventListener("click", async () => {
    if (state.simRunning) {
      stopAutoPlay();
      return;
    }

    const algoA = el.simAlgoA.value;
    const algoB = el.simAlgoB.value;
    const numGames = parseInt(el.simGames.value, 10);
    const swapColors = el.simSwap.checked;

    if (!el.simWatch.checked) {
      el.btnRunSim.disabled = true;
      el.btnRunSim.textContent = "Running...";
      const payload = {
        ...getConfigPayload("sim"),
        algo_a: algoA,
        algo_b: algoB,
        num_games: numGames,
        swap_colors: swapColors,
      };
      const data = await apiPost("/api/sim", payload);
      el.btnRunSim.disabled = false;
      el.btnRunSim.textContent = "Run";

      if (data.ok) {
        renderSimStats(
          data.algo_a,
          data.algo_b,
          data.games,
          data.algo_a_wins,
          data.algo_b_wins,
          data.draws,
          `<strong>Avg:</strong> ${data.avg_moves.toFixed(1)} moves · ${data.total_time_ms.toFixed(0)}ms`
        );
      } else {
        el.simResults.classList.remove("hidden");
        el.simStats.textContent = data.error || "Simulation failed";
      }
      return;
    }

    // Live on-board simulation mode
    stopAutoPlay();
    state.simRunning = true;
    el.btnRunSim.textContent = "Stop";

    let aWins = 0;
    let bWins = 0;
    let draws = 0;
    let totalMoves = 0;
    const simStart = performance.now();

    for (let g = 0; g < numGames && state.simRunning; g++) {
      const swapped = swapColors && g % 2 === 1;
      el.blackPlayer.value = swapped ? algoB : algoA;
      el.whitePlayer.value = swapped ? algoA : algoB;

      state.history = [];
      state.lastMove = -1;
      state.logs = [];
      el.evalBlackBar.style.width = "50%";
      await refreshBoard();

      renderSimStats(
        algoA,
        algoB,
        Math.max(1, g),
        aWins,
        bWins,
        draws,
        `<strong>Game:</strong> ${g + 1} / ${numGames}`
      );

      while (!state.isTerminal && state.simRunning) {
        const algo = getActiveAlgo();
        const moverPlayer = state.currentPlayer;
        state.busy = true;
        el.gameStatus.textContent = `Sim ${g + 1}/${numGames} (${ALGO_NAMES[algo]})`;
        const data = await apiPost("/api/web", getConfigPayload(algo));
        state.busy = false;
        if (!state.simRunning) break;
        if (!data.ok) {
          el.gameStatus.textContent = data.error || "Sim error";
          stopAutoPlay();
          return;
        }
        state.history.push(data.move);
        state.lastMove = data.move;
        applyEngineResponse(data, { player: moverPlayer, algo });

        const delay = parseInt(el.aiDelay.value, 10);
        if (delay > 0 && !state.isTerminal) {
          await new Promise((r) => setTimeout(r, delay));
        }
      }

      if (!state.simRunning) break;

      totalMoves += state.history.length;
      if (state.winner === 0) {
        draws++;
      } else if ((state.winner === 1 && !swapped) || (state.winner === -1 && swapped)) {
        aWins++;
      } else {
        bWins++;
      }

      const elapsed = performance.now() - simStart;
      renderSimStats(
        algoA,
        algoB,
        g + 1,
        aWins,
        bWins,
        draws,
        `<strong>Done:</strong> ${g + 1}/${numGames} · ${(totalMoves / (g + 1)).toFixed(1)} avg moves · ${(elapsed / 1000).toFixed(1)}s`
      );
    }

    state.simRunning = false;
    el.btnRunSim.textContent = "Run";
  });

  const tabBar = document.getElementById("tabBar");
  tabBar.addEventListener("click", (e) => {
    const btn = e.target.closest(".tab");
    if (!btn) return;
    const target = btn.dataset.tab;
    for (const b of tabBar.querySelectorAll(".tab")) {
      b.classList.toggle("active", b === btn);
    }
    for (const pane of document.querySelectorAll(".pane")) {
      pane.classList.toggle("active", pane.dataset.pane === target);
    }
  });

  refreshBoard();
})();
