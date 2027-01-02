# 摄像头

摄像头已经预先摆放在溶液的正上方

## 连接方式

GStreamer 通过 `tee` 输出两路 H.264 流：MPEG-TS 供浏览器播放，raw H.264 供溶解检测。

### 推流脚本

```bash
./scripts/gstreamer-stream.sh
```

或手动指定设备：

```bash
./scripts/gstreamer-stream.sh /dev/video0
```

也可通过环境变量自定义参数：

```bash
CCME_BITRATE=6000000 CCME_MPEGTS_PORT=7777 CCME_H264_PORT=7778 ./scripts/gstreamer-stream.sh
```

### 手动推流命令

```bash
gst-launch-1.0 v4l2src device=/dev/video-camera0 io-mode=4 do-timestamp=false \
    min-buffers=1 min-leftover=0 ! \
    video/x-raw,width=1200,height=1200,format=NV12,framerate=30/1 ! \
    mpph264enc gop=15 rc-mode=1 bps=4000000 max-pending=1 qp-init=20 ! \
    tee name=t \
    t. ! queue leaky=downstream max-size-buffers=1 max-size-time=0 ! \
       h264parse config-interval=-1 ! mpegtsmux latency=0 ! \
       tcpserversink host=127.0.0.1 port=7777 sync=false async=false \
    t. ! queue leaky=downstream max-size-buffers=1 max-size-time=0 ! \
       h264parse config-interval=-1 ! \
       tcpserversink host=127.0.0.1 port=7778 sync=false async=false
```

- **Port 7777**: MPEG-TS → `ccme-web` HTTP 代理 → 浏览器 mpegts.js MSE（延迟 ~0.5-1s）
- **Port 7778**: Raw H.264 → `ccme-camera` 溶解检测

同一个 H.264 源，只编码一次，两路共享。`ccme-web` 的 `/api/hls/stream` 读取 7777 的
MPEG-TS 流；MJPEG 回退接口 `/api/stream` 优先读取 7778 的原始 H.264 流（兼容性最好），
失败时再尝试 7777。MJPEG 只在 MSE 失败时才会建立，因此正常情况下不会占用 7778。

## 前端显示方式

- **MSE 模式**（低延迟，推荐）: 浏览器通过 `/api/hls/stream` 获取 MPEG-TS 流，使用 mpegts.js + MediaSource Extensions 硬解 H.264，延迟约 0.5-1 秒
- **MJPEG 模式**（兼容）: 浏览器通过 `/api/stream` 获取 MJPEG 流，OpenCV 解码后重编码为 JPEG，延迟约 2-3 秒

前端会优先尝试 MSE 模式，失败时自动回退到 MJPEG 模式。MJPEG 连接只会在回退时建立，
避免页面加载时同时占用两路视频流和 HTTP 工作线程。

`mpegts.js` 已内置在 `frontend/mpegts.min.js`，不依赖公网 CDN。MSE 在 8 秒内没有可播放
画面会自动回退到 MJPEG；MJPEG 10 秒内没有收到图片会显示连接超时提示。

## 判断溶解完全的方式（云端 AI）

`ccme-camera` 不再在本机执行霍夫圆检测和逻辑回归。每次检测时，它会从视频流中截取若干帧，缩放后编码为 JPEG，通过 **OpenAI 兼容的 Chat Completions 视觉接口**发送给云端模型，由模型返回结构化的溶解判断。

### 检测周期与搅拌控制

溶解检测阶段默认按 **每 3 分钟**（`CCME_DISSOLUTION_CHECK_INTERVAL_SEC=180`）执行一次：

1. 保持加热，搅拌继续运行 3 分钟
2. 暂停搅拌，等待 10 秒让液体静止
3. 调用一次 AI 溶解检测
4. 若未完全溶解，重新启动搅拌，等待下一个 3 分钟周期
5. 若已完全溶解，停止加热和搅拌并进入分装

前端「检测」按钮也可在检测溶解阶段手动触发一次相同流程：强制关闭搅拌，等待 10 秒后执行一次 AI 检测。若已完全溶解，不重新开启搅拌，流程直接进入分装；若未完全溶解，则重新开启搅拌继续等待。检测结果会显示在界面并弹出提示。

等待期间支持随时停止流程（`/api/stop`），整体仍受 `CCME_DISSOLUTION_TIMEOUT_SEC` 超时限制。运行时可通过环境变量覆盖检测周期，例如调试时设为 10 秒：

