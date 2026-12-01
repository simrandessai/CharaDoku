// CharaDoku C Backend Server (Ultra-Streamlined)
// Compact multi-threaded HTTP server and REST API for CharaDoku Sudoku

#ifdef _WIN32
#define __USE_MINGW_ANSI_STDIO 1
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
typedef SOCKET socket_t;
typedef CRITICAL_SECTION lock_t;
#define INVALID_SOCK INVALID_SOCKET
#define CLOSESOCK closesocket
#define LOCK_INIT(l) InitializeCriticalSection(l)
#define LOCK(l) EnterCriticalSection(l)
#define UNLOCK(l) LeaveCriticalSection(l)
#define MAKE_DIR(d) _mkdir(d)
#define THREAD_FUNC static DWORD WINAPI
#define THREAD_ARG LPVOID
#define THREAD_RET return 0
#else
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int socket_t;
typedef pthread_mutex_t lock_t;
#define INVALID_SOCK (-1)
#define CLOSESOCK close
#define LOCK_INIT(l) pthread_mutex_init(l, NULL)
#define LOCK(l) pthread_mutex_lock(l)
#define UNLOCK(l) pthread_mutex_unlock(l)
#define MAKE_DIR(d) mkdir(d, 0755)
#define THREAD_FUNC static void *
#define THREAD_ARG void *
#define THREAD_RET return NULL
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>
#include <ctype.h>
#include <signal.h>
#include <limits.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#define DEFAULT_PORT 8080
#define MAX_REQ 32784
#define MAX_STATIC (8 * 1024 * 1024)
#define MAX_PLAYERS 1000
#define MAX_SESSIONS 1000
#define SESSION_SECONDS (7 * 24 * 3600)
#define HASH_ROUNDS 210000
#define PLAYER_FILE "data/players.txt"
#define PLAYER_TMP "data/players.tmp"
#define HISTORY_FILE "data/game_history.txt"
#define SESSION_FILE "data/sessions.txt"
#define SESSION_TMP "data/sessions.tmp"

// Player model holding account credentials and cumulative game statistics
typedef struct
{
    int id, games, wins, best_time, total_seconds, total_mistakes;
    char name[64], username[32], email[96], password_hash[96], joined[24];
} Player;

// Active session token hash linked to player ID and expiration timestamp
typedef struct
{
    char token_hash[65];
    int player_id;
    time_t expires;
} Session;

// HTTP Request parser state
typedef struct
{
    char *buf;
    size_t len, header_len;
    char method[12], path[256];
    const char *body;
    int bad;
} Request;

static Player players[MAX_PLAYERS];
static Session sessions[MAX_SESSIONS];
static int player_count = 0, session_count = 0, next_player_id = 1001, next_game_id = 1;
static lock_t data_lock; // Mutex protecting in-memory tables and flat files

// Case-insensitive string comparison helper
static int ci_equal(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b))
    {
        a++;
        b++;
    }
    return *a == *b;
}

// Case-insensitive string prefix check
static int ci_prefix(const char *s, const char *p)
{
    while (*p && *s && tolower((unsigned char)*s) == tolower((unsigned char)*p))
    {
        s++;
        p++;
    }
    return *p == '\0';
}

// Fixed-capacity string copy with null termination
static void copy_str(char *dst, size_t cap, const char *src)
{
    size_t n = strlen(src);
    if (n >= cap)
        n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

// Trims whitespace from both ends of a string in place
static void trim(char *s)
{
    size_t n = strlen(s), start = 0;
    while (n > 0 && isspace((unsigned char)s[n - 1]))
        s[--n] = '\0';
    while (s[start] && isspace((unsigned char)s[start]))
        start++;
    if (start)
        memmove(s, s + start, strlen(s + start) + 1);
}

// Escapes special characters for valid JSON output
static void json_escape(const char *src, char *dst, size_t cap)
{
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 7 < cap; i++)
    {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\')
        {
            dst[j++] = '\\';
            dst[j++] = (char)c;
        }
        else if (c == '\n')
        {
            dst[j++] = '\\';
            dst[j++] = 'n';
        }
        else if (c == '\r')
        {
            dst[j++] = '\\';
            dst[j++] = 'r';
        }
        else if (c == '\t')
        {
            dst[j++] = '\\';
            dst[j++] = 't';
        }
        else if (c < 32)
            j += (size_t)snprintf(dst + j, cap - j, "\\u%04x", c);
        else
            dst[j++] = (char)c;
    }
    dst[j] = '\0';
}

