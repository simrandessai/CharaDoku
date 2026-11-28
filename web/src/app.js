import { THEMES, getAllCharacters } from "./themes.js";
import { generatePuzzle, hasConflicts, isBoardComplete } from "./sudoku.js";

const $ = id => document.getElementById(id);
const screens = ["auth-screen", "dashboard-screen", "home-screen", "selection-screen", "game-screen"];
const API = "/api";
let authToken = localStorage.getItem("charadoku_token") || "";
let currentPlayer = null;

// Sends authenticated JSON HTTP requests to the C backend REST API endpoints.
async function apiRequest(path, options = {}) {
  const headers = { "Content-Type": "application/json", ...(options.headers || {}) };
  if (authToken) headers.Authorization = `Bearer ${authToken}`;
  let response;
  try { response = await fetch(`${API}${path}`, { ...options, headers }); }
  catch (_) { throw new Error("Cannot reach the CharaDoku server. Start the C backend and open http://127.0.0.1:8080"); }
  let data = null;
  try { data = await response.json(); }
  catch (_) { throw new Error("The server sent an unexpected reply. Open the game through the C backend (http://127.0.0.1:8080), not another web server."); }
  if (!response.ok || data.success === false) {
    const error = new Error(data.message || "Request failed.");
    error.status = response.status;
    throw error;
  }
  return data;
}

// Displays authentication error or success messages on the login and signup forms.
function setAuthMessage(message, success = false) {
  const el = $("auth-message"); el.textContent = message; el.classList.toggle("success", success);
}

// Switches between the login and signup tabs on the authentication screen.
function showAuthTab(tab) {
  $("login-form").classList.toggle("hidden", tab !== "login");
  $("signup-form").classList.toggle("hidden", tab !== "signup");
  $("show-login").classList.toggle("active", tab === "login");
  $("show-signup").classList.toggle("active", tab === "signup");
  setAuthMessage("");
}

// Formats total elapsed seconds into a readable MM:SS timer string.
function formatTime(total) {
  if (!total || total < 0) return "--:--";
  return `${String(Math.floor(total / 60)).padStart(2, "0")}:${String(total % 60).padStart(2, "0")}`;
}

// Fetches player profile data from /api/me and updates all dashboard statistics.
async function loadDashboard() {
  const data = await apiRequest("/me");
  currentPlayer = data.player;
  const p = currentPlayer;
  $("dashboard-name").textContent = p.username || p.name;
  $("player-avatar").textContent = (p.username || p.name || "P").trim().charAt(0).toUpperCase();
  $("stat-played").textContent = p.games_played;
  $("stat-wins").textContent = p.wins;
  $("stat-best").textContent = p.best_time ? formatTime(p.best_time) : "--:--";
  $("stat-mistakes").textContent = p.total_mistakes;
  $("profile-id").textContent = p.id;
  $("profile-username").textContent = p.username;
  $("profile-email").textContent = p.email;
  $("profile-date").textContent = p.joined;
  $("top-player").textContent = p.username;
  $("top-player").classList.remove("hidden");
  $("top-logout").classList.remove("hidden");
  showScreen("dashboard-screen");
  await loadLeaderboard();
}

// Retrieves top player rankings from /api/leaderboard and renders the leaderboard list.
async function loadLeaderboard() {
  try {
    const data = await apiRequest("/leaderboard");
    $("leaderboard-list").innerHTML = "";
    if (!data.players.length) { $("leaderboard-list").innerHTML = '<p class="muted">No completed games yet. Be the first!</p>'; return; }
    data.players.forEach((p, i) => {
      const row = document.createElement("div"); row.className = "leaderboard-row";
      const rank = document.createElement("strong"); rank.className = "leaderboard-rank"; rank.textContent = `#${i + 1}`;
      const name = document.createElement("strong"); name.textContent = p.username;
      const score = document.createElement("span"); score.className = "leaderboard-score"; score.textContent = `${p.wins} ${p.wins === 1 ? "win" : "wins"} · ${formatTime(p.best_time)}`;
      row.append(rank, name, score); $("leaderboard-list").append(row);
    });
  } catch (_) { $("leaderboard-list").textContent = "Leaderboard is currently unavailable."; }
}