```bash
export CCME_DISSOLUTION_CHECK_INTERVAL_SEC="10"
```

### 配置选项（CMake）

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `CCME_CAMERA_STREAM_URL` | `tcp://127.0.0.1:7778` | GStreamer 原始 H.264 流地址（仅用于 `ccme-camera` 截帧） |
| `CCME_WEB_MPEGTS_URL` | `tcp://127.0.0.1:7777` | 网页 MSE 代理使用的 MPEG-TS 流地址；MJPEG 回退时也会尝试 |
| `CCME_AI_API_URL` | `https://api.deepseek.com/chat/completions` | OpenAI 兼容接口地址，也可写 `https://api.deepseek.com` 或 `/v1` |
| `CCME_AI_API_KEY` | 空 | API 密钥；建议改用环境变量，也支持 `DEEPSEEK_API_KEY` / `ARK_API_KEY` |
| `CCME_AI_MODEL` | `deepseek-flash` | 支持图像输入的模型名；`deepseek-flash` 当前对应 DeepSeek-V4.1-Flash-1214 |
| `CCME_AI_TIMEOUT_SEC` | `30` | HTTP 请求超时（秒） |
| `CCME_AI_MAX_TOKENS` | `300` | 模型最大输出 token 数 |
| `CCME_AI_FRAME_COUNT` | `3` | 每次检测上传的帧数 |
| `CCME_AI_JPEG_QUALITY` | `85` | 上传帧的 JPEG 质量 |
| `CCME_AI_IMAGE_MAX_SIDE` | `1024` | 上传前最长边限制，`0` 表示不缩放 |
| `CCME_AI_PROMPT` | 空 | 追加到提示词文件内容后的额外要求（可选） |
| `CCME_AI_DISABLE_THINKING` | `ON` | 发送 `thinking.type=disabled`，推荐用于 DeepSeek V4.1 Flash / Doubao 以降低延迟 |
| `CCME_DISSOLUTION_TIMEOUT_SEC` | `3600` | 工作流等待溶解完成的最长时间（秒），`0` 表示不超时 |
| `CCME_DISSOLUTION_CHECK_INTERVAL_SEC` | `180` | 溶解检测周期（秒）；每次检测前暂停搅拌，检测后若未溶解则继续搅拌 |

### 环境变量（运行时覆盖）

启动 `ccme-camera` 前可设置以下变量，优先级高于 CMake 配置：

```bash
export CCME_AI_API_URL="https://api.deepseek.com/chat/completions"
export CCME_AI_API_KEY="<DeepSeek API Key>"
export CCME_AI_MODEL="deepseek-flash"
export CCME_AI_TIMEOUT_SEC="30"
export CCME_AI_PROMPT="请特别关注烧杯底部是否有未溶解的晶体。"
export CCME_AI_PROMPT_FILE="$HOME/.config/ccme/ai_prompt.txt"
export CCME_AI_DISABLE_THINKING="1"

# 仅调试/演示时使用：跳过 AI 溶解检测
# export CCME_SKIP_AI_CHECK="y"
```

`CCME_AI_API_KEY` / `DEEPSEEK_API_KEY` 不会写入日志；只会在启动日志中显示为 `set` 或 `not set`。

### AI 提示词文件

系统提示词不再硬编码在程序中，`ccme-camera` 启动时从文本文件读取。默认路径：

```text
~/.config/ccme/ai_prompt.txt
```

查找顺序：

1. `CCME_AI_PROMPT_FILE` 环境变量指定的文件
2. `~/.config/ccme/ai_prompt.txt`
3. `~/.local/etc/ccme/ai_prompt.txt`
4. `/etc/ccme/ai_prompt.txt`
5. `/usr/etc/ccme/ai_prompt.txt`
6. `/usr/local/etc/ccme/ai_prompt.txt`
7. `./config/ai_prompt.txt`（源码目录）
8. `./ai_prompt.txt`

创建用户级提示词：

```bash
mkdir -p ~/.config/ccme
cat > ~/.config/ccme/ai_prompt.txt <<'EOF'
你是一个实验室自动化系统的视觉检测助手。图像是从烧杯正上方拍摄的溶液照片。
请判断固体溶质是否已经完全溶解。
判断标准：
1. 液体中不应存在明显的固体颗粒、晶体、粉末团块或未溶解的片状物；
2. 溶液可以澄清，也可以呈现均匀的浑浊或颜色，但不应有沉降在底部的固体残留；
3. 气泡、反光、液面波纹或容器本身的纹理不应被误判为未溶解固体。
只输出一个 JSON 对象，不要输出 Markdown 代码块或任何额外文字：
{"dissolved": true 或 false, "confidence": 0.0 到 1.0 之间的数字, "reasoning": "用一句简短中文说明判断依据"}
EOF
```