/* --- Password and Token Security (OpenSSL) --- */
// Converts bytes into a hexadecimal string.
static void to_hex(const unsigned char *data, size_t len, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++)
    {
        out[i * 2] = digits[data[i] >> 4];
        out[i * 2 + 1] = digits[data[i] & 15];
    }
    out[len * 2] = '\0';
}

// Gets secure random bytes from the operating system through OpenSSL.
static int random_bytes(unsigned char *out, size_t len)
{
    return len <= INT_MAX && RAND_bytes(out, (int)len) == 1;
}

// Uses OpenSSL PBKDF2-HMAC-SHA256 to create a salted password hash.
static int derive_hash(const char *salt, const char *password, char out_hex[65])
{
    unsigned char hash[32];
    if (PKCS5_PBKDF2_HMAC(password, (int)strlen(password),
                          (const unsigned char *)salt, (int)strlen(salt),
                          HASH_ROUNDS, EVP_sha256(), sizeof(hash), hash) != 1)
        return 0;
    to_hex(hash, sizeof(hash), out_hex);
    return 1;
}

// Stores the password as: 16-character salt + '$' + 64-character hash.
static int make_password_record(const char *password, char out[96])
{
    unsigned char random_salt[8];
    char salt[17], hash[65];
    if (!random_bytes(random_salt, sizeof(random_salt)))
        return 0;
    to_hex(random_salt, sizeof(random_salt), salt);
    if (!derive_hash(salt, password, hash))
        return 0;
    snprintf(out, 96, "%s$%s", salt, hash);
    return 1;
}

// Checks the entered password against the saved salt and hash.
static int verify_password(const Player *p, const char *password)
{
    const char *separator = strchr(p->password_hash, '$');
    if (!separator || separator - p->password_hash != 16 || strlen(separator + 1) != 64)
        return 0;

    char salt[17], hash[65];
    memcpy(salt, p->password_hash, 16);
    salt[16] = '\0';
    return derive_hash(salt, password, hash) && strcmp(hash, separator + 1) == 0;
}

/* --- Flat-File Persistence Engine --- */
// Splits pipe-delimited records in place into field pointers
static int split_fields(char *line, char *f[], int max)
{
    int n = 0;
    char *p = line;
    while (n < max)
    {
        f[n++] = p;
        char *bar = strchr(p, '|');
        if (!bar)
            break;
        *bar = '\0';
        p = bar + 1;
    }
    return n;
}

// Atomically replaces file via temporary swap to prevent write corruption
static int replace_file(const char *tmp, const char *dst)
{
#ifdef _WIN32
    remove(dst);
#endif
    return rename(tmp, dst);
}

// Loads player profiles from data/players.txt into memory
static void load_players(void)
{
    FILE *fp = fopen(PLAYER_FILE, "r");
    if (!fp)
        return;
    char line[1024], *f[12];
    while (fgets(line, sizeof(line), fp) && player_count < MAX_PLAYERS)
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (split_fields(line, f, 12) < 11)
            continue;
        Player p = {0};
        p.id = atoi(f[0]);
        p.games = atoi(f[5]);
        p.wins = atoi(f[6]);
        p.best_time = atoi(f[7]);
        p.total_seconds = atoi(f[8]);
        p.total_mistakes = atoi(f[9]);
        copy_str(p.name, sizeof(p.name), f[1]);
        copy_str(p.username, sizeof(p.username), f[2]);
        copy_str(p.email, sizeof(p.email), f[3]);
        copy_str(p.password_hash, sizeof(p.password_hash), f[4]);
        copy_str(p.joined, sizeof(p.joined), f[10]);
        if (p.id <= 0 || !p.username[0])
            continue;
        players[player_count++] = p;
        if (p.id >= next_player_id)
            next_player_id = p.id + 1;
    }
    fclose(fp);
}

// Writes all in-memory players to data/players.txt
static int save_players(void)
{
    FILE *fp = fopen(PLAYER_TMP, "w");
    if (!fp)
        return 0;
    for (int i = 0; i < player_count; i++)
    {
        const Player *p = &players[i];
        fprintf(fp, "%d|%s|%s|%s|%s|%d|%d|%d|%d|%d|%s\n",
                p->id, p->name, p->username, p->email, p->password_hash,
                p->games, p->wins, p->best_time, p->total_seconds, p->total_mistakes, p->joined);
    }
    fclose(fp);
    return replace_file(PLAYER_TMP, PLAYER_FILE) == 0;
}

