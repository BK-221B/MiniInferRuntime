# W8–W11 本机试验准备

在 Ubuntu 的单独练习目录中操作。优先复用已有小模型和服务。下列步骤只用于首次启动。模型与编译依赖需联网下载，虚拟机环境请预留磁盘、内存和编译时间。

**1. 准备 CPU 服务**，已有 Git、CMake、C++ 编译器、curl、Python 3.10+ 可跳过安装行。虚拟机内存紧张时把编译并行度降至 1。

```bash
sudo apt update && sudo apt install -y git cmake build-essential curl python3 libssl-dev
git clone --depth 1 https://github.com/ggml-org/llama.cpp.git
git -C llama.cpp rev-parse HEAD
cmake -S llama.cpp -B llama.cpp/build -DCMAKE_BUILD_TYPE=Release -DGGML_CUDA=OFF
cmake --build llama.cpp/build --target llama-server -j 2
mkdir -p models runs
curl -fL --retry 2 -o models/qwen.gguf \
  https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/qwen2.5-0.5b-instruct-q4_k_m.gguf
sha256sum models/qwen.gguf
```

**2. 终端 A 启动**。只监听本机，先固定 4 个计算线程、2 个并行槽位。记录启动日志中的实际上下文分配、模型信息及线程配置。上游更新时以所用版本的 `--help` 为准。

```bash
./llama.cpp/build/bin/llama-server -m models/qwen.gguf -ngl 0 \
  -c 4096 -np 2 -t 4 -tb 4 --metrics --host 127.0.0.1 --port 8080
```

**3. 终端 B** 在同一目录下准备 C++ 客户端依赖，确认服务就绪后，保存自己的第一条流。也可沿用自己熟悉的库。

```bash
sudo apt install -y libcurl4-openssl-dev nlohmann-json3-dev
curl -fsS http://127.0.0.1:8080/health
curl -fsSN http://127.0.0.1:8080/completion \
  -H 'Content-Type: application/json' \
  -d '{"prompt":"Count from one to ten:","n_predict":32,"temperature":0,"stream":true,"cache_prompt":false}' \
  | tee "runs/sample-$(date +%Y%m%d-%H%M%S).sse"
```

**自己实现计时后再使用对照工具**。V2 的 probe.py 只作独立复核，在本轮练习包里放在 optional 目录。

```bash
python3 optional/probe.py -n 10 -c 2 --mix
```

脚本从发出请求开始计首个非空文本片段的等待时间。每次先预热，然后按固定并发补发。这与 W11 的定时到达负载不同，两个模式不要直接比吞吐。不要把分片数当作 token 数。

编译自己的小程序时启用 C++20 和线程支持。调试用 -g -O1 -fno-omit-frame-pointer；两次独立构建分别加 -fsanitize=address 或 -fsanitize=thread，编译和链接都要带相应参数。性能测量移除检测器。Linux 下可用 timeout 5s ./queue_test 为易卡住的单测设置外部截止时间，超时视为失败。

[构建文档](https://github.com/ggml-org/llama.cpp/blob/master/docs/build.md) · [服务接口](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md) · [模型页](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF)
