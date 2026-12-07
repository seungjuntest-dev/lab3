#!/bin/sh
# GET CGI 예제: 환경변수(QUERY_STRING 등)를 출력한다.
echo "Content-Type: text/html; charset=utf-8"
echo ""
cat <<EOF
<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>hello.cgi</title></head>
<body>
<h1>Hello CGI (shell script)</h1>
<ul>
  <li>REQUEST_METHOD = $REQUEST_METHOD</li>
  <li>QUERY_STRING = $(printf '%s' "$QUERY_STRING" | sed 's/&/\&amp;/g; s/</\&lt;/g; s/>/\&gt;/g')</li>
  <li>SCRIPT_NAME = $SCRIPT_NAME</li>
  <li>REMOTE_ADDR = $REMOTE_ADDR</li>
  <li>SERVER_PROTOCOL = $SERVER_PROTOCOL</li>
  <li>현재 시각 = $(date '+%Y-%m-%d %H:%M:%S')</li>
</ul>
<p><a href="/">처음으로</a></p>
</body></html>
EOF