// Finds next available game ID from game_history.txt
static void load_next_game_id(void)
{
    FILE *fp = fopen(HISTORY_FILE, "r");
    if (!fp)
        return;
    char line[256];
    while (fgets(line, sizeof(line), fp))
    {
        int id = atoi(line);
        if (id >= next_game_id)
            next_game_id = id + 1;
    }
    fclose(fp);
}

// Persists active session tokens to data/sessions.txt
static void save_sessions(void)
{
    FILE *fp = fopen(SESSION_TMP, "w");
    if (!fp)
        return;
    for (int i = 0; i < session_count; i++)
        fprintf(fp, "%s|%d|%lld\n", sessions[i].token_hash, sessions[i].player_id, (long long)sessions[i].expires);
    if (fclose(fp) == 0)
        replace_file(SESSION_TMP, SESSION_FILE);
}

// Loads unexpired session tokens from data/sessions.txt
static void load_sessions(void)
{
    FILE *fp = fopen(SESSION_FILE, "r");
    if (!fp)
        return;
    char line[256], *f[4];
    time_t now = time(NULL);
    while (fgets(line, sizeof(line), fp) && session_count < MAX_SESSIONS)
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (split_fields(line, f, 4) < 3 || strlen(f[0]) != 64)
            continue;
        time_t expires = (time_t)atoll(f[2]);
        if (expires <= now)
            continue;
        copy_str(sessions[session_count].token_hash, 65, f[0]);
        sessions[session_count].player_id = atoi(f[1]);
        sessions[session_count].expires = expires;
        session_count++;
    }
    fclose(fp);
}

/* --- Player & Session Management --- */
// Looks up player by username or email (case-insensitive)
static int find_by_identity(const char *id)
{
    for (int i = 0; i < player_count; i++)
        if (ci_equal(players[i].username, id) || ci_equal(players[i].email, id))
            return i;
    return -1;
}

// Looks up player by numeric player ID
static int find_by_id(int id)
{
    for (int i = 0; i < player_count; i++)
        if (players[i].id == id)
            return i;
    return -1;
}

// Hashes a session token before saving it, using OpenSSL SHA-256.
static int token_hash_of(const char *token, char out[65])
{
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_len = 0;
    if (EVP_Digest(token, strlen(token), digest, &digest_len, EVP_sha256(), NULL) != 1 || digest_len != 32)
        return 0;
    to_hex(digest, digest_len, out);
    return 1;
}

// Creates a secure session token and saves only its hash.
static int create_session(int player_id, char token_out[65])
{
    unsigned char raw[32];
    if (!random_bytes(raw, sizeof(raw)))
        return 0;
    to_hex(raw, sizeof(raw), token_out);

    time_t now = time(NULL);
    for (int i = 0; i < session_count;)
        if (sessions[i].expires <= now)
            sessions[i] = sessions[--session_count];
        else
            i++;

    if (session_count >= MAX_SESSIONS)
    {
        memmove(sessions, sessions + 1, sizeof(Session) * (MAX_SESSIONS - 1));
        session_count--;
    }

    Session *session = &sessions[session_count];
    if (!token_hash_of(token_out, session->token_hash))
        return 0;
    session->player_id = player_id;
    session->expires = now + SESSION_SECONDS;
    session_count++;
    save_sessions();
    return 1;
}

// Finds active session index matching token hash; returns index or -1
static int session_index(const char *token)
{
    if (!token[0])
        return -1;
    char hash[65];
    if (!token_hash_of(token, hash))
        return -1;
    time_t now = time(NULL);
    for (int i = 0; i < session_count; i++)
        if (sessions[i].expires > now && strcmp(sessions[i].token_hash, hash) == 0)
            return i;
    return -1;
}

/* --- JSON Parser --- */
// Extracts string property value for a given key from JSON request body
static int json_get_string(const char *b, const char *key, char *out, size_t cap)
{
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(b, pat);
    if (!p)
        return 0;
    p += strlen(pat);
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
        p++;
    if (*p != ':')
        return 0;
    p++;
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
        p++;
    if (*p != '"')
        return 0;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < cap)
    {
        if (*p == '\\' && *(p + 1))
        {
            p++;
            if (*p == 'n')
                out[i++] = '\n';
            else if (*p == 'r')
                out[i++] = '\r';
            else if (*p == 't')
                out[i++] = '\t';
            else
                out[i++] = *p;
        }
        else
            out[i++] = *p;
        p++;
    }
    out[i] = '\0';
    return (*p == '"') ? 1 : -1;
}

