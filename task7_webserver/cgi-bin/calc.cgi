#!/bin/sh
# POST CGI 예제 (쉘): 표준입력에서 CONTENT_LENGTH 만큼 본문을 읽어 a, op, b 를 계산한다.
# 본문 예) a=12&op=add&b=5
body=$(head -c "${CONTENT_LENGTH:-0}")

get() { printf '%s' "$body" | tr '&' '\n' | sed -n "s/^$1=//p" | head -n 1; }
a=$(get a); b=$(get b); op=$(get op)

echo "Content-Type: text/html; charset=utf-8"

case "$a$b" in
  ''|*[!0-9-]*) echo "Status: 400"; echo ""; echo "<p>a, b 는 정수여야 합니다.</p><a href=\"/\">back</a>"; exit 0 ;;
esac

case "$op" in
  add) sym='+'; r=$((a + b)) ;;
  sub) sym='-'; r=$((a - b)) ;;
  mul) sym='*'; r=$((a * b)) ;;
  div) sym='/'; if [ "$b" -eq 0 ]; then r='0으로 나눌 수 없음'; else r=$((a / b)); fi ;;
  *)   echo "Status: 400"; echo ""; echo "<p>알 수 없는 연산</p>"; exit 0 ;;
esac

echo ""
cat <<EOF
<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>calc.cgi</title></head>
<body>
<h1>POST 계산 결과</h1>
<p>$a $sym $b = <b>$r</b></p>
<p>받은 본문(CONTENT_LENGTH=$CONTENT_LENGTH): <code>$body</code></p>
<p><a href="/">처음으로</a></p>
</body></html>
EOF