也可以显式指定：

```bash
export CCME_AI_PROMPT_FILE="/path/to/ai_prompt.txt"
```

如果所有候选文件都不存在或内容为空：

- `ccme-camera` 启动日志会提示 prompt 文件缺失
- D-Bus `IsAiConfigured` 返回 `false`
- 编排器会把错误码设为 `ai_not_configured`，并提示创建
  `~/.config/ccme/ai_prompt.txt`

修改提示词后需要重启 `ccme-camera` 才会生效。

`CCME_AI_PROMPT` 仅用于追加额外要求，例如：

```bash
export CCME_AI_PROMPT="请特别关注烧杯底部是否有未溶解的晶体。"
```

最终发送的 system prompt 为：

```text
<ai_prompt.txt 的内容>

额外要求：<CCME_AI_PROMPT 的内容>
```

### OpenAI 兼容请求

请求体使用标准的 Chat Completions 格式：

```json
{
  "model": "deepseek-flash",
  "messages": [
    { "role": "system", "content": "<从 ~/.config/ccme/ai_prompt.txt 读取的提示词>" },
    {
      "role": "user",
      "content": [
        { "type": "text", "text": "以下是按时间顺序拍摄的 3 帧图像..." },
        { "type": "image_url", "image_url": { "url": "data:image/jpeg;base64,..." } }
      ]
    }
  ],
  "temperature": 0,
  "max_tokens": 300
}
```

模型需要返回如下 JSON（允许外层有 Markdown 代码块，程序会自动提取第一个 `{` 到最后一个 `}`）：

```json
{ "dissolved": true, "confidence": 0.95, "reasoning": "溶液澄清，无可见固体残留。" }
```

`dissolved` 判定为 `true` 时，`ccme-camera` 的 D-Bus `CheckDissolution` 返回 `true`，编排器随即停止加热和搅拌并开始分装。

### 接入 DeepSeek 官方 API（DeepSeek-V4.1-Flash-1214）

DeepSeek 官方 API 兼容 OpenAI Chat Completions。模型 ID 使用 `deepseek-flash`，当前对应 **DeepSeek-V4.1-Flash-1214**：

```bash
export CCME_AI_API_URL="https://api.deepseek.com/chat/completions"
export CCME_AI_API_KEY="<DeepSeek API Key>"
export CCME_AI_MODEL="deepseek-flash"
export CCME_AI_DISABLE_THINKING="1"
```

也可以使用官方文档中的环境变量名，程序会按以下顺序读取密钥：

```text
CCME_AI_API_KEY -> DEEPSEEK_API_KEY -> ARK_API_KEY
```

例如：

```bash
export DEEPSEEK_API_KEY="<DeepSeek API Key>"
```

要点：

- `CCME_AI_API_URL` 可写完整地址 `https://api.deepseek.com/chat/completions`，也可写 `https://api.deepseek.com` 或 `https://api.deepseek.com/v1`，程序会自动补全 `/chat/completions`。
- 图片使用 `data:image/jpeg;base64,...` 的 `image_url` 格式，官方支持 JPEG/PNG/GIF/WebP，多帧放在同一条 user message 中。
- `deepseek-flash` 默认开启思考模式；视觉溶解判断建议保持 `CCME_AI_DISABLE_THINKING=1`，发送 `"thinking": {"type": "disabled"}` 以降低延迟和费用。
- 若关闭该选项，建议同时把 `CCME_AI_MAX_TOKENS` 提高到 `1000` 以上，避免思考内容占用输出额度。
- 官方限制：请求体 48 MiB、单张内联图片 32 MiB；默认 1024px、3 帧 JPEG 远低于限制。
- 响应中若包含 `reasoning_content` 会被忽略，只解析 `content` 中的 JSON。

> 如果已有 `build/CMakeCache.txt`，修改源码默认值不会覆盖缓存，请显式重新配置：
> `cmake -S . -B build -DCCME_AI_API_URL=https://api.deepseek.com/chat/completions -DCCME_AI_MODEL=deepseek-flash -DCCME_AI_DISABLE_THINKING=ON`

### 本地 OpenAI 兼容服务

也可以指向局域网中的 vLLM、Ollama、llama.cpp server 等：