// Extracts integer property value for a given key from JSON request body
static int json_get_int(const char *b, const char *key, int fb)
{
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(b, pat);
    if (!p)
        return fb;
    p += strlen(pat);
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
        p++;
    if (*p != ':')
        return fb;
    p++;
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
        p++;
    if (*p == '-' || isdigit((unsigned char)*p))
        return (int)strtol(p, NULL, 10);
    return fb;
}

/* --- HTTP Protocol & Response Utilities --- */
// Writes full buffer across socket, handling partial network writes
static int send_all(socket_t c, const char *data, size_t len)
{
    size_t sent = 0;
    while (sent < len)
    {
        int n = (int)send(c, data + sent, (int)(len - sent > 65536 ? 65536 : len - sent), 0);
        if (n <= 0)
            return 0;
        sent += (size_t)n;
    }
    return 1;
}

// Formats and sends HTTP 1.1 response with headers and body
static void send_response(socket_t c, const char *status, const char *type, const char *body, size_t len, int cache)
{
    char hdr[512];
    int h = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n"
                     "X-Content-Type-Options: nosniff\r\nCache-Control: %s\r\n\r\n",
                     status, type, (unsigned long)len, cache ? "no-cache" : "no-store");
    if (send_all(c, hdr, (size_t)h))
        send_all(c, body, len);
}

// Sends standard JSON HTTP response
static void send_json(socket_t c, const char *status, const char *body)
{
    send_response(c, status, "application/json; charset=utf-8", body, strlen(body), 0);
}

// Sends formatted JSON error response: {"success":false,"message":"..."}
static void error_json(socket_t c, const char *status, const char *msg)
{
    char esc[512], b[640];
    json_escape(msg, esc, sizeof(esc));
    snprintf(b, sizeof(b), "{\"success\":false,\"message\":\"%s\"}", esc);
    send_json(c, status, b);
}

// Looks up specific HTTP header value case-insensitively
static int get_header(const Request *r, const char *name, char *out, size_t cap)
{
    size_t nl = strlen(name);
    const char *p = strstr(r->buf, "\r\n"), *end = r->buf + r->header_len;
    while (p && p < end)
    {
        p += 2;
        if (p >= end || (p[0] == '\r' && p[1] == '\n'))
            break;
        if (ci_prefix(p, name) && p[nl] == ':')
        {
            p += nl + 1;
            while (*p == ' ' || *p == '\t')
                p++;
            size_t j = 0;
            while (*p && *p != '\r' && *p != '\n' && j + 1 < cap)
                out[j++] = *p++;
            out[j] = '\0';
            trim(out);
            return 1;
        }
        p = strstr(p, "\r\n");
    }
    return 0;
}

// Extracts Authorization Bearer token from request headers
static void bearer_token(const Request *r, char token[130])
{
    char val[200];
    token[0] = '\0';
    if (get_header(r, "Authorization", val, sizeof(val)) && ci_prefix(val, "Bearer "))
        copy_str(token, 130, val + 7);
    trim(token);
}

// Reads full HTTP request over socket, parsing method, path, headers, and body
static int read_request(socket_t c, Request *r)
{
    memset(r, 0, sizeof(*r));
    r->buf = (char *)malloc(MAX_REQ + 1);
    if (!r->buf)
        return 0;
    size_t len = 0, need = 0;
    int have_headers = 0;
    for (;;)
    {
        if (len >= MAX_REQ)
        {
            r->bad = 2;
            break;
        }
        int n = (int)recv(c, r->buf + len, (int)(MAX_REQ - len), 0);
        if (n <= 0)
        {
            if (len == 0)
            {
                free(r->buf);
                r->buf = NULL;
                return 0;
            }
            break;
        }
        len += (size_t)n;
        r->buf[len] = '\0';
        if (!have_headers)
        {
            char *end = strstr(r->buf, "\r\n\r\n");
            if (end)
            {
                have_headers = 1;
                r->header_len = (size_t)(end - r->buf) + 4;
                char cl_val[32];
                long cl = get_header(r, "Content-Length", cl_val, sizeof(cl_val)) ? atol(cl_val) : 0;
                if (cl < 0 || cl > 16384)
                {
                    r->bad = 2;
                    break;
                }
                need = r->header_len + (size_t)cl;
            }
        }
        if (have_headers && len >= need)
            break;
    }
    r->len = len;
    if (r->bad || !have_headers)
    {
        r->bad = r->bad ? r->bad : 1;
        return 1;
    }
    char target[256] = "";
    if (sscanf(r->buf, "%11s %255s", r->method, target) != 2)
    {
        r->bad = 1;
        return 1;
    }
    char *q = strchr(target, '?');
    if (q)
        *q = '\0';
    copy_str(r->path, sizeof(r->path), target);
    r->body = r->buf + r->header_len;
    return 1;
}

