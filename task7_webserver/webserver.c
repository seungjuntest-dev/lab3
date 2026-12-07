/*
 * 과제 7. TCP 소켓 기반 간단한 웹 서버 (HTTP/1.1 GET, POST, CGI)
 *
 *  - 연결마다 분리(detached) 쓰레드를 하나씩 생성하여 처리
 *  - GET  /path            : 문서 루트(www/)의 정적 파일 전송 (디렉터리면 index.html)
 *  - GET/POST /cgi-bin/xxx : fork + exec 로 CGI 프로그램 실행
 *                            환경변수(REQUEST_METHOD, QUERY_STRING, CONTENT_LENGTH ...) 설정,
 *                            POST 본문은 파이프로 CGI 의 표준입력에 전달,
 *                            CGI 의 표준출력(헤더 + 빈 줄 + 본문)을 받아 클라이언트로 전송
 *  - POST /echo            : 서버 내장 핸들러. 전달받은 본문/헤더를 그대로 보여 줌
 *  - 그 외 메소드는 501, 없는 파일은 404, ".." 이 들어간 경로는 403
 *  - 응답 후 연결 종료 (Connection: close)
 *
 * 사용법: ./webserver [port] [docroot] [cgidir]
 *         (기본 8080 ./www ./cgi-bin)  브라우저에서 http://localhost:8080/
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define HDR_MAX   8192
#define BODY_MAX  (1024 * 1024)        /* POST 본문 최대 1MB */

static char docroot[PATH_MAX] = "www";
static char cgidir[PATH_MAX] = "cgi-bin";
static int server_port = 8080;
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;

struct request {
    char method[16];
    char target[2048];          /* 요청 대상 전체 (경로 + ?쿼리) */
    char path[2048];            /* 디코딩된 경로 */
    char query[2048];
    char version[16];
    char content_type[256];
    long content_length;
    char *body;
    char peer[64];
};

/* ---------------- 유틸리티 ---------------- */
static void log_msg(const char *fmt, ...)
{
    char ts[32];
    time_t t = time(NULL);
    struct tm tm;
    strftime(ts, sizeof ts, "%H:%M:%S", localtime_r(&t, &tm));
    va_list ap;
    va_start(ap, fmt);
    pthread_mutex_lock(&log_lock);
    printf("[%s] ", ts);
    vprintf(fmt, ap);
    printf("\n");
    pthread_mutex_unlock(&log_lock);
    va_end(ap);
}

static int write_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = send(fd, p, len, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += n;
        len -= n;
    }
    return 0;
}

static const char *status_text(int code)
{
    switch (code) {
    case 200: return "OK";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    default:  return "Unknown";
    }
}

static void send_response(int fd, int code, const char *ctype, const char *body, size_t len)
{
    char hdr[512];
    int n = snprintf(hdr, sizeof hdr,
                     "HTTP/1.1 %d %s\r\n"
                     "Server: lab3-webserver\r\n"
                     "Content-Type: %s\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n\r\n",
                     code, status_text(code), ctype, len);
    write_all(fd, hdr, n);
    if (body && len) write_all(fd, body, len);
}

static void send_error(int fd, int code, const char *detail)
{
    char body[1024];
    int n = snprintf(body, sizeof body,
                     "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>%d %s</title></head>"
                     "<body><h1>%d %s</h1><p>%s</p><hr><i>lab3-webserver</i></body></html>\n",
                     code, status_text(code), code, status_text(code), detail ? detail : "");
    send_response(fd, code, "text/html; charset=utf-8", body, n);
}

