/*
 * 과제 5. 소켓 기초 - UDP 에코 클라이언트
 * 2초 수신 타임아웃(SO_RCVTIMEO)으로 패킷 손실 시 무한 대기를 막는다.
 *
 * 사용법: ./udp_client [ip] [port]   (기본 127.0.0.1 9001)
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    const char *ip = argc > 1 ? argv[1] : "127.0.0.1";
    int port = argc > 2 ? atoi(argv[2]) : 9001;

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }
    struct timeval tv = { .tv_sec = 2 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    struct sockaddr_in srv = {0};
    srv.sin_family = AF_INET;
    srv.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &srv.sin_addr) != 1) { fprintf(stderr, "잘못된 IP\n"); return 1; }

    printf("UDP %s:%d 로 전송. 메시지를 입력하세요 (Ctrl+D 종료)\n", ip, port);
    char line[1500];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = '\0';
        sendto(fd, line, strlen(line), 0, (struct sockaddr *)&srv, sizeof srv);
        char buf[1500];
        ssize_t n = recvfrom(fd, buf, sizeof buf, 0, NULL, NULL);
        if (n < 0) printf("응답 없음 (타임아웃)\n");
        else printf("echo: %.*s\n", (int)n, buf);
    }
    close(fd);
    return 0;
}