/* --- Static File Server --- */
// Determines MIME type based on file extension
static const char *mime_for(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot)
        return NULL;
    static const struct
    {
        const char *ext, *type;
    } table[] = {
        {".html", "text/html; charset=utf-8"}, {".css", "text/css; charset=utf-8"}, {".js", "text/javascript; charset=utf-8"}, {".json", "application/json; charset=utf-8"}, {".png", "image/png"}, {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".gif", "image/gif"}, {".svg", "image/svg+xml"}, {".ico", "image/x-icon"}, {".webp", "image/webp"}, {".woff", "font/woff"}, {".woff2", "font/woff2"}, {".txt", "text/plain; charset=utf-8"}};
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++)
        if (ci_equal(dot, table[i].ext))
            return table[i].type;
    return NULL;
}

// Serves static assets from web/ directory with path traversal protection
static void serve_static(socket_t c, const char *url_path)
{
    char path[300], file[400];
    copy_str(path, sizeof(path), url_path);
    if (path[0] != '/' || strstr(path, "..") || strchr(path, '\\') || strstr(path, "//"))
    {
        error_json(c, "400 Bad Request", "Invalid path.");
        return;
    }
    size_t pl = strlen(path);
    if (path[pl - 1] == '/')
        snprintf(path + pl, sizeof(path) - pl, "index.html");
    const char *type = mime_for(path);
    if (!type)
    {
        error_json(c, "404 Not Found", "File not found.");
        return;
    }
    snprintf(file, sizeof(file), "web%s", path);
    FILE *fp = fopen(file, "rb");
    if (!fp)
    {
        error_json(c, "404 Not Found", "File not found.");
        return;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || sz > MAX_STATIC)
    {
        fclose(fp);
        error_json(c, "413 Payload Too Large", "File too large.");
        return;
    }
    char *data = (char *)malloc((size_t)sz + 1);
    if (!data)
    {
        fclose(fp);
        error_json(c, "500 Internal Server Error", "Out of memory.");
        return;
    }
    size_t n = fread(data, 1, (size_t)sz, fp);
    fclose(fp);
    send_response(c, "200 OK", type, data, n, 1);
    free(data);
}

/* --- REST API Endpoints --- */
// Serializes player profile data to JSON format
static void player_json(const Player *p, char *out, size_t cap)
{
    char name[160], user[96], email[200], joined[64];
    json_escape(p->name, name, sizeof(name));
    json_escape(p->username, user, sizeof(user));
    json_escape(p->email, email, sizeof(email));
    json_escape(p->joined, joined, sizeof(joined));
    snprintf(out, cap,
             "{\"id\":%d,\"name\":\"%s\",\"username\":\"%s\",\"email\":\"%s\",\"games_played\":%d,\"wins\":%d,"
             "\"best_time\":%d,\"total_seconds\":%d,\"total_mistakes\":%d,\"joined\":\"%s\"}",
             p->id, name, user, email, p->games, p->wins, p->best_time, p->total_seconds, p->total_mistakes, joined);
}

// Sends authentication success response with session token and player object
static void send_auth_ok(socket_t c, const char *status, const Player *p, const char *token)
{
    char pj[1024], out[1400];
    player_json(p, pj, sizeof(pj));
    snprintf(out, sizeof(out), "{\"success\":true,\"token\":\"%s\",\"player\":%s}", token, pj);
    send_json(c, status, out);
}

