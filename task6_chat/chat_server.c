/*
 * 과제 6. epoll 기반 다중 클라이언트 채팅 서버
 *
 *  - 단일 쓰레드 + epoll 로 리스닝 소켓과 모든 클라이언트 소켓을 감시
 *  - 클라이언트별 수신 버퍼에 쌓아 두었다가 '\n' 단위로 한 줄씩 처리
 *    (TCP 는 메시지 경계가 없으므로 부분 수신/여러 줄 동시 수신을 처리해야 함)
 *  - 명령어:  /nick 이름   닉네임 변경
 *             /who         접속자 목록
 *             /quit        종료
 *    그 외 입력은 "[닉네임] 메시지" 형태로 다른 모든 사용자에게 전달
 *
 * 사용법: ./chat_server [port]   (기본 9100)
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 64
#define MAX_EVENTS  64
#define BUF_SIZE    2048
#define NICK_LEN    32

struct client {
    int fd;                     /* -1 이면 빈 슬롯 */
    char nick[NICK_LEN];
    char buf[BUF_SIZE];
    size_t len;
};

static struct client clients[MAX_CLIENTS];
static int epfd;

static void send_to(struct client *c, const char *fmt, ...)
{
    char msg[BUF_SIZE + 128];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof msg - 1) n = sizeof msg - 1;
    send(c->fd, msg, n, MSG_NOSIGNAL);
}

/* except 를 제외한 모든 클라이언트에게 전송 (except == NULL 이면 전원) */
static void broadcast(struct client *except, const char *fmt, ...)
{
    char msg[BUF_SIZE + 128];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof msg - 1) n = sizeof msg - 1;
    printf("%.*s", n, msg);                    /* 서버 로그 */
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].fd >= 0 && &clients[i] != except)
            send(clients[i].fd, msg, n, MSG_NOSIGNAL);
}

static int nick_in_use(const char *nick)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].fd >= 0 && strcmp(clients[i].nick, nick) == 0)
            return 1;
    return 0;
}

static void drop_client(struct client *c)
{
    epoll_ctl(epfd, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    c->fd = -1;
    broadcast(NULL, "*** %s 님이 퇴장했습니다.\n", c->nick);
}

static void accept_client(int lfd)
{
    struct sockaddr_in addr;
    socklen_t alen = sizeof addr;
    int fd = accept(lfd, (struct sockaddr *)&addr, &alen);
    if (fd < 0) { perror("accept"); return; }

    struct client *c = NULL;
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].fd < 0) { c = &clients[i]; break; }
    if (!c) {
        const char *full = "*** 서버가 가득 찼습니다.\n";
        send(fd, full, strlen(full), MSG_NOSIGNAL);
        close(fd);
        return;
    }
    c->fd = fd;
    c->len = 0;
    snprintf(c->nick, sizeof c->nick, "guest%d", fd);

    struct epoll_event ev = { .events = EPOLLIN, .data.ptr = c };
    epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);

    printf("접속: %s:%d (fd=%d)\n", inet_ntoa(addr.sin_addr), ntohs(addr.sin_port), fd);
    send_to(c, "*** 채팅 서버에 오신 것을 환영합니다. 당신의 닉네임은 %s 입니다.\n"
               "*** 명령어: /nick 이름, /who, /quit\n", c->nick);
    broadcast(c, "*** %s 님이 입장했습니다.\n", c->nick);
}

/* 한 줄 처리. 연결을 끊어야 하면 0 반환 */
static int handle_line(struct client *c, char *line)
{
    size_t n = strlen(line);
    if (n && line[n - 1] == '\r') line[--n] = '\0';   /* telnet/nc 의 CRLF 대응 */
    if (n == 0) return 1;

    if (strncmp(line, "/nick ", 6) == 0) {
        char *nick = line + 6;
        while (*nick == ' ') nick++;
        if (*nick == '\0' || strlen(nick) >= NICK_LEN || strchr(nick, ' ')) {
            send_to(c, "*** 닉네임은 공백 없이 1~%d자여야 합니다.\n", NICK_LEN - 1);
        } else if (nick_in_use(nick)) {
            send_to(c, "*** '%s' 은(는) 이미 사용 중입니다.\n", nick);
        } else {
            char old[NICK_LEN];
            strcpy(old, c->nick);
            strcpy(c->nick, nick);
            broadcast(NULL, "*** %s 님의 닉네임이 %s (으)로 바뀌었습니다.\n", old, c->nick);
        }
    } else if (strcmp(line, "/who") == 0) {
        char list[BUF_SIZE] = "";
        int cnt = 0;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].fd < 0) continue;
            if (strlen(list) + NICK_LEN + 2 >= sizeof list) break;
            strcat(list, " ");
            strcat(list, clients[i].nick);
            cnt++;
        }
        send_to(c, "*** 접속자 %d명:%s\n", cnt, list);
    } else if (strcmp(line, "/quit") == 0) {
        send_to(c, "*** 안녕히 가세요.\n");
        return 0;
    } else if (line[0] == '/') {
        send_to(c, "*** 알 수 없는 명령어: %s\n", line);
    } else {
        broadcast(c, "[%s] %s\n", c->nick, line);
    }
    return 1;
}

static void read_client(struct client *c)
{
    ssize_t n = recv(c->fd, c->buf + c->len, sizeof c->buf - 1 - c->len, 0);
    if (n <= 0) {                                /* 정상 종료 또는 오류 */
        if (n < 0 && errno == EINTR) return;
        drop_client(c);
        return;
    }
    c->len += n;
    c->buf[c->len] = '\0';

    char *start = c->buf, *nl;
    while ((nl = strchr(start, '\n')) != NULL) {
        *nl = '\0';
        if (!handle_line(c, start)) { drop_client(c); return; }
        start = nl + 1;
    }
    /* 처리하지 못한 나머지(줄의 앞부분)를 버퍼 앞으로 당긴다 */
    c->len = strlen(start);
    memmove(c->buf, start, c->len + 1);
    if (c->len == sizeof c->buf - 1) {           /* 너무 긴 줄: 그대로 처리 */
        if (!handle_line(c, c->buf)) { drop_client(c); return; }
        c->len = 0;
    }
}

int main(int argc, char *argv[])
{
    int port = argc > 1 ? atoi(argv[1]) : 9100;
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN);

    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = -1;

    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    int on = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(port),
                                .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(lfd, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }
    if (listen(lfd, 16) < 0) { perror("listen"); return 1; }

    epfd = epoll_create1(0);
    struct epoll_event ev = { .events = EPOLLIN, .data.ptr = NULL };  /* NULL = 리스닝 소켓 */
    epoll_ctl(epfd, EPOLL_CTL_ADD, lfd, &ev);
    printf("채팅 서버 시작 (port %d, epoll)\n", port);

    struct epoll_event events[MAX_EVENTS];
    for (;;) {
        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++) {
            struct client *c = events[i].data.ptr;
            if (c == NULL)
                accept_client(lfd);
            else if (c->fd >= 0)
                read_client(c);
        }
    }
    close(lfd);
    return 0;
}
