# Web API 与错误处理

`ccme-web` 在后端模块和前端之间转发控制指令，并缓存各模块状态。所有错误都以结构化 JSON 返回，前端会显示错误横幅并提供恢复操作。

## 状态接口

### `GET /api/status`

返回编排器状态、样品进度、当前错误和各模块在线状态：

```json
{
  "state": "error",
  "current_vial": 0,
  "total_vials": 36,
  "ai_check_skipped": false,
  "dead_volume_enabled": false,
  "dead_volume_ml": 0.0,
  "error": {
    "active": true,
    "code": "camera_stream_unavailable",
    "message": "摄像头视频流不可用: ...",
    "hint": "检查摄像头连接和 GStreamer 推流脚本",
    "module": "camera",
    "stage": "checking_dissolution",
    "recoverable": true,
    "timestamp_ms": 1760000000000
  },
  "modules": {
    "pump":  { "online": true,  "running": false, "error": "" },
    "pump2": { "online": true,  "running": false, "error": "" },
    "stirrer": {
      "online": true, "stirring": false, "heating": false,
      "speed": 0, "set_temp": 0.0, "temp": 25.0, "error": ""
    },
    "camera": {
      "online": true, "connected": true,
      "ai_configured": true, "error": ""
    },
    "fmc": {
      "online": true, "connected": true, "moving": false, "error": ""
    }
  }
}
```

- `error` 为 `null` 表示当前没有错误。
- `ai_check_skipped` 为 `true` 表示已通过 `CCME_SKIP_AI_CHECK` 跳过 AI 溶解检测，工作流会直接进入分装。
- `dead_volume_enabled` / `dead_volume_ml` 表示本次流程是否启用了死体积补偿以及对应体积。
- 模块 `online: false` 时，`error` 包含对应的 D-Bus 错误信息。
- 编排器不可用时，`error.code` 为 `orchestrator_unavailable`。
- 前端每 500ms 轮询一次该接口，因此错误通常在一个轮询周期内显示。

## 控制接口

### `POST /api/start`

请求体：

```json
{
  "volume_ml": 100,
  "stir_speed_rpm": 200,
  "heat_temp_c": 50,
  "dispense_volume_ml": 10,
  "dead_volume_enabled": false,
  "dead_volume_ml": 0
}
```

`dead_volume_enabled` 为 `true` 时，第一个槽位（索引 0）分装时会额外输送
`dead_volume_ml` 毫升液体，用于补偿管路死体积；其余槽位仍然只输送
`dispense_volume_ml`。`dead_volume_ml` 不能为负数，否则返回 `400 invalid_request`。

- `200`：流程已启动
- `400`：请求 JSON/参数错误（`invalid_request`）
- `409`：流程已在运行（`already_running`）
- `500/503`：启动失败或编排器不可用

### `POST /api/clean`

执行清洗流程：

1. 泵 1 抽取 `water_volume_ml` 毫升去离子水
2. 开启搅拌，转速为 `stir_speed_rpm`
3. 三轴移动到 1 号小瓶，泵 2 将液体排入 1 号小瓶并抽取干净

请求体：

```json
{
  "water_volume_ml": 50,
  "stir_speed_rpm": 200
}
```

- `200`：清洗已开始
- `400`：参数错误（`invalid_request`）
- `409`：已有流程在运行（`already_running`）
- `500/503`：清洗失败或编排器不可用

前端「清洗」按钮使用当前「注水量 / 清洗水量」和「搅拌转速」作为参数。

### `POST /api/check`

手动立即执行一次溶解检测，仅在流程处于 `checking_dissolution` 阶段时可用：

1. 强制关闭搅拌
2. 等待 10 秒让液体静止
3. 调用一次 AI 溶解检测
4. 若未完全溶解，重新开启搅拌；若已完全溶解，工作流不再恢复搅拌，直接停止加热并进入分装阶段

该接口会阻塞等待检测完成（通常约 10 秒加 AI 请求耗时）。

成功响应：

```json
{
  "success": true,
  "dissolved": true
}
```

- `200`：检测完成，`dissolved` 表示是否完全溶解
- `409 not_in_dissolution`：当前不在检测溶解阶段
- `409 not_running`：检测过程中流程已被停止
- `500/502/503`：AI 检测失败、搅拌重启失败或编排器不可用

### `POST /api/stop`

- `200`：已停止
- `409`：流程未运行（`not_running`）
- `500/503`：停止失败