// POST /api/signup - Creates new player account and returns token
static void api_signup(socket_t c, const Request *r)
{
    char name[64], user[32], email[96], pass[128];
    int rn = json_get_string(r->body, "name", name, sizeof(name));
    int ru = json_get_string(r->body, "username", user, sizeof(user));
    int re = json_get_string(r->body, "email", email, sizeof(email));
    int rp = json_get_string(r->body, "password", pass, sizeof(pass));
    if (rn <= 0 || ru <= 0 || re <= 0 || rp <= 0)
    {
        error_json(c, "400 Bad Request", "Fill all signup fields.");
        return;
    }
    trim(name);
    trim(user);
    trim(email);
    if (strlen(name) < 2 || strlen(name) > 50 || strchr(name, '|'))
    {
        error_json(c, "400 Bad Request", "Invalid name.");
        return;
    }
    if (strlen(user) < 3 || strlen(user) > 20)
    {
        error_json(c, "400 Bad Request", "Username must be 3-20 chars.");
        return;
    }
    if (strlen(email) < 5 || !strchr(email, '@') || !strchr(email, '.'))
    {
        error_json(c, "400 Bad Request", "Invalid email.");
        return;
    }
    if (strlen(pass) < 6 || strlen(pass) > 100)
    {
        error_json(c, "400 Bad Request", "Password must be 6-100 chars.");
        return;
    }
    LOCK(&data_lock);
    if (find_by_identity(user) >= 0 || find_by_identity(email) >= 0)
    {
        UNLOCK(&data_lock);
        error_json(c, "409 Conflict", "Username or email already registered.");
        return;
    }
    if (player_count >= MAX_PLAYERS)
    {
        UNLOCK(&data_lock);
        error_json(c, "507 Insufficient Storage", "Player limit reached.");
        return;
    }
    Player *p = &players[player_count];
    memset(p, 0, sizeof(*p));
    p->id = next_player_id;
    copy_str(p->name, sizeof(p->name), name);
    copy_str(p->username, sizeof(p->username), user);
    copy_str(p->email, sizeof(p->email), email);
    if (!make_password_record(pass, p->password_hash))
    {
        UNLOCK(&data_lock);
        error_json(c, "500 Internal Server Error", "Password security operation failed.");
        return;
    }
    time_t now = time(NULL);
    struct tm *tmv = localtime(&now);
    strftime(p->joined, sizeof(p->joined), "%Y-%m-%d", tmv);
    player_count++;
    if (!save_players())
    {
        player_count--;
        UNLOCK(&data_lock);
        error_json(c, "500 Internal Server Error", "Could not save account.");
        return;
    }
    next_player_id++;
    char token[65];
    if (!create_session(p->id, token))
    {
        player_count--;
        save_players();
        UNLOCK(&data_lock);
        error_json(c, "500 Internal Server Error", "Could not create login session.");
        return;
    }
    Player copy = *p;
    UNLOCK(&data_lock);
    send_auth_ok(c, "201 Created", &copy, token);
}

// POST /api/login - Verifies credentials and generates session token
static void api_login(socket_t c, const Request *r)
{
    char id[100], pass[128];
    int ri = json_get_string(r->body, "identity", id, sizeof(id));
    int rp = json_get_string(r->body, "password", pass, sizeof(pass));
    if (ri <= 0 || rp <= 0)
    {
        error_json(c, "400 Bad Request", "Enter username/email and password.");
        return;
    }
    trim(id);
    LOCK(&data_lock);
    int i = find_by_identity(id);
    if (i < 0 || !verify_password(&players[i], pass))
    {
        UNLOCK(&data_lock);
        error_json(c, "401 Unauthorized", "Incorrect credentials.");
        return;
    }
    char token[65];
    if (!create_session(players[i].id, token))
    {
        UNLOCK(&data_lock);
        error_json(c, "500 Internal Server Error", "Could not create login session.");
        return;
    }
    Player copy = players[i];
    UNLOCK(&data_lock);
    send_auth_ok(c, "200 OK", &copy, token);
}

// POST /api/logout - Invalidates caller's active session
static void api_logout(socket_t c, const Request *r)
{
    char token[130];
    bearer_token(r, token);
    LOCK(&data_lock);
    int s = session_index(token);
    if (s >= 0)
    {
        sessions[s] = sessions[--session_count];
        save_sessions();
    }
    UNLOCK(&data_lock);
    send_json(c, "200 OK", "{\"success\":true,\"message\":\"Logged out\"}");
}

