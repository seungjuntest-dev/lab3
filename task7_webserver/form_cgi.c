/*
 * 과제 7. C 로 작성한 CGI 프로그램 (빌드 결과: cgi-bin/form.cgi)
 *
 *  - REQUEST_METHOD 가 POST 이면 표준입력에서 CONTENT_LENGTH 만큼 본문을 읽고,
 *    GET 이면 QUERY_STRING 을 사용한다.
 *  - application/x-www-form-urlencoded 형식(key=value&key=value, '+'=공백, %XX)을
 *    디코딩하여 표로 보여 준다.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void url_decode(char *s)
{
    char *o = s;
    for (; *s; s++) {
        if (*s == '+') {
            *o++ = ' ';
        } else if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char hex[3] = { s[1], s[2], 0 };
            *o++ = (char)strtol(hex, NULL, 16);
            s += 2;
        } else {
            *o++ = *s;
        }
    }
    *o = '\0';
}

static void html_print(const char *s)
{
    for (; *s; s++) {
        switch (*s) {
        case '<': fputs("&lt;", stdout); break;
        case '>': fputs("&gt;", stdout); break;
        case '&': fputs("&amp;", stdout); break;
        case '"': fputs("&quot;", stdout); break;
        case '\n': fputs("<br>", stdout); break;
        case '\r': break;
        default: putchar(*s);
        }
    }
}

int main(void)
{
    const char *method = getenv("REQUEST_METHOD");
    const char *clen = getenv("CONTENT_LENGTH");
    char *data = NULL;

    if (method && strcmp(method, "POST") == 0) {
        long n = clen ? strtol(clen, NULL, 10) : 0;
        if (n < 0 || n > 1024 * 1024) n = 0;
        data = calloc(n + 1, 1);
        size_t got = 0;
        while (got < (size_t)n) {
            size_t r = fread(data + got, 1, n - got, stdin);
            if (r == 0) break;
            got += r;
        }
    } else {
        const char *q = getenv("QUERY_STRING");
        data = strdup(q ? q : "");
    }

    printf("Content-Type: text/html; charset=utf-8\r\n\r\n");
    printf("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>form.cgi</title>"
           "<link rel=\"stylesheet\" href=\"/style.css\"></head><body>\n");
    printf("<h1>C CGI: 폼 데이터 처리 결과</h1>\n");
    printf("<p>METHOD = %s, CONTENT_LENGTH = %s, CONTENT_TYPE = ",
           method ? method : "-", clen ? clen : "-");
    html_print(getenv("CONTENT_TYPE") ? getenv("CONTENT_TYPE") : "-");
    printf("</p>\n<p>원본 데이터: <code>");
    html_print(data);
    printf("</code></p>\n<table border=\"1\" cellpadding=\"4\"><tr><th>이름</th><th>값</th></tr>\n");

    char *save = NULL;
    for (char *pair = strtok_r(data, "&", &save); pair; pair = strtok_r(NULL, "&", &save)) {
        char *eq = strchr(pair, '=');
        char *val = "";
        if (eq) { *eq = '\0'; val = eq + 1; }
        url_decode(pair);
        url_decode(val);
        printf("<tr><td>");
        html_print(pair);
        printf("</td><td>");
        html_print(val);
        printf("</td></tr>\n");
    }
    printf("</table>\n<p><a href=\"/\">처음으로</a></p></body></html>\n");
    free(data);
    return 0;
}