static const char *mime_type(const char *path)
{
    const char *ext = strrchr(path, '.');
    if (!ext) return "application/octet-stream";
    if (!strcasecmp(ext, ".html") || !strcasecmp(ext, ".htm")) return "text/html; charset=utf-8";
    if (!strcasecmp(ext, ".txt")) return "text/plain; charset=utf-8";
    if (!strcasecmp(ext, ".css")) return "text/css";
    if (!strcasecmp(ext, ".js"))  return "application/javascript";
    if (!strcasecmp(ext, ".json")) return "application/json";
    if (!strcasecmp(ext, ".png")) return "image/png";
    if (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg")) return "image/jpeg";
    if (!strcasecmp(ext, ".gif")) return "image/gif";
    if (!strcasecmp(ext, ".svg")) return "image/svg+xml";
    if (!strcasecmp(ext, ".ico")) return "image/x-icon";
    return "application/octet-stream";
}

/* %XX 디코딩 (경로용: '+' 는 그대로 둔다) */
static void url_decode(char *dst, const char *src, size_t cap)
{
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; i++) {
        if (src[i] == '%' && isxdigit((unsigned char)src[i + 1]) && isxdigit((unsigned char)src[i + 2])) {
            char hex[3] = { src[i + 1], src[i + 2], 0 };
            dst[j++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

/* ---------------- 요청 파싱 ---------------- */
/* 헤더 끝(\r\n\r\n)까지 읽고, Content-Length 만큼 본문을 읽는다.
 * 성공 0, 실패 시 HTTP 오류 코드 반환 (연결이 그냥 끊겼으면 -1) */
static int read_request(int fd, struct request *req)
{
    char buf[HDR_MAX + 1];
    size_t len = 0;
    char *end = NULL;

    while (!end) {
        if (len == HDR_MAX) return 400;
        ssize_t n = recv(fd, buf + len, HDR_MAX - len, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        len += n;
        buf[len] = '\0';
        end = strstr(buf, "\r\n\r\n");
    }
    size_t hdr_len = end - buf + 4;

    /* 요청 줄: METHOD SP TARGET SP VERSION */
    char *line_end = strstr(buf, "\r\n");
    *line_end = '\0';
    if (sscanf(buf, "%15s %2047s %15s", req->method, req->target, req->version) != 3)
        return 400;
    if (strncmp(req->version, "HTTP/", 5) != 0)
        return 400;

    /* 헤더들 */
    req->content_length = 0;
    req->content_type[0] = '\0';
    char *line = line_end + 2;
    while (line < buf + hdr_len - 2) {
        char *eol = strstr(line, "\r\n");
        *eol = '\0';
        char *colon = strchr(line, ':');
        if (colon) {
            *colon = '\0';
            char *val = colon + 1;
            while (*val == ' ' || *val == '\t') val++;
            if (!strcasecmp(line, "Content-Length"))
                req->content_length = strtol(val, NULL, 10);
            else if (!strcasecmp(line, "Content-Type"))
                snprintf(req->content_type, sizeof req->content_type, "%s", val);
        }
        line = eol + 2;
    }
    if (req->content_length < 0) return 400;
    if (req->content_length > BODY_MAX) return 413;

    /* 경로와 쿼리 분리 */
    char *q = strchr(req->target, '?');
    if (q) {
        snprintf(req->query, sizeof req->query, "%s", q + 1);
        *q = '\0';
    } else {
        req->query[0] = '\0';
    }
    url_decode(req->path, req->target, sizeof req->path);
    if (q) *q = '?';

    /* 본문: 헤더와 함께 이미 받은 부분 + 나머지 */
    req->body = NULL;
    if (req->content_length > 0) {
        req->body = malloc(req->content_length + 1);
        size_t have = len - hdr_len;
        if (have > (size_t)req->content_length) have = req->content_length;
        memcpy(req->body, buf + hdr_len, have);
        while (have < (size_t)req->content_length) {
            ssize_t n = recv(fd, req->body + have, req->content_length - have, 0);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return -1;
            have += n;
        }
        req->body[req->content_length] = '\0';
    }
    return 0;
}

/* ---------------- 정적 파일 (GET) ---------------- */
static void serve_file(int fd, struct request *req, int head_only)
{
    char full[PATH_MAX + sizeof req->path + 16];   /* docroot + 경로 + "/index.html" */
    struct stat st;

    snprintf(full, sizeof full, "%s%s", docroot, req->path);
    if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) {
        size_t l = strlen(full);
        snprintf(full + l, sizeof full - l, "%sindex.html", full[l - 1] == '/' ? "" : "/");
    }
    if (stat(full, &st) < 0 || !S_ISREG(st.st_mode)) {
        send_error(fd, 404, "요청한 파일을 찾을 수 없습니다.");
        log_msg("%s %s %s -> 404", req->peer, req->method, req->target);
        return;
    }
    int ffd = open(full, O_RDONLY);
    if (ffd < 0) {
        send_error(fd, 403, "파일을 열 수 없습니다.");
        return;
    }
    char hdr[512];
    int n = snprintf(hdr, sizeof hdr,
                     "HTTP/1.1 200 OK\r\nServer: lab3-webserver\r\n"
                     "Content-Type: %s\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n",
                     mime_type(full), (long long)st.st_size);
    write_all(fd, hdr, n);
    if (!head_only) {
        char buf[8192];
        ssize_t r;
        while ((r = read(ffd, buf, sizeof buf)) > 0)
            if (write_all(fd, buf, r) < 0) break;
    }
    close(ffd);
    log_msg("%s %s %s -> 200 (%lld bytes)", req->peer, req->method, req->target, (long long)st.st_size);
}

/* ---------------- 내장 POST 핸들러 ---------------- */
static void html_escape_append(char *dst, size_t cap, const char *src)
{
    size_t j = strlen(dst);
    for (; *src && j + 7 < cap; src++) {
        const char *rep = NULL;
        switch (*src) {
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '&': rep = "&amp;"; break;
        case '"': rep = "&quot;"; break;
        }
        if (rep) { strcpy(dst + j, rep); j += strlen(rep); }
        else dst[j++] = *src;
    }
    dst[j] = '\0';
}

static void serve_echo(int fd, struct request *req)
{
    size_t cap = 4096 + (req->body ? req->content_length * 6 : 0);
    char *page = malloc(cap);
    snprintf(page, cap,
             "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>POST echo</title></head><body>"
             "<h1>서버 내장 POST 처리 결과</h1><ul><li>Method: %s</li><li>Content-Type: ",
             req->method);
    html_escape_append(page, cap, req->content_type[0] ? req->content_type : "(없음)");
    snprintf(page + strlen(page), cap - strlen(page),
             "</li><li>Content-Length: %ld</li></ul><h2>Body</h2><pre>", req->content_length);
    html_escape_append(page, cap, req->body ? req->body : "");
    strncat(page, "</pre><p><a href=\"/\">처음으로</a></p></body></html>\n", cap - strlen(page) - 1);
    send_response(fd, 200, "text/html; charset=utf-8", page, strlen(page));
    log_msg("%s %s %s -> 200 (echo, body %ld bytes)", req->peer, req->method, req->target, req->content_length);
    free(page);
}

/* ---------------- CGI ---------------- */
static void serve_cgi(int fd, struct request *req)
{
    const char *script = req->path + strlen("/cgi-bin/");
    char prog[PATH_MAX + sizeof req->path];
    struct stat st;

    if (*script == '\0' || strchr(script, '/')) {
        send_error(fd, 404, "CGI 프로그램 이름이 올바르지 않습니다.");
        return;
    }
    snprintf(prog, sizeof prog, "%s/%s", cgidir, script);
    if (stat(prog, &st) < 0 || !S_ISREG(st.st_mode)) {
        send_error(fd, 404, "CGI 프로그램이 없습니다.");
        log_msg("%s %s %s -> 404", req->peer, req->method, req->target);
        return;
    }
    if (access(prog, X_OK) < 0) {
        send_error(fd, 403, "CGI 프로그램에 실행 권한이 없습니다.");
        return;
    }

    /* CGI 환경변수 (fork 전에 만들어 두고 자식은 execve 만 호출한다) */
    char *envp[16];
    int ei = 0;
#define ADD_ENV(...) do { char *e_; if (asprintf(&e_, __VA_ARGS__) >= 0) envp[ei++] = e_; } while (0)
    ADD_ENV("GATEWAY_INTERFACE=CGI/1.1");
    ADD_ENV("SERVER_SOFTWARE=lab3-webserver");
    ADD_ENV("SERVER_PROTOCOL=%s", req->version);
    ADD_ENV("SERVER_PORT=%d", server_port);
    ADD_ENV("REQUEST_METHOD=%s", req->method);
    ADD_ENV("SCRIPT_NAME=%s", req->path);
    ADD_ENV("QUERY_STRING=%s", req->query);
    ADD_ENV("CONTENT_LENGTH=%ld", req->content_length);
    ADD_ENV("CONTENT_TYPE=%s", req->content_type);
    ADD_ENV("REMOTE_ADDR=%s", req->peer);
    ADD_ENV("PATH=/usr/local/bin:/usr/bin:/bin");
#undef ADD_ENV
    envp[ei] = NULL;

    /* O_CLOEXEC: 다른 쓰레드가 동시에 fork 한 CGI 에 파이프가 새어 나가지 않도록 */
    int in_pipe[2], out_pipe[2];
    if (pipe2(in_pipe, O_CLOEXEC) < 0 || pipe2(out_pipe, O_CLOEXEC) < 0) {
        send_error(fd, 500, "pipe 실패");
        for (int i = 0; envp[i]; i++) free(envp[i]);
        return;
    }

    pid_t pid = fork();
    if (pid < 0) {
        send_error(fd, 500, "fork 실패");
        close(in_pipe[0]); close(in_pipe[1]); close(out_pipe[0]); close(out_pipe[1]);
        for (int i = 0; envp[i]; i++) free(envp[i]);
        return;
    }
    if (pid == 0) {                                   /* 자식: CGI 실행 */
        dup2(in_pipe[0], STDIN_FILENO);               /* dup2 된 fd 는 CLOEXEC 가 해제됨 */
        dup2(out_pipe[1], STDOUT_FILENO);
        execve(prog, (char *[]){ prog, NULL }, envp);
        static const char msg[] = "Status: 500\r\nContent-Type: text/plain\r\n\r\nexec failed\n";
        (void)!write(STDOUT_FILENO, msg, sizeof msg - 1);
        _exit(127);
    }
    for (int i = 0; envp[i]; i++) free(envp[i]);

    /* 부모: 본문을 CGI 표준입력으로 쓰고, 표준출력을 모두 읽는다 */
    close(in_pipe[0]);
    close(out_pipe[1]);
    if (req->body)
        (void)!write(in_pipe[1], req->body, req->content_length);  /* 본문 ≤ 1MB */
    close(in_pipe[1]);

    size_t cap = 65536, len = 0;
    char *out = malloc(cap);
    ssize_t n;
    while ((n = read(out_pipe[0], out + len, cap - len)) > 0) {
        len += n;
        if (len == cap) out = realloc(out, cap *= 2);
    }
    close(out_pipe[0]);
    int wstatus;
    waitpid(pid, &wstatus, 0);

    /* CGI 출력 = 헤더 + 빈 줄 + 본문. 헤더 끝 위치를 찾는다 (\r\n\r\n 또는 \n\n) */
    char *sep = NULL;
    size_t seplen = 0;
    for (size_t i = 0; i + 1 < len; i++) {
        if (out[i] == '\n' && out[i + 1] == '\n') { sep = out + i; seplen = 2; break; }
        if (i + 3 < len && !memcmp(out + i, "\r\n\r\n", 4)) { sep = out + i; seplen = 4; break; }
    }
    if (!sep) {
        send_error(fd, 500, "CGI 출력에 헤더가 없습니다.");
        log_msg("%s %s %s -> 500 (bad CGI output)", req->peer, req->method, req->target);
        free(out);
        return;
    }

    /* CGI 헤더를 HTTP 헤더로 변환. Status: 헤더가 있으면 상태 코드로 사용 */
    int code = 200;
    char headers[4096] = "";
    char *h = out;
    while (h < sep) {
        char *eol = memchr(h, '\n', sep - h);
        if (!eol) eol = sep;
        size_t l = eol - h;
        if (l && h[l - 1] == '\r') l--;
        if (l >= 7 && !strncasecmp(h, "Status:", 7)) {
            code = atoi(h + 7);
        } else if (l > 0 && strlen(headers) + l + 3 < sizeof headers) {
            strncat(headers, h, l);
            strcat(headers, "\r\n");
        }
        h = eol + 1;
    }
    char *body = sep + seplen;
    size_t body_len = len - (body - out);

    char status[1024];
    int sn = snprintf(status, sizeof status,
                      "HTTP/1.1 %d %s\r\nServer: lab3-webserver\r\nContent-Length: %zu\r\n"
                      "Connection: close\r\n",
                      code, status_text(code), body_len);
    write_all(fd, status, sn);
    write_all(fd, headers, strlen(headers));
    write_all(fd, "\r\n", 2);
    write_all(fd, body, body_len);
    log_msg("%s %s %s -> %d (CGI %s, exit %d)", req->peer, req->method, req->target, code,
            script, WIFEXITED(wstatus) ? WEXITSTATUS(wstatus) : -1);
    free(out);
}

/* ---------------- 연결 처리 쓰레드 ---------------- */
struct conn {
    int fd;
    struct sockaddr_in addr;
};

static void *handle_conn(void *arg)
{
    struct conn *c = arg;
    struct request req;
    memset(&req, 0, sizeof req);
    inet_ntop(AF_INET, &c->addr.sin_addr, req.peer, sizeof req.peer);

    struct timeval tv = { .tv_sec = 10 };              /* 느린 클라이언트 대비 */
    setsockopt(c->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    int rc = read_request(c->fd, &req);
    if (rc > 0) {
        send_error(c->fd, rc, "요청을 처리할 수 없습니다.");
        log_msg("%s bad request -> %d", req.peer, rc);
    } else if (rc == 0) {
        int is_get = !strcmp(req.method, "GET");
        int is_head = !strcmp(req.method, "HEAD");
        int is_post = !strcmp(req.method, "POST");

        if (req.path[0] != '/' || strstr(req.path, "..")) {
            send_error(c->fd, 403, "허용되지 않는 경로입니다.");
            log_msg("%s %s %s -> 403", req.peer, req.method, req.target);
        } else if (!is_get && !is_head && !is_post) {
            send_error(c->fd, 501, "GET, HEAD, POST 만 지원합니다.");
            log_msg("%s %s %s -> 501", req.peer, req.method, req.target);
        } else if (!strncmp(req.path, "/cgi-bin/", 9) && !is_head) {
            serve_cgi(c->fd, &req);
        } else if (!strcmp(req.path, "/echo") && (is_post || is_get)) {
            serve_echo(c->fd, &req);
        } else if (is_post) {
            send_error(c->fd, 405, "정적 파일에는 POST 할 수 없습니다. /cgi-bin/ 또는 /echo 를 사용하세요.");
            log_msg("%s %s %s -> 405", req.peer, req.method, req.target);
        } else {
            serve_file(c->fd, &req, is_head);
        }
    }
    free(req.body);
    close(c->fd);
    free(c);
    return NULL;
}

int main(int argc, char *argv[])
{
    if (argc > 1) server_port = atoi(argv[1]);
    if (argc > 2) snprintf(docroot, sizeof docroot, "%s", argv[2]);
    if (argc > 3) snprintf(cgidir, sizeof cgidir, "%s", argv[3]);
    /* 끝의 '/' 제거 */
    size_t l = strlen(docroot);
    if (l > 1 && docroot[l - 1] == '/') docroot[l - 1] = '\0';

    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN);

    int lfd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int on = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(server_port),
                                .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }
    if (listen(lfd, 64) < 0) { perror("listen"); return 1; }
    log_msg("웹 서버 시작: http://localhost:%d/  (docroot=%s, cgi=%s)", server_port, docroot, cgidir);

    for (;;) {
        struct conn *c = malloc(sizeof *c);
        socklen_t alen = sizeof c->addr;
        c->fd = accept4(lfd, (struct sockaddr *)&c->addr, &alen, SOCK_CLOEXEC);
        if (c->fd < 0) {
            free(c);
            if (errno != EINTR) perror("accept");
            continue;
        }
        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_conn, c) != 0) {
            close(c->fd);
            free(c);
            continue;
        }
        pthread_detach(tid);
    }
}
