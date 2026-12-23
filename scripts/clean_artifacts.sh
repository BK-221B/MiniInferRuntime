#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ART_DIR="${ROOT_DIR}/_artifacts"

mkdir -p "${ART_DIR}/build" "${ART_DIR}/bin" "${ART_DIR}/perf" "${ART_DIR}/scratch" \
         "${ART_DIR}/vendor" "${ART_DIR}/models" "${ART_DIR}/runs"

show_status() {
    echo "=== 中间产物目录占用 (${ART_DIR}) ==="
    du -sh "${ART_DIR}" "${ART_DIR}"/* 2>/dev/null || true
    echo ""
    echo "=== 磁盘剩余空间 ==="
    df -h "${ROOT_DIR}"
}

case "${1:---status}" in
    --status|-s)
        show_status
        ;;
    --build|-b)
        rm -rf "${ART_DIR}/build"/* "${ART_DIR}/bin"/*
        echo "已清理 _artifacts/build 与 _artifacts/bin（保留 vendor 与 models）"
        show_status
        ;;
    --perf|-p)
        rm -rf "${ART_DIR}/perf"/* "${ART_DIR}/runs"/*
        echo "已清理 _artifacts/perf 与 _artifacts/runs"
        show_status
        ;;
    --llama-obj)
        # 编译出 llama-server 后，可清理 llama.cpp 构建中的中间 .o 文件以释放磁盘（保留可执行文件）
        if [ -d "${ART_DIR}/vendor/llama.cpp/build" ]; then
            find "${ART_DIR}/vendor/llama.cpp/build" -type f \( -name '*.o' -o -name '*.a' \) -delete
            echo "已清理 llama.cpp 中间目标文件，保留 llama-server 二进制"
        fi
        show_status
        ;;
    --all|-a)
        rm -rf "${ART_DIR}/build"/* "${ART_DIR}/bin"/* "${ART_DIR}/perf"/* "${ART_DIR}/scratch"/* "${ART_DIR}/runs"/*
        echo "已清理常规中间产物（保留 _artifacts/vendor 与 _artifacts/models；如需全删请手动删对应目录）"
        show_status
        ;;
    *)
        echo "用法: $0 [--status | --build | --perf | --llama-obj | --all]"
        exit 1
        ;;
esac
