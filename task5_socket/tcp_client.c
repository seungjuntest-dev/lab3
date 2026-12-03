/*
 * 과제 5. 소켓 기초 - TCP 에코 클라이언트
 * getaddrinfo 로 호스트 이름을 해석한 뒤 connect, 표준입력 한 줄씩 전송
 *
 * 사용법: ./tcp_client [host] [port]   (기본 127.0.0.1 9000)
 */
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    const char *port = argc > 2 ? argv[2] : "9000";

    struct addrinfo hints = {0}, *res, *rp;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    int err = getaddrinfo(host, port, &hints, &res);
    if (err) { fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(err)); return 1; }

    int fd = -1;
    for (rp = res; rp; rp = rp->ai_next) {
        fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) { perror("connect"); return 1; }
    printf("%s:%s 에 연결됨. 메시지를 입력하세요 (Ctrl+D 종료)\n", host, port);

    char line[1024], reply[1024];
    while (fgets(line, sizeof line, stdin)) {
        size_t len = strlen(line);
        if (write(fd, line, len) < 0) { perror("write"); break; }
        size_t got = 0;                         /* 보낸 만큼 다 받을 때까지 읽는다 */
        while (got < len) {
            ssize_t n = read(fd, reply + got, sizeof reply - got);
            if (n <= 0) { printf("서버 연결 종료\n"); close(fd); return 0; }
            got += n;
        }
        printf("echo: %.*s", (int)got, reply);
    }
    close(fd);
    return 0;
}
