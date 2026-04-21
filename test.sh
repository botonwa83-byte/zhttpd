#!/bin/bash

# zhttpd 测试脚本

set -e

echo "=== zhttpd 测试 ==="
echo ""

# 检查二进制文件
if [ ! -f "./bin/zhttpd" ]; then
    echo "错误: 找不到 zhttpd 二进制文件"
    echo "请先运行: make"
    exit 1
fi

# 创建测试目录
TESTDIR="./testroot"
mkdir -p "$TESTDIR"

# 创建测试文件
cat > "$TESTDIR/index.html" << 'EOF'
<!DOCTYPE html>
>
<html>
<head>
    <title>zhttpd - Zero-Copy HTTP Server</title>
    <link rel="stylesheet" href="style.css">
</head>
<body>
    <h1>Welcome to zhttpd!</h1>
    <p>This is a high-performance zero-copy HTTP file server.</p>
    <p>Features:</p>
    <ul>
        <li>Zero-copy file transfer with sendfile()</li>
        <li>Event-driven I/O (epoll/kqueue)</li>
        <li>HTTP/1.1 static file serving</li>
        <li>Range requests support</li>
        <li>Multi-threaded worker pool</li>
    </ul>
    <script src="app.js"></script>
</body>
</html>
EOF

cat > "$TESTDIR/style.css" << 'EOF'
body {
    font-family: Arial, sans-serif;
    margin: 40px;
    background-color: #f5f5f5;
}

h1 {
    color: #333;
    border-bottom: 2px solid #4CAF50;
    padding-bottom: 10px;
}

p {
    color: #666;
    line-height: 1.6;
}

ul {
    margin-left: 20px;
}

li {
    margin: 5px 0;
    color: #555;
}
EOF

cat > "$TESTDIR/app.js" << 'EOF'
console.log("zhttpd is running!");
console.log("This JavaScript file is being served by zhttpd.");
EOF

echo "测试文件已创建:"
ls -lh "$TESTDIR/"
echo ""

# 启动服务器（后台）
echo "启动 zhttpd 服务器..."
./bin/zhttpd -p 8080 -r "$TESTDIR" -t 2 &
SERVER_PID=$!

# 等待服务器启动
sleep 2

# 测试服务器
echo ""
echo "=== 测试请求 ==="
echo ""

# 测试1: 获取 index.html
echo "测试1: 获取 index.html"
curl -s -o /dev/null -w "状态码: %{http_code}\n" http://localhost:8080/index.html

# 测试2: 获取 style.css
echo "测试2: 获取 style.css"
curl -s -o /dev/null -w "状态码: %{http_code}\n" http://localhost:8080/style.css

# 测试3: 获取 app.js
echo "测试3: 获取 app.js"
curl -s -o /dev/null -w "状态码: %{http_code}\n" http://localhost:8080/app.js

# 测试4: 根目录（应该返回 index.html）
echo "测试4: 根目录"
curl -s -o /dev/null -w "状态码: %{Content-Type}\n" http://localhost:8080/

# 测试5: 不存在的文件
echo "测试5: 不存在的文件 (404)"
curl -s -o /dev/null -w "状态码: %{http_code}\n" http://localhost:8080/notfound.html

# 测试6: Range 请求
echo "测试6: Range 请求 (206)"
curl -s -o /dev/null -w "状态码: %{http_code}\n" -H "Range: bytes=0-100" http://localhost:8080/index.html

# 测试7: 性能测试
echo ""
echo "测试7: 性能测试 (100个请求)"
START=$(date +%s%N)
for i in {1..100}; do
    curl -s -o /dev/null http://localhost:8080/index.html
done
END=$(date +%s%N)
DURATION=$((($END - $START) / 1000000))
echo "100个请求完成，耗时: ${DURATION}ms"
echo "平均: $((1000000 / $DURATION)) 请求/秒"

# 停止服务器
echo ""
echo "=== 停止服务器 ==="
kill $SERVER_PID
wait $SERVER_PID 2>/dev/null || true

echo ""
echo "✅ 测试完成！"
echo ""
echo "手动测试命令:"
echo "  cd /Users/fengwang/github/zhttpd"
echo "  ./bin/zhttpd -p 8080 -r testroot -t 4"
echo ""
echo "然后在浏览器访问: http://localhost:8080/"