// Comparator ranking players by wins descending, then best_time ascending
static int compare_players(const void *a, const void *b)
{
    const Player *x = (const Player *)a, *y = (const Player *)b;
    if (x->wins != y->wins)
        return y->wins - x->wins;
    int bx = x->best_time ? x->best_time : 1 << 30, by = y->best_time ? y->best_time : 1 << 30;
    if (bx != by)
        return bx - by;
    return x->id - y->id;
}

// GET /api/leaderboard - Builds top 10 player rankings
static void api_leaderboard(socket_t c)
{
    static Player sorted[MAX_PLAYERS];
    char out[4096];
    LOCK(&data_lock);
    memcpy(sorted, players, sizeof(Player) * (size_t)player_count);
    int cnt = player_count;
    qsort(sorted, (size_t)cnt, sizeof(Player), compare_players);
    size_t used = (size_t)snprintf(out, sizeof(out), "{\"success\":true,\"players\":[");
    int listed = 0;
    for (int i = 0; i < cnt && listed < 10; i++)
    {
        if (sorted[i].wins == 0)
            continue;
        char u[96], itm[240];
        json_escape(sorted[i].username, u, sizeof(u));
        int n = snprintf(itm, sizeof(itm), "%s{\"username\":\"%s\",\"wins\":%d,\"games_played\":%d,\"best_time\":%d}",
                         listed ? "," : "", u, sorted[i].wins, sorted[i].games, sorted[i].best_time);
        if (used + (size_t)n + 4 > sizeof(out))
            break;
        memcpy(out + used, itm, (size_t)n);
        used += (size_t)n;
        out[used] = '\0';
        listed++;
    }
    UNLOCK(&data_lock);
    snprintf(out + used, sizeof(out) - used, "]}");
    send_json(c, "200 OK", out);
}

// POST /api/game/complete - Saves match telemetry, updates player stats & logs to history
static void api_game_complete(socket_t c, const Request *r, int player_id)
{
    char diff[24] = "medium", res[16] = "won";
    json_get_string(r->body, "difficulty", diff, sizeof(diff));
    json_get_string(r->body, "result", res, sizeof(res));
    int sec = json_get_int(r->body, "seconds", 0), mis = json_get_int(r->body, "mistakes", 0);
    int hints = json_get_int(r->body, "hints", 0), won = (strcmp(res, "won") == 0);
    if ((!won && strcmp(res, "lost")) || sec < 0 || sec > 86400 || mis < 0 || hints < 0)
    {
        error_json(c, "400 Bad Request", "Invalid game result.");
        return;
    }
    LOCK(&data_lock);
    int idx = find_by_id(player_id);
    if (idx < 0)
    {
        UNLOCK(&data_lock);
        error_json(c, "401 Unauthorized", "Log in again.");
        return;
    }
    Player *p = &players[idx];
    p->games++;
    p->total_seconds += sec;
    p->total_mistakes += mis;
    if (won)
    {
        p->wins++;
        if (hints == 0 && sec > 0 && (!p->best_time || sec < p->best_time))
            p->best_time = sec;
    }
    int saved = save_players();
    FILE *fp = fopen(HISTORY_FILE, "a");
    if (fp)
    {
        time_t now = time(NULL);
        struct tm *tmv = localtime(&now);
        char st[32];
        strftime(st, sizeof(st), "%Y-%m-%d_%H:%M:%S", tmv);
        fprintf(fp, "%d|%d|%s|%d|%d|%d|%s|%s\n", next_game_id++, p->id, diff, sec, mis, hints, res, st);
        fclose(fp);
    }
    Player copy = *p;
    UNLOCK(&data_lock);
    if (!saved)
    {
        error_json(c, "500 Internal Server Error", "Could not save result.");
        return;
    }
    char pj[1024], out[1200];
    player_json(&copy, pj, sizeof(pj));
    snprintf(out, sizeof(out), "{\"success\":true,\"message\":\"Game result saved\",\"player\":%s}", pj);
    send_json(c, "200 OK", out);
}

