/*
 * 과제 4. 부모/자식 쓰레드가 1초마다 번갈아 "hello child" / "hello parent" 출력
 *
 *  - 이진 플래그 turn 하나로 누구의 차례인지 표시 (CHILD=0, PARENT=1)
 *  - 뮤텍스: turn 에 대한 상호 배제
 *  - 조건변수: 내 차례가 될 때까지 대기 / 차례를 넘길 때 상대를 깨움
 *
 * 사용법: ./hello_turn [반복횟수]   (기본 5회, 0 이면 Ctrl+C 까지 무한 반복)
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

enum { CHILD = 0, PARENT = 1 };

static int turn = CHILD;                       /* 이진 플래그 */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static int repeat = 5;

static void take_turns(int me, const char *msg)
{
    for (int i = 0; repeat == 0 || i < repeat; i++) {
        pthread_mutex_lock(&lock);
        while (turn != me)                     /* 내 차례가 아니면 대기 */
            pthread_cond_wait(&cond, &lock);
        pthread_mutex_unlock(&lock);

        sleep(1);                              /* 1초에 한 번 */
        printf("%s\n", msg);

        pthread_mutex_lock(&lock);
        turn = !me;                            /* 차례를 상대에게 넘긴다 */
        pthread_cond_signal(&cond);
        pthread_mutex_unlock(&lock);
    }
}

static void *child(void *arg)
{
    (void)arg;
    take_turns(CHILD, "hello child");
    return NULL;
}

int main(int argc, char *argv[])
{
    pthread_t tid;

    if (argc > 1)
        repeat = atoi(argv[1]);
    setvbuf(stdout, NULL, _IOLBF, 0);

    pthread_create(&tid, NULL, child, NULL);   /* 자식 쓰레드 */
    take_turns(PARENT, "hello parent");        /* 부모(메인) 쓰레드 */
    pthread_join(tid, NULL);
    return 0;
}
