// Sudoku engine: all values are numbers 0-9. Zero means an empty cell.
export const SIZE = 9;

// Creates an independent deep clone of a 9x9 Sudoku board matrix.
function copyBoard(board) {
  return board.map(row => [...row]);
}

// Randomizes the order of an array using the Fisher-Yates shuffle algorithm.
function shuffle(items) {
  const result = [...items];
  for (let i = result.length - 1; i > 0; i--) {
    const j = Math.floor(Math.random() * (i + 1));
    [result[i], result[j]] = [result[j], result[i]];
  }
  return result;
}

// Checks whether placing a number violates row, column, or 3x3 subgrid Sudoku rules.
export function isValid(board, row, col, number) {
  for (let i = 0; i < SIZE; i++) {
    if (board[row][i] === number) return false;
    if (board[i][col] === number) return false;
  }
  const startRow = Math.floor(row / 3) * 3;
  const startCol = Math.floor(col / 3) * 3;
  for (let r = startRow; r < startRow + 3; r++) {
    for (let c = startCol; c < startCol + 3; c++) {
      if (board[r][c] === number) return false;
    }
  }
  return true;
}

// Solves an incomplete 9x9 board using recursive backtracking depth-first search.
export function solveSudoku(board) {
  for (let row = 0; row < SIZE; row++) {
    for (let col = 0; col < SIZE; col++) {
      if (board[row][col] === 0) {
        for (let number = 1; number <= 9; number++) {
          if (isValid(board, row, col, number)) {
            board[row][col] = number;
            if (solveSudoku(board)) return true;
            board[row][col] = 0;
          }
        }
        return false;
      }
    }
  }
  return true;
}

// Counts solutions only up to the supplied limit; used to preserve uniqueness.
function countSolutions(board, limit = 2) {
  let count = 0;
  function search() {
    if (count >= limit) return;
    let bestRow = -1, bestCol = -1, bestOptions = null;
    for (let r = 0; r < 9; r++) {
      for (let c = 0; c < 9; c++) {
        if (board[r][c] !== 0) continue;
        const options = [];
        for (let n = 1; n <= 9; n++) if (isValid(board, r, c, n)) options.push(n);
        if (options.length === 0) return;
        if (bestOptions === null || options.length < bestOptions.length) {
          bestRow = r; bestCol = c; bestOptions = options;
          if (options.length === 1) break;
        }
      }
      if (bestOptions?.length === 1) break;
    }
    if (bestRow === -1) { count++; return; }
    for (const n of bestOptions) {
      board[bestRow][bestCol] = n;
      search();
      board[bestRow][bestCol] = 0;
      if (count >= limit) return;
    }
  }
  search();
  return count;
}

// Generates a complete 81-cell valid solved board using MRV heuristic and candidate shuffling.
export function generateSolvedBoard() {
  const board = Array.from({ length: 9 }, () => Array(9).fill(0));
  function fill() {
    let best = null;
    for (let r = 0; r < 9; r++) {
      for (let c = 0; c < 9; c++) {
        if (board[r][c] !== 0) continue;
        const options = [];
        for (let n = 1; n <= 9; n++) if (isValid(board, r, c, n)) options.push(n);
        if (!best || options.length < best.options.length) best = { r, c, options };
      }
    }
    if (!best) return true;
    for (const n of shuffle(best.options)) {
      board[best.r][best.c] = n;
      if (fill()) return true;
      board[best.r][best.c] = 0;
    }
    return false;
  }
  fill();
  return board;
}

// Digs holes in a solved board down to difficulty target while preserving unique solvability.
export function generatePuzzle(difficulty = "medium") {
  const cluesByDifficulty = { easy: 38, medium: 32, hard: 26 };
  const targetClues = cluesByDifficulty[difficulty] ?? 32;
  const solution = generateSolvedBoard();
  const puzzle = copyBoard(solution);
  const positions = shuffle(Array.from({ length: 81 }, (_, i) => i));
  let clues = 81;

  for (const position of positions) {
    if (clues <= targetClues) break;
    const row = Math.floor(position / 9);
    const col = position % 9;
    const saved = puzzle[row][col];
    puzzle[row][col] = 0;
    const test = copyBoard(puzzle);
    if (countSolutions(test, 2) !== 1) {
      puzzle[row][col] = saved;
    } else {
      clues--;
    }
  }
  return { puzzle, solution, clues };
}

// Determines if the number in a specific cell conflicts with any cell in row, col, or box.
export function hasConflicts(board, row, col) {
  const value = board[row][col];
  if (value === 0) return false;
  for (let i = 0; i < 9; i++) {
    if (i !== col && board[row][i] === value) return true;
    if (i !== row && board[i][col] === value) return true;
  }
  const startRow = Math.floor(row / 3) * 3;
  const startCol = Math.floor(col / 3) * 3;
  for (let r = startRow; r < startRow + 3; r++) {
    for (let c = startCol; c < startCol + 3; c++) {
      if ((r !== row || c !== col) && board[r][c] === value) return true;
    }
  }
  return false;
}

// Checks whether all 81 cells on the board have been filled with non-zero values.
export function isBoardComplete(board) {
  return board.every(row => row.every(value => value !== 0));
}