// Clears authentication tokens, resets local state, and returns to the login screen.
async function logout() {
  try { await apiRequest("/logout", { method: "POST", body: "{}" }); } catch (_) { }
  authToken = ""; currentPlayer = null; localStorage.removeItem("charadoku_token");
  clearInterval(timerInterval); gameOver = true;
  $("victory-modal").classList.add("hidden");
  $("gameover-modal").classList.add("hidden");
  $("top-player").classList.add("hidden"); $("top-logout").classList.add("hidden");
  $("login-password").value = "";
  showScreen("auth-screen"); showAuthTab("login"); setAuthMessage("You have been logged out.", true);
}

let activeTheme = Object.keys(THEMES)[0];
let selectedCharacters = [];
let customCharacters = [];
let selectedCell = null;
let puzzle = [];
let solution = [];
let board = [];
let fixed = [];
let notes = {};
let noteMode = false;
let history = [];
let mistakes = 0;
let seconds = 0;
let timerInterval = null;
let gameOver = false;
let hintsUsed = 0;
let resultSent = false;
let toastTimeout = null;
const MAX_MISTAKES = 3;
const MAX_HINTS = 5;

// Refreshes the on-screen hint badge, mistake counter badge, and button states.
function updateGameCounters() {
  const mistakeEl = $("mistake-count");
  if (mistakeEl) {
    mistakeEl.textContent = `Wrong entries: ${mistakes} / ${MAX_MISTAKES}`;
    mistakeEl.classList.toggle("danger", mistakes >= MAX_MISTAKES - 1);
  }
  const hintEl = $("hint-count");
  if (hintEl) {
    hintEl.textContent = `Hints: ${hintsUsed} / ${MAX_HINTS}`;
  }
  const hintBtn = $("hint-button");
  if (hintBtn) {
    const left = Math.max(0, MAX_HINTS - hintsUsed);
    const span = hintBtn.querySelector("span") || hintBtn;
    span.textContent = `Hint (${left} left)`;
    hintBtn.disabled = left <= 0 || gameOver;
    hintBtn.classList.toggle("disabled", left <= 0 || gameOver);
  }
}

// Toggles visibility between SPA screens by adding or removing the hidden CSS class.
function showScreen(id) {
  screens.forEach(screen => $(screen).classList.toggle("hidden", screen !== id));
}

// Displays a temporary pop-up notification toast message at the bottom of the screen.
function showToast(message) {
  const toast = $("message-toast");
  toast.textContent = message;
  toast.classList.add("show");
  clearTimeout(toastTimeout);
  toastTimeout = setTimeout(() => toast.classList.remove("show"), 2200);
}

// Maps an internal Sudoku integer (1 to 9) to its assigned squad character object.
function characterFor(value) {
  return value ? selectedCharacters[value - 1] : null;
}

// Generates the clickable theme buttons for Cars, Anime, Gaming, Cartoons, and Superheroes.
function renderThemeTabs() {
  $("theme-tabs").innerHTML = "";
  Object.keys(THEMES).forEach(theme => {
    const button = document.createElement("button");
    button.className = `theme-tab ${theme === activeTheme ? "active" : ""}`;
    button.textContent = theme;
    button.addEventListener("click", () => {
      activeTheme = theme;
      renderThemeTabs();
      renderCharacterGrid();
    });
    $("theme-tabs").append(button);
  });
}

// Renders the 9 squad preview slots showing selected characters and empty slots.
function renderTeamSlots() {
  $("team-slots").innerHTML = "";
  for (let i = 0; i < 9; i++) {
    const character = selectedCharacters[i];
    const slot = document.createElement("div");
    slot.className = `team-slot ${character ? "filled" : ""}`;
    slot.innerHTML = character
      ? `<span>${escapeHtml(character.emoji)}</span><small>${i + 1}</small>`
      : `<span>${i + 1}</span>`;
    $("team-slots").append(slot);
  }
  $("selection-count").textContent = `${selectedCharacters.length} / 9 selected`;
  $("continue-button").disabled = selectedCharacters.length !== 9;
}