// Dispatches /api/ routes and validates token authentication for protected endpoints
static void handle_api(socket_t c, const Request *r)
{
    const char *path = r->path, *m = r->method;
    if (!strcmp(path, "/api/signup") && !strcmp(m, "POST"))
    {
        api_signup(c, r);
        return;
    }
    if (!strcmp(path, "/api/login") && !strcmp(m, "POST"))
    {
        api_login(c, r);
        return;
    }
    if (!strcmp(path, "/api/logout") && !strcmp(m, "POST"))
    {
        api_logout(c, r);
        return;
    }
    if (!strcmp(path, "/api/leaderboard") && !strcmp(m, "GET"))
    {
        api_leaderboard(c);
        return;
    }

    char token[130];
    bearer_token(r, token);
    LOCK(&data_lock);
    int s = session_index(token);
    int pid = s >= 0 ? sessions[s].player_id : -1, idx = pid >= 0 ? find_by_id(pid) : -1;
    Player copy;
    if (idx >= 0)
        copy = players[idx];
    UNLOCK(&data_lock);
    if (idx < 0)
    {
        error_json(c, "401 Unauthorized", "Please log in again.");
        return;
    }
    if (!strcmp(path, "/api/me") && !strcmp(m, "GET"))
    {
        char pj[1024], out[1100];
        player_json(&copy, pj, sizeof(pj));
        snprintf(out, sizeof(out), "{\"success\":true,\"player\":%s}", pj);
        send_json(c, "200 OK", out);
        return;
    }
    if (!strcmp(path, "/api/game/complete") && !strcmp(m, "POST"))
    {
        api_game_complete(c, r, pid);
        return;
    }
    error_json(c, "404 Not Found", "Unknown API endpoint.");
}

/* --- Multi-threaded Connection Dispatch --- */
// Processes single client connection and routes to API or static file server
static void handle_client(socket_t client)
{
    Request r;
    if (!read_request(client, &r))
        return;
    if (r.bad == 2)
        error_json(client, "413 Payload Too Large", "Request too large.");
    else if (r.bad)
        error_json(client, "400 Bad Request", "Malformed request.");
    else if (!strncmp(r.path, "/api/", 5))
        handle_api(client, &r);
    else if (!strcmp(r.method, "GET"))
        serve_static(client, r.path);
    else
        error_json(client, "405 Method Not Allowed", "Method not supported.");
    free(r.buf);
}

// Configures socket timeouts to prevent hanging client connections
static void set_timeouts(socket_t c)
{
#ifdef _WIN32
    DWORD ms = 10000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof(ms));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof(ms));
#else
    struct timeval tv = {10, 0};
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

// Detached worker thread entry point per connection
THREAD_FUNC client_thread(THREAD_ARG arg)
{
    socket_t c = *(socket_t *)arg;
    free(arg);
    set_timeouts(c);
    handle_client(c);
    CLOSESOCK(c);
    THREAD_RET;
}

// Spawns detached thread for concurrent client handling
static int spawn_client(socket_t c)
{
    socket_t *arg = (socket_t *)malloc(sizeof(*arg));
    if (!arg)
        return 0;
    *arg = c;
#ifdef _WIN32
    HANDLE h = CreateThread(NULL, 0, client_thread, arg, 0, NULL);
    if (!h)
    {
        free(arg);
        return 0;
    }
    CloseHandle(h);
#else
    pthread_t t;
    if (pthread_create(&t, NULL, client_thread, arg) != 0)
    {
        free(arg);
        return 0;
    }
    pthread_detach(t);
#endif
    return 1;
}

/* --- Entry Point (main) --- */
int main(int argc, char **argv)
{
    int port = DEFAULT_PORT;
    if (argc > 1 && atoi(argv[1]) > 0 && atoi(argv[1]) < 65536)
        port = atoi(argv[1]);
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return 1;
#endif
#ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN);
#endif
    LOCK_INIT(&data_lock);
    MAKE_DIR("data");
    load_players();
    load_next_game_id();
    load_sessions();
    socket_t server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == INVALID_SOCK)
        return 1;
    int opt = 1;
#ifdef _WIN32
    setsockopt(server, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&opt, sizeof(opt));
#else
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((unsigned short)port);
    if (bind(server, (struct sockaddr *)&address, sizeof(address)) != 0 || listen(server, 32) != 0)
    {
        printf("Port %d busy. Stop existing server or run: charadoku_server 9090\n", port);
        CLOSESOCK(server);
        return 1;
    }
    printf("\n=====================================\n       CHARADOKU C BACKEND\n=====================================\n");
    printf("Loaded %d player account(s).\nListening at: http://127.0.0.1:%d\nPress Ctrl+C to stop.\n\n", player_count, port);
    fflush(stdout);
    for (;;)
    {
        socket_t client = accept(server, NULL, NULL);
        if (client == INVALID_SOCK)
            continue;
        if (!spawn_client(client))
            CLOSESOCK(client);
    }
}
