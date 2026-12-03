/*
 * 과제 3. 제한 버퍼(Bounded Buffer)를 이용한 생산자-소비자 문제
 *
 *  - 원형 큐 + 뮤텍스 1개 + 조건변수 2개(not_full, not_empty)
 *  - 생산자/소비자 쓰레드 수를 각각 자유롭게(2개 이상 포함) 지정 가능
 *  - 모든 생산자가 끝나면 done 플래그를 세우고 broadcast 하여
 *    버퍼가 빌 때까지 소비한 뒤 소비자들이 정상 종료한다.
 *  - 종료 후 생산/소비 개수와 합계를 비교하여 데이터 손실·중복이 없는지 검증
 *
 * 사용법: ./bounded_buffer [-p 생산자수] [-c 소비자수] [-n 생산자당개수] [-s 버퍼크기] [-v]
 *   예)   ./bounded_buffer -p 3 -c 2 -n 10 -s 5 -v
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

typedef struct {
    int *items;
    int size;           /* 버퍼 용량 */
    int count;          /* 현재 들어있는 개수 */
    int in, out;        /* 넣을 위치, 꺼낼 위치 */
    int done;           /* 모든 생산자가 끝났는가 */
    pthread_mutex_t lock;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} bbuf_t;

static void bbuf_init(bbuf_t *b, int size)
{
    b->items = calloc(size, sizeof(int));
    b->size = size;
    b->count = b->in = b->out = b->done = 0;
    pthread_mutex_init(&b->lock, NULL);
    pthread_cond_init(&b->not_full, NULL);
    pthread_cond_init(&b->not_empty, NULL);
}

static void bbuf_destroy(bbuf_t *b)
{
    free(b->items);
    pthread_mutex_destroy(&b->lock);
    pthread_cond_destroy(&b->not_full);
    pthread_cond_destroy(&b->not_empty);
}

/* 버퍼가 가득 차 있으면 빈 자리가 생길 때까지 대기 */
static void bbuf_put(bbuf_t *b, int item)
{
    pthread_mutex_lock(&b->lock);
    while (b->count == b->size)
        pthread_cond_wait(&b->not_full, &b->lock);
    b->items[b->in] = item;
    b->in = (b->in + 1) % b->size;
    b->count++;
    pthread_cond_signal(&b->not_empty);
    pthread_mutex_unlock(&b->lock);
}

/* 꺼낸 경우 1, 버퍼가 비었고 생산이 끝났으면 0 반환 */
static int bbuf_get(bbuf_t *b, int *item)
{
    pthread_mutex_lock(&b->lock);
    while (b->count == 0 && !b->done)
        pthread_cond_wait(&b->not_empty, &b->lock);
    if (b->count == 0) {                /* done && empty */
        pthread_mutex_unlock(&b->lock);
        return 0;
    }
    *item = b->items[b->out];
    b->out = (b->out + 1) % b->size;
    b->count--;
    pthread_cond_signal(&b->not_full);
    pthread_mutex_unlock(&b->lock);
    return 1;
}

static void bbuf_finish(bbuf_t *b)
{
    pthread_mutex_lock(&b->lock);
    b->done = 1;
    pthread_cond_broadcast(&b->not_empty);   /* 대기 중인 소비자를 모두 깨운다 */
    pthread_mutex_unlock(&b->lock);
}

/* ------------------------------------------------------------------ */
static bbuf_t buf;
static int nper = 20;          /* 생산자 1개가 만드는 아이템 수 */
static int verbose;

struct worker {
    int id;
    long count;                /* 생산/소비한 개수 */
    long sum;                  /* 생산/소비한 값의 합 */
    pthread_t tid;
};

static void *producer(void *p)
{
    struct worker *w = p;
    for (int i = 0; i < nper; i++) {
        int item = w->id * 100000 + i;      /* 생산자별로 고유한 값 */
        bbuf_put(&buf, item);
        w->count++;
        w->sum += item;
        if (verbose) printf("생산자 %d -> %d\n", w->id, item);
        usleep(rand() % 1000);
    }
    return NULL;
}

static void *consumer(void *p)
{
    struct worker *w = p;
    int item;
    while (bbuf_get(&buf, &item)) {
        w->count++;
        w->sum += item;
        if (verbose) printf("        소비자 %d <- %d\n", w->id, item);
        usleep(rand() % 1500);
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    int np = 2, nc = 2, size = 5, opt;

    while ((opt = getopt(argc, argv, "p:c:n:s:v")) != -1) {
        switch (opt) {
        case 'p': np = atoi(optarg); break;
        case 'c': nc = atoi(optarg); break;
        case 'n': nper = atoi(optarg); break;
        case 's': size = atoi(optarg); break;
        case 'v': verbose = 1; break;
        default:
            fprintf(stderr, "usage: %s [-p producers] [-c consumers] [-n items] [-s bufsize] [-v]\n", argv[0]);
            return 1;
        }
    }
    if (np < 1 || nc < 1 || nper < 0 || size < 1) {
        fprintf(stderr, "잘못된 인자\n");
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    srand(1234);
    printf("생산자 %d개, 소비자 %d개, 생산자당 %d개, 버퍼 크기 %d\n\n", np, nc, nper, size);

    bbuf_init(&buf, size);
    struct worker *prod = calloc(np, sizeof *prod);
    struct worker *cons = calloc(nc, sizeof *cons);

    for (int i = 0; i < nc; i++) {
        cons[i].id = i;
        pthread_create(&cons[i].tid, NULL, consumer, &cons[i]);
    }
    for (int i = 0; i < np; i++) {
        prod[i].id = i;
        pthread_create(&prod[i].tid, NULL, producer, &prod[i]);
    }

    for (int i = 0; i < np; i++)
        pthread_join(prod[i].tid, NULL);
    bbuf_finish(&buf);                       /* 생산 종료 알림 */
    for (int i = 0; i < nc; i++)
        pthread_join(cons[i].tid, NULL);

    long pc = 0, ps = 0, cc = 0, cs = 0;
    printf("\n===== 결과 =====\n");
    for (int i = 0; i < np; i++) {
        printf("생산자 %d: %ld개 생산\n", i, prod[i].count);
        pc += prod[i].count; ps += prod[i].sum;
    }
    for (int i = 0; i < nc; i++) {
        printf("소비자 %d: %ld개 소비\n", i, cons[i].count);
        cc += cons[i].count; cs += cons[i].sum;
    }
    printf("총 생산 %ld개 (합 %ld) / 총 소비 %ld개 (합 %ld) -> %s\n",
           pc, ps, cc, cs, (pc == cc && ps == cs) ? "OK (손실/중복 없음)" : "ERROR");

    free(prod);
    free(cons);
    bbuf_destroy(&buf);
    return (pc == cc && ps == cs) ? 0 : 1;
}