// Populates the character selection cards for the currently active theme.
function renderCharacterGrid() {
  const grid = $("character-grid");
  grid.innerHTML = "";
  const characters = [
    ...(THEMES[activeTheme] || []).map(([id, name, emoji]) => ({ id, name, emoji, theme: activeTheme })),
    ...customCharacters.filter(character => character.theme === activeTheme)
  ];
  characters.forEach(character => {
    const selectedIndex = selectedCharacters.findIndex(item => item.id === character.id);
    const card = document.createElement("button");
    card.className = `character-card ${selectedIndex >= 0 ? "selected" : ""}`;
    card.innerHTML = `${selectedIndex >= 0 ? '<span class="selected-check">✓</span>' : ""}
      <span class="character-emoji">${escapeHtml(character.emoji)}</span>
      <span class="character-name">${escapeHtml(character.name)}</span>
      <span class="character-theme">${escapeHtml(character.theme)}</span>`;
    card.addEventListener("click", () => toggleCharacter(character));
    grid.append(card);
  });
}

// Sanitizes string values to prevent cross-site scripting (XSS) when rendering HTML.
function escapeHtml(value) {
  return String(value).replace(/[&<>"']/g, char => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[char]));
}

// Adds or removes a clicked character from the player's 9-member squad roster.
function toggleCharacter(character) {
  const index = selectedCharacters.findIndex(item => item.id === character.id);
  if (index >= 0) selectedCharacters.splice(index, 1);
  else {
    if (selectedCharacters.length === 9) return showToast("Your squad already has nine characters.");
    if (selectedCharacters.some(item => item.emoji === character.emoji)) return showToast(`${character.emoji} is already used by another character in your squad.`);
    selectedCharacters.push(character);
  }
  renderTeamSlots();
  renderCharacterGrid();
}

// Randomly selects 9 unique characters from across all themes to fill the squad.
function autoPick() {
  const combined = [...selectedCharacters];
  const pool = getAllCharacters().sort(() => Math.random() - 0.5);
  for (const character of pool) {
    if (combined.length === 9) break;
    if (combined.some(item => item.id === character.id || item.emoji === character.emoji)) continue;
    combined.push(character);
  }
  selectedCharacters = combined;
  renderTeamSlots();
  renderCharacterGrid();
}

// Switches to the game screen and initializes a fresh puzzle for the chosen squad.
function startGame() {
  showScreen("game-screen");
  createNewGame();
}

// Generates a new puzzle with target clues and resets board, timer, notes, and mistakes.
function createNewGame() {
  clearInterval(timerInterval);
  const generated = generatePuzzle($("difficulty-select").value);
  puzzle = generated.puzzle.map(row => [...row]);
  solution = generated.solution.map(row => [...row]);
  board = puzzle.map(row => [...row]);
  fixed = puzzle.map(row => row.map(value => value !== 0));
  notes = {};
  history = [];
  mistakes = 0;
  seconds = 0;
  selectedCell = null;
  noteMode = false;
  gameOver = false;
  hintsUsed = 0;
  resultSent = false;
  $("notes-button").classList.remove("active");
  $("gameover-modal").classList.add("hidden");
  $("victory-modal").classList.add("hidden");
  updateGameCounters();
  $("game-message").textContent = `Puzzle ready · ${generated.clues} starting clues`;
  updateTimer();
  timerInterval = setInterval(() => { if (!gameOver) { seconds++; updateTimer(); } }, 1000);
  renderBoard();
  renderCharacterPicker();
}

// Resets the current puzzle back to its starting clues without changing board layout.
function restartCurrentGame() {
  clearInterval(timerInterval);
  board = puzzle.map(row => [...row]);
  notes = {};
  history = [];
  mistakes = 0;
  seconds = 0;
  selectedCell = null;
  noteMode = false;
  gameOver = false;
  hintsUsed = 0;
  resultSent = false;
  $("notes-button").classList.remove("active");
  $("gameover-modal").classList.add("hidden");
  $("victory-modal").classList.add("hidden");
  updateGameCounters();
  $("game-message").textContent = "Puzzle restarted. Ready to solve!";
  updateTimer();
  timerInterval = setInterval(() => { if (!gameOver) { seconds++; updateTimer(); } }, 1000);
  renderBoard();
  renderCharacterPicker();
}

// Increments elapsed seconds every second and updates the on-screen timer display.
function updateTimer() {
  const mins = String(Math.floor(seconds / 60)).padStart(2, "0");
  const secs = String(seconds % 60).padStart(2, "0");
  $("timer").textContent = `${mins}:${secs}`;
}

// Renders all 81 grid cells, applying given, selected, conflict, and note styles.
function renderBoard() {
  const boardElement = $("sudoku-board");
  boardElement.innerHTML = "";
  for (let row = 0; row < 9; row++) {
    for (let col = 0; col < 9; col++) {
      const value = board[row][col];
      const cell = document.createElement("button");
      cell.className = "sudoku-cell";
      cell.setAttribute("role", "gridcell");
      cell.setAttribute("aria-label", `Row ${row + 1}, column ${col + 1}${value ? `, ${characterFor(value)?.name}` : ", empty"}`);
      if (fixed[row][col]) cell.classList.add("given");
      if (selectedCell) {
        const [sr, sc] = selectedCell;
        if (row === sr || col === sc || (Math.floor(row / 3) === Math.floor(sr / 3) && Math.floor(col / 3) === Math.floor(sc / 3))) cell.classList.add("related");
        if (value && value === board[sr][sc]) cell.classList.add("same-value");
        if (row === sr && col === sc) cell.classList.add("selected");
      }
      if (value && (value !== solution[row][col] || hasConflicts(board, row, col))) cell.classList.add("conflict");
      if (value) {
        cell.innerHTML = `<span class="cell-emoji">${escapeHtml(characterFor(value)?.emoji || value)}</span>`;
      } else {
        const key = `${row}-${col}`;
        const cellNotes = notes[key];
        if (cellNotes?.size) {
          const noteGrid = document.createElement("span");
          noteGrid.className = "notes";
          noteGrid.innerHTML = Array.from({ length: 9 }, (_, i) => `<span>${cellNotes.has(i + 1) ? escapeHtml(characterFor(i + 1)?.emoji || "") : ""}</span>`).join("");
          cell.append(noteGrid);
        }
      }
      cell.addEventListener("click", () => {
        if (gameOver) return;
        selectedCell = [row, col];
        renderBoard();
        renderCharacterPicker();
      });
      boardElement.append(cell);
    }
  }
}

// Renders the 9 keypad buttons in the sidebar for entering characters into cells.
function renderCharacterPicker() {
  const picker = $("character-picker");
  picker.innerHTML = "";
  selectedCharacters.forEach((character, index) => {
    const button = document.createElement("button");
    button.className = "picker-button";
    button.disabled = !selectedCell || gameOver || fixed[selectedCell[0]][selectedCell[1]];
    button.innerHTML = `<span>${escapeHtml(character.emoji)}</span><span>${escapeHtml(character.name)}</span>`;
    button.addEventListener("click", () => enterValue(index + 1));
    picker.append(button);
  });
}

// Pushes a snapshot of the current board, notes, and mistakes onto the undo stack.
function saveHistory() {
  history.push({ board: board.map(row => [...row]), notes: Object.fromEntries(Object.entries(notes).map(([key, set]) => [key, [...set]])), mistakes });
}

// Validates entered character against solution, records mistakes, or places pencil notes.
function enterValue(value) {
  if (!selectedCell || gameOver) return showToast("Select an empty cell first.");
  const [row, col] = selectedCell;
  if (fixed[row][col]) return showToast("That cell is a starting clue.");
  const key = `${row}-${col}`;
  if (noteMode) {
    if (!notes[key]) notes[key] = new Set();
    if (notes[key].has(value)) notes[key].delete(value);
    else notes[key].add(value);
    renderBoard();
    return;
  }
  saveHistory();

  // Check if character is incorrect for this cell
  if (value !== solution[row][col] || hasConflicts(board, row, col)) {
    mistakes++;
    updateGameCounters();
    board[row][col] = value;
    delete notes[key];
    renderBoard();
    renderCharacterPicker();

    $("game-message").textContent = `Wrong entry (${mistakes}/${MAX_MISTAKES})! That character does not belong here.`;
    showToast(`Wrong entry (${mistakes}/${MAX_MISTAKES})!`);

    if (mistakes >= MAX_MISTAKES) {
      gameOver = true;
      clearInterval(timerInterval);
      $("game-message").textContent = `${MAX_MISTAKES} wrong entries! Game ended.`;
      showToast(`${MAX_MISTAKES} wrong entries! Game ended.`);
      updateGameCounters();
      submitResult("lost");
      showGameOver();
      return;
    }

    // Auto-clear invalid character after brief red flash so the puzzle stays uncorrupted
    setTimeout(() => {
      if (board[row][col] === value && value !== solution[row][col]) {
        board[row][col] = 0;
        renderBoard();
        renderCharacterPicker();
      }
    }, 750);
    return;
  }

  // Correct move
  board[row][col] = value;
  delete notes[key];

  // Auto-remove matching notes from the same row, column, and 3x3 box
  const startRow = Math.floor(row / 3) * 3;
  const startCol = Math.floor(col / 3) * 3;
  for (let r = 0; r < 9; r++) {
    for (let c = 0; c < 9; c++) {
      if (r === row || c === col || (r >= startRow && r < startRow + 3 && c >= startCol && c < startCol + 3)) {
        notes[`${r}-${c}`]?.delete(value);
      }
    }
  }

  $("game-message").textContent = "Correct move! Keep going.";
  renderBoard();
  renderCharacterPicker();
  if (isBoardComplete(board) && board.every((line, r) => line.every((v, c) => v === solution[r][c]))) showVictory();
}

// Reverts the board and notes to the previous state from the history stack.
function undoMove() {
  if (!history.length || gameOver) return showToast("There is no move to undo.");
  const previous = history.pop();
  board = previous.board;
  notes = Object.fromEntries(Object.entries(previous.notes).map(([key, values]) => [key, new Set(values)]));
  mistakes = previous.mistakes;
  updateGameCounters();
  $("game-message").textContent = "Last move undone.";
  renderBoard();
}

// Clears user-entered character from selected non-clue cell and saves undo history.
function eraseCell() {
  if (!selectedCell || gameOver) return showToast("Select an empty cell first.");
  const [row, col] = selectedCell;
  if (fixed[row][col]) return showToast("That cell is a starting clue.");
  saveHistory();
  board[row][col] = 0;
  delete notes[`${row}-${col}`];
  renderBoard();
}

// Fills selected empty cell with the ground-truth character, capped at 5 hints max.
function giveHint() {
  if (!selectedCell || gameOver) return showToast("Select an empty cell first.");
  if (hintsUsed >= MAX_HINTS) {
    return showToast(`Maximum ${MAX_HINTS} hints reached! No more hints available.`);
  }
  const [row, col] = selectedCell;
  if (fixed[row][col]) return showToast("That cell is a starting clue.");
  if (board[row][col] === solution[row][col]) return showToast("That cell is already correct.");
  saveHistory();
  board[row][col] = solution[row][col];
  hintsUsed++;
  delete notes[`${row}-${col}`];
  updateGameCounters();
  $("game-message").textContent = "Hint placed.";
  renderBoard();
  if (isBoardComplete(board) && board.every((line, r) => line.every((v, c) => v === solution[r][c]))) showVictory();
}

// Sends final game telemetry (won/lost, seconds, mistakes, hints) to /api/game/complete.
async function submitResult(result) {
  if (resultSent) return;
  resultSent = true;
  try {
    await apiRequest("/game/complete", {
      method: "POST", body: JSON.stringify({
        difficulty: $("difficulty-select").value, seconds, mistakes, hints: hintsUsed, result
      })
    });
  } catch (error) {
    if (error.status === 401) showToast("Your session expired, so this result was not saved. Please log in again.");
    else showToast("The result could not be saved: " + error.message);
  }
}

// Displays the Game Ended modal with statistics when 3 mistakes are reached.
function showGameOver() {
  gameOver = true;
  clearInterval(timerInterval);
  $("gameover-time").textContent = $("timer").textContent;
  $("gameover-mistakes").textContent = `${mistakes} / ${MAX_MISTAKES}`;
  $("gameover-hints").textContent = `${hintsUsed} / ${MAX_HINTS}`;
  $("gameover-modal").classList.remove("hidden");
}

// Displays the victory completion modal and submits winning stats to the server.
function showVictory() {
  if (gameOver) return;
  gameOver = true;
  clearInterval(timerInterval);
  $("victory-time").textContent = $("timer").textContent;
  $("victory-mistakes").textContent = mistakes;
  $("victory-note").textContent = hintsUsed
    ? `You completed the board using ${hintsUsed} hint${hintsUsed === 1 ? "" : "s"}.`
    : "You completed the CharaDoku board.";
  $("victory-modal").classList.remove("hidden");
  submitResult("won");
}

// Validates and appends a user-created custom character and emoji to the active squad.
function addCustomCharacter() {
  const name = $("custom-name").value.trim();
  const emoji = $("custom-symbol").value.trim() || "🌟";
  if (!name) return showToast("Enter a character name.");
  if (selectedCharacters.length >= 9) return showToast("Your squad already has nine characters.");
  if (getAllCharacters().concat(customCharacters).some(item => item.emoji === emoji && selectedCharacters.some(chosen => chosen.id === item.id))) {
    return showToast(`${emoji} is already used by a character in your squad. Pick a different symbol.`);
  }
  const character = { id: `custom-${Date.now()}`, name, emoji, theme: activeTheme };
  customCharacters.push(character);
  selectedCharacters.push(character);
  $("custom-name").value = "";
  $("custom-symbol").value = "";
  $("custom-modal").classList.add("hidden");
  renderTeamSlots();
  renderCharacterGrid();
}

// Captures keyboard inputs for arrow navigation, number keys 1-9, notes (N), and erase.
function handleKeydown(event) {
  if ($("game-screen").classList.contains("hidden")) return;
  if (!$("victory-modal").classList.contains("hidden")) return;
  if (!$("gameover-modal").classList.contains("hidden")) return;
  if (event.ctrlKey || event.metaKey || event.altKey) return;
  if (event.target.matches("input, textarea, select")) return;
  const key = event.key;
  if (/^[1-9]$/.test(key)) { if (selectedCell && !gameOver) enterValue(Number(key)); return; }
  if (key === "Backspace" || key === "Delete") { event.preventDefault(); eraseCell(); return; }
  if (key.toLowerCase() === "n") { toggleNotes(); return; }
  if (key === "Escape") { selectedCell = null; renderBoard(); renderCharacterPicker(); return; }
  const moves = { ArrowUp: [-1, 0], ArrowDown: [1, 0], ArrowLeft: [0, -1], ArrowRight: [0, 1] };
  if (moves[key] && !gameOver) {
    event.preventDefault();
    const [row, col] = selectedCell || [4, 4];
    const [dr, dc] = selectedCell ? moves[key] : [0, 0];
    selectedCell = [Math.min(8, Math.max(0, row + dr)), Math.min(8, Math.max(0, col + dc))];
    renderBoard(); renderCharacterPicker();
  }
}

// Toggles candidate pencil mode on or off for writing candidate notes into cells.
function toggleNotes() {
  noteMode = !noteMode;
  $("notes-button").classList.toggle("active", noteMode);
  $("game-message").textContent = noteMode ? "Pencil mode on: choose a character to add/remove a note." : "Pencil mode off.";
}


$("show-login").addEventListener("click", () => showAuthTab("login"));
$("show-signup").addEventListener("click", () => showAuthTab("signup"));
$("login-to-signup").addEventListener("click", () => showAuthTab("signup"));
$("signup-to-login").addEventListener("click", () => showAuthTab("login"));
$("top-logout").addEventListener("click", logout);
document.querySelector(".brand").addEventListener("click", event => {
  event.preventDefault();
  if (currentPlayer) { clearInterval(timerInterval); loadDashboard().catch(error => showToast(error.message)); }
});
$("dashboard-play").addEventListener("click", () => {
  showScreen("selection-screen"); renderThemeTabs(); renderTeamSlots(); renderCharacterGrid();
});
$("selection-dashboard").addEventListener("click", () => loadDashboard().catch(error => showToast(error.message)));
$("back-to-dashboard").addEventListener("click", () => {
  clearInterval(timerInterval); loadDashboard().catch(error => showToast(error.message));
});
$("login-form").addEventListener("submit", async event => {
  event.preventDefault(); setAuthMessage("Checking your account...");
  try {
    const result = await apiRequest("/login", {
      method: "POST", body: JSON.stringify({
        identity: $("login-identity").value.trim(), password: $("login-password").value
      })
    });
    authToken = result.token; localStorage.setItem("charadoku_token", authToken);
    await loadDashboard();
  } catch (error) { setAuthMessage(error.message); }
});
$("signup-form").addEventListener("submit", async event => {
  event.preventDefault(); setAuthMessage("Creating your player account...");
  try {
    const result = await apiRequest("/signup", {
      method: "POST", body: JSON.stringify({
        name: $("signup-name").value.trim(), username: $("signup-username").value.trim(),
        email: $("signup-email").value.trim(), password: $("signup-password").value
      })
    });
    authToken = result.token; localStorage.setItem("charadoku_token", authToken);
    await loadDashboard();
  } catch (error) { setAuthMessage(error.message); }
});

$("start-button").addEventListener("click", () => { showScreen("selection-screen"); renderThemeTabs(); renderTeamSlots(); renderCharacterGrid(); });
$("auto-pick-button").addEventListener("click", autoPick);
$("clear-selection-button").addEventListener("click", () => { selectedCharacters = []; renderTeamSlots(); renderCharacterGrid(); });
$("continue-button").addEventListener("click", startGame);
$("back-to-selection").addEventListener("click", () => { clearInterval(timerInterval); showScreen("selection-screen"); });
$("difficulty-select").addEventListener("change", createNewGame);
$("notes-button").addEventListener("click", toggleNotes);
$("undo-button").addEventListener("click", undoMove);
$("hint-button").addEventListener("click", giveHint);
$("erase-button").addEventListener("click", eraseCell);
$("custom-character-button").addEventListener("click", () => $("custom-modal").classList.remove("hidden"));
$("close-custom-modal").addEventListener("click", () => $("custom-modal").classList.add("hidden"));
$("save-custom-character").addEventListener("click", addCustomCharacter);
$("play-again-button").addEventListener("click", () => { $("victory-modal").classList.add("hidden"); createNewGame(); });
$("gameover-new-button").addEventListener("click", () => { $("gameover-modal").classList.add("hidden"); createNewGame(); });
$("gameover-restart-button").addEventListener("click", () => { $("gameover-modal").classList.add("hidden"); restartCurrentGame(); });
$("gameover-dashboard-button").addEventListener("click", () => {
  $("gameover-modal").classList.add("hidden");
  if (currentPlayer) { clearInterval(timerInterval); loadDashboard().catch(error => showToast(error.message)); }
  else { showScreen("home-screen"); }
});
document.addEventListener("keydown", handleKeydown);

// Restore the signed-in player's dashboard when the browser is refreshed.
(async function restoreSession() {
  if (!authToken) { showScreen("auth-screen"); return; }
  try { await loadDashboard(); }
  catch (error) {
    showScreen("auth-screen");
    if (error.status === 401) {              // expired or unknown session: forget it
      authToken = ""; localStorage.removeItem("charadoku_token");
    } else {                                 // server unreachable: keep the token, explain
      setAuthMessage(error.message);
    }
  }
})();