### `POST /api/reset`

清除锁存的错误并回到空闲状态：

- `200`：已重置
- `409`：流程仍在运行，需先停止（`not_in_error`）
- `500/503`：重置失败

该接口会调用编排器的 D-Bus `ClearError`，停止加热、搅拌和泵，并断开摄像头。

### `POST /api/chat`

自然语言对话接口。前端「语言助手」视图把用户消息和最近对话历史发送到该接口；后端使用与视觉识别相同的模型，并加载 `docs/api_for_llm.md`（安装后为 `etc/ccme/api_for_llm.md`）作为系统提示词，让模型把自然语言需求翻译成等价的 HTTP API 调用并执行。

请求体：

```json
{
  "message": "用 100ml 水、50度、200RPM 配制并分装，每瓶 10ml",
  "history": [
    { "role": "user", "content": "..." },
    { "role": "assistant", "content": "..." }
  ]
}
```

说明：

- `message`：必填字符串
- `history`：可选，最多只使用最近 20 条，角色只能是 `user` / `assistant`
- 后端会在系统提示词之后注入当前 `/api/status` 快照，供模型回答状态问题

成功响应：

```json
{
  "success": true,
  "reply": "已按 100ml 水、50°C、200RPM 启动配制，并每瓶分装 10ml。",
  "actions": [
    {
      "method": "POST",
      "path": "/api/start",
      "body": { "volume_ml": 100, "stir_speed_rpm": 200, "heat_temp_c": 50, "dispense_volume_ml": 10 },
      "status": 200,
      "ok": true,
      "response": { "success": true }
    }
  ],
  "action_errors": false
}
```

- 模型只能调用白名单接口：`GET /api/status`、`POST /api/start`、`POST /api/clean`、`POST /api/stop`、`POST /api/reset`
- 后端通过本机 `http://127.0.0.1:<port>` 真实执行这些 API 调用
- 单个动作失败不会使聊天请求失败，结果会逐条返回，`action_errors` 标记是否存在失败
- `400`：请求格式错误；`502`：模型返回无法解析或调用失败；`503`：模型未配置或 API 文档缺失
- API 文档路径可通过 `CCME_CHAT_PROMPT_FILE` 环境变量覆盖；默认查找 `~/.config/ccme/api_for_llm.md`、`/etc/ccme/api_for_llm.md` 等路径

## 浏览器断连与恢复

- 关闭浏览器不会停止 `ccme-dispenser` 中的工作流；控制流程运行在独立进程，不依赖浏览器连接。
- `/api/hls/stream` 和 `/api/stream` 会在客户端断开后关闭本地流连接并释放 HTTP 工作线程。
- 视频响应带有 `X-Accel-Buffering: no` 和禁用缓存头，避免 nginx 或浏览器缓存造成卡帧。
- MSE 连续 6 秒画面不前进会自动重建播放器，最多重试 2 次，之后回退 MJPEG。
- MJPEG 连续 10 秒没有新帧会自动重连，服务端也会尝试重新打开视频源。
- MPEG-TS 代理使用 1 秒接收超时，即使上游暂无数据也会定期检查浏览器是否仍然连接。
- MJPEG 接口只在 MSE 失败时建立，避免一个页面同时占用多路视频流。
- 浏览器重新打开页面后会通过 `/api/status` 恢复当前流程、错误和样品瓶进度。

## 错误响应格式

非 2xx 响应统一为：

```json
{
  "success": false,
  "error": {
    "code": "start_failed",
    "message": "Workflow start failed: ...",
    "hint": "查看系统错误提示和 ccme-dispenser 日志"
  }
}
```

## 错误恢复流程

1. 任意模块失败 → 编排器停止加热、搅拌和泵，进入 `error`，记录 `code/message/hint/module/stage/timestamp`。
2. 前端状态轮询发现 `error` → 显示错误横幅，并保留具体原因和处理建议。
3. 用户修复外部问题（网络、摄像头、串口、AI 配置等）。
4. 点击「清除错误」或直接重新「启动」：
   - `ClearError` 将系统恢复到 `idle`
   - `Start` 会重新连接摄像头、FMC，重新初始化各执行器
5. 服务进程本身不需要重启；模块级错误不会使 D-Bus 服务退出。

对于摄像头和 FMC 连接，编排器会自动重试 3 次（间隔 500ms）；视觉检测连续失败达到 5 次后才进入错误状态，单次网络抖动不会中止流程。