```bash
export CCME_AI_API_URL="http://192.168.0.10:8000/v1/chat/completions"
export CCME_AI_MODEL="Qwen2.5-VL-7B-Instruct"
export CCME_AI_API_KEY=""
```

注意：`https://` 需要编译时找到 OpenSSL（`cpp-httplib` 的 CMake 选项 `HTTPLIB_USE_OPENSSL_IF_AVAILABLE` 默认开启）。若目标环境没有 OpenSSL，请使用 `http://` 的本地服务，或安装 OpenSSL 后重新编译。

### 接入 Doubao-Seed-2.0-mini（火山方舟）

火山方舟提供 OpenAI 兼容的 Chat Completions 接口，可直接使用：

```bash
export CCME_AI_API_URL="https://ark.cn-beijing.volces.com/api/v3/chat/completions"
export CCME_AI_API_KEY="<ARK_API_KEY>"
export CCME_AI_MODEL="doubao-seed-2-0-mini-260428"
export CCME_AI_DISABLE_THINKING="1"
```

也可以把地址写成 base URL，程序会自动补全 `/chat/completions`：

```bash
export CCME_AI_API_URL="https://ark.cn-beijing.volces.com/api/v3"
```

要点：

- **模型 ID**：`doubao-seed-2-0-mini-260428`。如果已在方舟创建推理接入点，也可以使用 `ep-...` 形式的接入点 ID。
- **区域**：默认使用 `cn-beijing`；其他区域请替换域名中的区域部分。
- **图片传入**：使用 `data:image/jpeg;base64,...` 的 `image_url` 方式，方舟 Chat API 原生支持；多帧会放在同一条 user message 的多个 `image_url` 中。
- **深度思考**：`CCME_AI_DISABLE_THINKING=1` 会额外发送 `"thinking": {"type": "disabled"}`。溶解判断是低复杂度分类任务，关闭思考可以显著降低延迟和 token 消耗。若关闭后识别准确率不足，可去掉该变量，让模型使用深度思考。
- **返回解析**：方舟可能同时返回 `reasoning_content` 和 `content`；程序只解析 `content` 中的 JSON，忽略思考过程。
- **单图兼容**：如果所使用的模型或代理只接受单张图片，可设置 `CCME_AI_FRAME_COUNT=1`。
- **tokens**：开启深度思考时会消耗额外 token；若保留思考能力，建议把 `CCME_AI_MAX_TOKENS` 提高到 `1000` 以上。
- **大小限制**：方舟单张 Base64 图片需小于 10 MB，请求体不超过 64 MB；默认 1024px、3 帧 JPEG 远低于限制。

使用 CMake 配置时对应写法：

```bash
cmake .. \
  -DCCME_AI_API_URL="https://ark.cn-beijing.volces.com/api/v3/chat/completions" \
  -DCCME_AI_MODEL="doubao-seed-2-0-mini-260428" \
  -DCCME_AI_DISABLE_THINKING=ON
```

API Key 仍建议通过 `CCME_AI_API_KEY` 环境变量提供。

### 跳过 AI 检测（仅调试）

设置：

```bash
export CCME_SKIP_AI_CHECK="y"
```

后重启 `ccme-dispenser`。可接受的开启值包括：

```text
y / Y / yes / 1 / true / on
```

启用后编排器会：

- 跳过云端 AI 配置检查
- 跳过摄像头连接检查
- 跳过整个溶解检测循环
- 在启动加热和搅拌后直接认为溶解完成，进入分装阶段

启动日志会输出醒目警告：

```text
[ORCH] WARNING: CCME_SKIP_AI_CHECK is enabled; AI dissolution detection will be skipped ...
```

前端「视觉检测」一栏会显示「已跳过」。

> **警告**：该模式不会验证固体是否真正溶解，仅用于硬件调试、联调或演示。正式实验请务必关闭。

### 失败处理

- 视频流断开：`ccme-camera` 会尝试重新连接；仍失败则 D-Bus 返回错误。
- API 未配置、网络错误、HTTP 非 2xx、响应无法解析：返回对应的 D-Bus 错误。
- 编排器连续 5 次检测失败或超过等待时间后进入 `error` 状态，并停止加热、搅拌和泵。
- 错误会携带 `code`、`message`、`hint`、`module`、`stage` 和时间戳，通过 `/api/status` 提供给前端；修复外部问题后可点击「清除错误」或直接重新启动流程，无需重启后端服务。
