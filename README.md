# CharaDoku – C Backend Mini Project

Character-based Sudoku with player accounts, a dashboard, win/loss statistics and a
leaderboard. The web game is HTML/CSS/JavaScript; the backend is a single C file
(`c_backend/server.c`) that serves the game and a JSON API and stores data in text files.

## Run it

**Windows (MinGW-w64 GCC)** – double-click `run_windows.bat`, or:
```
gcc c_backend\server.c -o charadoku_server.exe -lws2_32
charadoku_server.exe
```
**Linux / macOS** – `./run_linux_mac.sh`, or:
```
gcc c_backend/server.c -o charadoku_server -pthread
./charadoku_server
```
Then open **http://127.0.0.1:8080**. Optional custom port: `charadoku_server 9090`.
Always open the game through this server (not `python -m http.server` or by double-clicking
`index.html`) – the account features need the C API.

If you change `server.c`, stop the old server first (Ctrl+C) and rebuild.

## What was fixed in this version

**Account creation / login**
- **Signup failed with "Please fill in all signup fields."** The server read the request with a
  single `recv()`, so when a browser sent the headers and the JSON body in separate packets the
  body was missing. The server now reads the full request using `Content-Length`.
- A browser's idle "pre-connect" socket could freeze the single-threaded server. Each connection
  now runs in its own thread with a 10 s timeout, protected by a mutex.
- On Windows, `SO_REUSEADDR` allowed a second copy of the server to bind the same port, so an old
  build could keep answering. It now uses `SO_EXCLUSIVEADDRUSE` and prints a clear message.
- The signup response was built with overlapping buffers (undefined behaviour). Rewritten.
- JSON parsing is now a real (small) parser: handles escapes, `\uXXXX`, Unicode names, key order
  and whitespace, instead of `strstr()` guesses.
- Validation with specific messages; usernames/emails are unique **case-insensitively**; login
  works with username or email in any case.
- Passwords: **salted, 20 000-round SHA-256** (was a single unsalted FNV-1a pass). Old accounts
  still log in. Session tokens are 256-bit, expire after 7 days, are stored only as hashes in
  `data/sessions.txt` and **survive server restarts**.
- Data files are written atomically (temp file + rename); a failed save no longer creates a
  "ghost" account in memory.

**Game / statistics**
- Several characters shared the same emoji (⚔️ ⚡ 🗡️ 💚), which made the board ambiguous. All
  nine symbols in a squad must now be unique (themes updated, auto-pick and custom characters check).
- **Losses are recorded** (3 mistakes = game played, not a win). Dashboard has a new *Wins* card.
- Hints are tracked; a win with hints counts as a win but does not set your best time.
- The leaderboard mixed up "games played" and "wins" and used a flawed sort; it now uses `qsort`
  (most wins first, then fastest best time).
- Keyboard play: **1–9** enter a character, **arrow keys** move, **Backspace** erases, **N**
  toggles notes, **Esc** deselects. Starting clues can be selected to highlight matching characters.
- Custom character names/emoji are HTML-escaped. The logo returns to the dashboard.
- Clear error messages when the server is unreachable or the wrong web server is used.
- Server only serves whitelisted web file types from `web/` (no `.exe`/`.c`, no path traversal).

## Text-file formats

`data/players.txt` – one player per line:
`id|full_name|username|email|password_record|games_played|wins|best_time_seconds|total_seconds|total_mistakes|join_date`
`password_record` is `<16-hex salt>$<64-hex hash>`.

`data/game_history.txt` – one finished game per line:
`game_id|player_id|difficulty|seconds|mistakes|hints|result|timestamp` (`result` = `won` or `lost`)

`data/sessions.txt` – `sha256(token)|player_id|expiry_unix_time`

## API

| Method | Path | Auth | Purpose |
|---|---|---|---|
| POST | `/api/signup` | – | `{name, username, email, password}` → token + player |
| POST | `/api/login` | – | `{identity, password}` → token + player |
| POST | `/api/logout` | Bearer | end session |
| GET | `/api/me` | Bearer | current player |
| POST | `/api/game/complete` | Bearer | `{difficulty, seconds, mistakes, hints, result}` |
| GET | `/api/leaderboard` | – | top 10 by wins, then best time |

## C concepts demonstrated
Structures (`Player`, `Session`, `Request`), arrays, functions, file handling (`fopen/fgets/fprintf`,
atomic replace), string handling and a recursive-descent style JSON scanner, linear search,
sorting (`qsort` with a comparator), a hand-written SHA-256, sockets (TCP/HTTP), threads and
mutexes, and input validation. The standalone backtracking solver is still in `web/c_solver/sudoku.c`.

## Security note
Educational project: it binds to **127.0.0.1 only**, has no HTTPS or rate limiting, and the SHA-256
scheme, while salted and iterated, is not a substitute for Argon2id/bcrypt/scrypt. Do not expose it
to a network or reuse real passwords. Scores are reported by the browser, so they are not cheat-proof.
