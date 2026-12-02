/*
 * 과제 2. 쓰레드 관련 함수 연습
 *
 *  1) pthread_create / pthread_join  : 인자 전달과 반환값 받기
 *  2) pthread_mutex                   : 경쟁 조건(race condition)과 상호 배제 비교
 *  3) pthread_detach / pthread_self   : 분리(detached) 쓰레드
 *  4) pthread_once                    : 한 번만 실행되는 초기화
 *  5) POSIX 세마포어 (sem_t)          : 동시에 들어갈 수 있는 쓰레드 수 제한
 *
 * 빌드: make      실행: ./thread_basic
 */
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define NTHREADS 4
#define LOOPS    1000000

/* ---------- 1) 인자 전달과 반환값 ---------- */
struct sum_arg {
    int id;
    long from, to;          /* [from, to] 구간의 합을 구한다 */
};

static void *partial_sum(void *p)
{
    struct sum_arg *a = p;
    long *result = malloc(sizeof(long));
    *result = 0;
    for (long i = a->from; i <= a->to; i++)
        *result += i;
    printf("  [thread %d] %ld ~ %ld 합 = %ld\n", a->id, a->from, a->to, *result);
    return result;          /* pthread_join 으로 회수 */
}

static void demo_create_join(void)
{
    pthread_t tid[NTHREADS];
    struct sum_arg args[NTHREADS];
    long total = 0, n = 1000;

    printf("1) pthread_create/join: 1~%ld 의 합을 %d개 쓰레드로 나누어 계산\n", n, NTHREADS);
    for (int i = 0; i < NTHREADS; i++) {
        args[i].id = i;
        args[i].from = i * (n / NTHREADS) + 1;
        args[i].to = (i + 1) * (n / NTHREADS);
        pthread_create(&tid[i], NULL, partial_sum, &args[i]);
    }
    for (int i = 0; i < NTHREADS; i++) {
        void *ret;
        pthread_join(tid[i], &ret);
        total += *(long *)ret;
        free(ret);
    }
    printf("  전체 합 = %ld (기대값 %ld)\n\n", total, n * (n + 1) / 2);
}

/* ---------- 2) 경쟁 조건 vs 뮤텍스 ---------- */
static volatile long counter;   /* volatile: 최적화로 루프가 합쳐지는 것을 막아 경쟁 조건이 드러나게 함 */
static pthread_mutex_t counter_lock = PTHREAD_MUTEX_INITIALIZER;

static void *inc_unsafe(void *p)
{
    (void)p;
    for (int i = 0; i < LOOPS; i++)
        counter++;                      /* 보호되지 않은 read-modify-write */
    return NULL;
}

static void *inc_safe(void *p)
{
    (void)p;
    for (int i = 0; i < LOOPS; i++) {
        pthread_mutex_lock(&counter_lock);
        counter++;
        pthread_mutex_unlock(&counter_lock);
    }
    return NULL;
}

static void run_counter(void *(*fn)(void *), const char *name)
{
    pthread_t tid[NTHREADS];
    counter = 0;
    for (int i = 0; i < NTHREADS; i++)
        pthread_create(&tid[i], NULL, fn, NULL);
    for (int i = 0; i < NTHREADS; i++)
        pthread_join(tid[i], NULL);
    printf("  %-14s counter = %ld (기대값 %ld)\n", name, counter, (long)NTHREADS * LOOPS);
}

static void demo_mutex(void)
{
    printf("2) 경쟁 조건과 뮤텍스\n");
    run_counter(inc_unsafe, "뮤텍스 없음:");
    run_counter(inc_safe,   "뮤텍스 사용:");
    printf("\n");
}

/* ---------- 3) detach 쓰레드 ---------- */
static void *detached_worker(void *p)
{
    (void)p;
    pthread_detach(pthread_self());     /* 스스로 분리: join 불필요, 종료 시 자원 자동 회수 */
    printf("  분리된 쓰레드(tid=%lu) 실행 중\n", (unsigned long)pthread_self());
    return NULL;
}

static void demo_detach(void)
{
    pthread_t tid;
    printf("3) pthread_detach / pthread_self\n");
    printf("  메인 쓰레드 tid=%lu\n", (unsigned long)pthread_self());
    pthread_create(&tid, NULL, detached_worker, NULL);
    usleep(100000);                     /* 분리된 쓰레드가 출력할 시간을 준다 */
    printf("\n");
}

/* ---------- 4) pthread_once ---------- */
static pthread_once_t once = PTHREAD_ONCE_INIT;

static void init_once(void)
{
    printf("  init_once() 실행 - 여러 쓰레드가 호출해도 단 한 번만 출력됨\n");
}

static void *once_worker(void *p)
{
    pthread_once(&once, init_once);
    printf("  쓰레드 %ld 작업 완료\n", (long)p);
    return NULL;
}

static void demo_once(void)
{
    pthread_t tid[NTHREADS];
    printf("4) pthread_once\n");
    for (long i = 0; i < NTHREADS; i++)
        pthread_create(&tid[i], NULL, once_worker, (void *)i);
    for (int i = 0; i < NTHREADS; i++)
        pthread_join(tid[i], NULL);
    printf("\n");
}

/* ---------- 5) 세마포어로 동시 실행 수 제한 ---------- */
static sem_t slots;
static int inside, max_inside;
static pthread_mutex_t inside_lock = PTHREAD_MUTEX_INITIALIZER;

static void *sem_worker(void *p)
{
    long id = (long)p;
    sem_wait(&slots);
    pthread_mutex_lock(&inside_lock);
    inside++;
    if (inside > max_inside) max_inside = inside;
    printf("  쓰레드 %ld 진입 (현재 %d개 실행 중)\n", id, inside);
    pthread_mutex_unlock(&inside_lock);

    usleep(200000);

    pthread_mutex_lock(&inside_lock);
    inside--;
    pthread_mutex_unlock(&inside_lock);
    sem_post(&slots);
    return NULL;
}

static void demo_semaphore(void)
{
    enum { N = 6, LIMIT = 2 };
    pthread_t tid[N];
    printf("5) 세마포어: %d개 쓰레드 중 동시에 최대 %d개만 실행\n", N, LIMIT);
    sem_init(&slots, 0, LIMIT);
    for (long i = 0; i < N; i++)
        pthread_create(&tid[i], NULL, sem_worker, (void *)i);
    for (int i = 0; i < N; i++)
        pthread_join(tid[i], NULL);
    sem_destroy(&slots);
    printf("  최대 동시 실행 수 = %d\n", max_inside);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    demo_create_join();
    demo_mutex();
    demo_detach();
    demo_once();
    demo_semaphore();
    return 0;
}
