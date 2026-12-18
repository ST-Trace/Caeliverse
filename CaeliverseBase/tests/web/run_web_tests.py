#!/usr/bin/env python3
"""在无头浏览器中运行 CaeliverseBase Web (Emscripten) 测试页。

用法:
    python run_web_tests.py <path/to/CaeliverseBaseWebTests.html> [--browser PATH] [--timeout SEC]

流程: 在 127.0.0.1 随机端口启动静态 HTTP 服务 (wasm 不能从 file:// fetch),
用无头 Edge/Chrome 打开测试页并 --dump-dom, 解析页面写入的
<pre id="caeliverse-test-result" data-ok="1|0"> 汇总。退出码 0 表示全部通过。
浏览器查找顺序: --browser / 环境变量 CAELIVERSE_BROWSER / 常见安装路径。
"""
import argparse
import functools
import html
import http.server
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

RESULT_RE = re.compile(r'<pre id="caeliverse-test-result" data-ok="([01])">(.*?)</pre>', re.S)


def find_browser(explicit):
    candidates = []
    if explicit:
        candidates.append(explicit)
    env_browser = os.environ.get("CAELIVERSE_BROWSER")
    if env_browser:
        candidates.append(env_browser)
    if sys.platform == "win32":
        for base in (
            os.environ.get("PROGRAMFILES(X86)", r"C:\Program Files (x86)"),
            os.environ.get("PROGRAMFILES", r"C:\Program Files"),
            os.environ.get("LOCALAPPDATA", ""),
        ):
            if not base:
                continue
            candidates.append(os.path.join(base, "Microsoft", "Edge", "Application", "msedge.exe"))
            candidates.append(os.path.join(base, "Google", "Chrome", "Application", "chrome.exe"))
    elif sys.platform == "darwin":
        candidates += [
            "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
            "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge",
            "/Applications/Chromium.app/Contents/MacOS/Chromium",
        ]
    else:
        for name in ("google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "microsoft-edge"):
            found = shutil.which(name)
            if found:
                candidates.append(found)
    for path in candidates:
        if path and os.path.isfile(path):
            return path
    return None


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("html", help="path to CaeliverseBaseWebTests.html")
    parser.add_argument("--browser", default=None, help="path to Edge/Chrome/Chromium executable")
    parser.add_argument("--timeout", type=float, default=90.0)
    args = parser.parse_args()

    html_path = Path(args.html).resolve()
    if not html_path.is_file():
        print(f"error: test page not found: {html_path}", file=sys.stderr)
        return 2
    browser = find_browser(args.browser)
    if not browser:
        print("error: no Chromium-based browser found (use --browser or CAELIVERSE_BROWSER)", file=sys.stderr)
        return 2

    directory = str(html_path.parent)
    handler = functools.partial(QuietHandler, directory=directory)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = server.server_address[1]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    url = f"http://127.0.0.1:{port}/{html_path.name}"

    with tempfile.TemporaryDirectory(prefix="caeliverse-web-test-") as profile_dir:
        cmd = [
            browser,
            "--headless=new",
            "--disable-gpu",
            "--disable-extensions",
            "--disable-background-networking",
            "--no-first-run",
            "--no-default-browser-check",
            f"--user-data-dir={profile_dir}",
            "--virtual-time-budget=15000",
            "--dump-dom",
            url,
        ]
        try:
            proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=args.timeout)
        except subprocess.TimeoutExpired:
            print(f"error: headless browser timed out after {args.timeout}s", file=sys.stderr)
            return 2
    server.shutdown()

    dom = proc.stdout.decode("utf-8", "replace")
    match = RESULT_RE.search(dom)
    if not match:
        print("error: test result element not found in dumped DOM", file=sys.stderr)
        print(proc.stderr.decode("utf-8", "replace")[-2000:], file=sys.stderr)
        return 2
    ok = match.group(1) == "1"
    text = html.unescape(match.group(2))
    print(text)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
