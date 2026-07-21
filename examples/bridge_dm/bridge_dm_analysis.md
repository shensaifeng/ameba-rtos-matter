# Ameba RTOS Matter Bridge (Dynamic Endpoints) 代码分析

## 1. 概述

该目录是 **Matter Bridge** 设备的 Ameba 平台参考实现，支持**动态端点**（Dynamic Endpoints）。它的作用是将非 Matter 的外围设备（例如通过 TCP 通信的旧式设备）**桥接**到 Matter 网络中，使其能够在 Matter 生态系统中呈现并为 Matter Controller 所发现。

```
文件结构
├── example_matter_bridge.h      // 公共 API：导出一个 task 创建函数
├── example_matter_bridge.cpp    // 主入口、task 生命周期
├── matter_drivers.h/.cpp        // 设备驱动层：处理事件、桥接状态
├── bridge_dm_driver.h/.cpp      // Bridge 抽象：MatterBridge（端点管理）、MatterBridgeDevice（设备抽象）
├── bridge-app.zap               // ZAP 配置（设备类型、集群定义）
├── bridge-app.matter            // 自动生成的 .matter 文件
└── README.md                    // 构建与烧录说明
```

## 2. 架构图

```
┌───────────────────────────────────────────┐
│            Matter Controller              │  ← (Google Home, Apple Home, etc.)
├───────────────┬───────────────────────────┤
│  Matter 协议层  │   CHIP Interaction Model   │
│  (TCP/UDP)    │   (Read/Write/Subscribe)    │
└───────┬───────┴─────────────┬─────────────┘
        │                     │
        ▼                     ▼
┌───────────────────────────────────────────┐
│           example_matter_bridge_task       │
│                                           │
│  1. initPref()          — NVS 初始化       │
│  2. matter_core_start() — Matter core 启动 │
│  3. downlink/uplink     — 通信服务启动     │
│  4. bridge.Init(node)   — Bridge 初始化    │
│  5. addBridgedEndpoint  — 动态添加端点     │
│  6. 20s 后 remove...    — 动态删除端点     │
└──────────────────┬────────────────────────┘
                   │
    ┌──────────────┼──────────────┐
    ▼              ▼              ▼
┌─────────┐ ┌────────────┐ ┌──────────────────┐
│matter_   │ │ALight1     │ │matter_customer_  │
│driver_   │ │("Light1") │ │bridge_code task  │
│bridge_   │ └─────┬──────┘ │(用户自定义)       │
│light_init│       │        └──────────────────┘
└──────────┘       │
                   │ HandleDeviceOnOffStatusChanged()
                   ▼
         ┌─────────────────┐
         │ScheduleReporting│ → Matter 属性报告
         └─────────────────┘
```

## 3. 核心代码逐模块分析

### 3.1 主任务 —— [example_matter_bridge.cpp](example_matter_bridge.cpp)

```cpp
// 全局对象
MatterBridge bridge;
Node &node = Node::getInstance();

// 桥接设备的设备类型声明
EmberAfDeviceType gBridgedOnOffDeviceTypes[] = {
    { DEVICE_TYPE_LO_ON_OFF_LIGHT, DEVICE_VERSION_DEFAULT },  // 0x0100 - On/Off Light
    { DEVICE_TYPE_BRIDGED_NODE,    DEVICE_VERSION_DEFAULT },  // 0x0013 - Bridged Node
};
```

**初始化流程**：

| 步骤 | 函数 | 说明 |
|------|------|------|
| 1 | `matter_wifi_wait()` | 等待 Wi-Fi 连接 |
| 2 | `initPref()` | 初始化 NVS（非易失性存储） |
| 3 | `matter_driver_bridge_light_init()` | 初始化桥接设备驱动（设置 ALight1 为可达，注册回调） |
| 4 | `matter_core_start()` | 启动 Matter core 层 |
| 5 | `matter_interaction_start_downlink()` | 启动下行链路（从外设接收 → 上报 Matter） |
| 6 | `matter_interaction_start_uplink()` | 启动上行链路（从 Matter Controller 接收 → 控制外设） |
| 7 | `bridge.Init(node)` | 初始化 Bridge 对象，传入 Node 实例 |

**端点管理**：

```cpp
// 使用 Dimmable Light 预设配置桥接端点
EndpointConfig bridgedonoffEndpointConfig;
Presets::Endpoints::matter_dimmable_light_preset(&bridgedonoffEndpointConfig);

// 动态添加端点 → 返回分配的 EndpointId
firstBridgedDeviceEndpointId = bridge.addBridgedEndpoint(...);

// 等待 20 秒后动态删除该端点
vTaskDelay(20000);
bridge.removeBridgedEndpoint(firstBridgedDeviceEndpointId);
```

这演示了**动态端点生命周期**：在运行时添加/删除桥接设备，无需重新编译固件。

### 3.2 桥接驱动 —— [bridge_dm_driver.h](bridge_dm_driver.h) / [bridge_dm_driver.cpp](bridge_dm_driver.cpp)

#### `MatterBridge` 类 — 桥接器端点管理器

```cpp
class MatterBridge {
    void Init(Node &node);                                     // 绑定 Node
    EndpointId addBridgedEndpoint(EndpointConfig, Span<...>); // 添加端点
    void removeBridgedEndpoint(EndpointId);                    // 删除端点
};
```

- `addBridgedEndpoint()`：调用 `node->addEndpoint()` 创建新端点 → 调用 `node->enableAllEndpoints()` 激活
- `removeBridgedEndpoint()`：先 `disableEndpoint()` 禁用 → 再 `removeEndpoint()` 彻底删除
- 内部维护 `vector<EndpointInfo>` 跟踪所有桥接端点

关键设计点：**Root Node（EP0）和 Aggregator（EP1）是固定端点**，桥接设备（EP2+）才是动态添加的，这从 Matter v1.5 开始成为标准做法。

#### `MatterBridgeDevice` 类 — 桥接设备抽象基类

```cpp
class MatterBridgeDevice {
    bool mReachable;             // 设备是否在线
    char mName[32];              // 设备名称
    char mLocation[32];          // 位置
    EndpointId mEndpointId;      // 对应的 Matter EndpointId

    // 状态变更回调（纯虚函数 — 由子类实现）
    virtual void HandleDeviceChange(device, changeMask) = 0;
};
```

关键行为：
- `SetReachable(true/false)`：当设备上线/离线时，调用 `HandleDeviceChange` → 最终通过 `ScheduleReportingCallback` 触发 Matter 属性报告（`Reachable` 属性）
- `SetName()` / `SetLocation()`：名称或位置变更时同样触发报告

#### `MatterBridgedDeviceOnOff` 类 — On/Off 设备具体实现

```cpp
class MatterBridgedDeviceOnOff : public MatterBridgeDevice {
    bool mState;                         // On/Off 状态
    DeviceCallback_fn mChanged_CB;       // 状态变更回调

    void Set(bool state, int call_callback);  // 设置状态
};
```

- `Set()`：当状态确实发生变化时，通过 `mChanged_CB` 触发回调
- `SetChangeCallback()`：注册外部回调，一般是 `HandleDeviceOnOffStatusChanged`

### 3.3 事件驱动层 —— [matter_drivers.cpp](matter_drivers.cpp)

#### 初始化

```cpp
MatterBridgedDeviceOnOff ALight1("Light 1", "Office");

CHIP_ERROR matter_driver_bridge_light_init(void) {
    ALight1.SetReachable(true);
    ALight1.SetChangeCallback(&HandleDeviceOnOffStatusChanged);
    return CHIP_NO_ERROR;
}
```

#### 上行链路（Matter Controller → 桥接外设）

```cpp
void matter_driver_uplink_update_handler(AppEvent *aEvent) {
    case OnOff::Id:
        ALight1.Set(aEvent->value._u8, true);
        break;
}
```

#### 状态变更 → Matter 属性上报机制

回调链：

```
HandleDeviceOnOffStatusChanged()     ← 当 OnOff 状态变化
  └─> HandleDeviceStatusChanged()    ← 当 Reachable/Name/Location 变化
        └─> ScheduleReportingCallback()
              └─> CallReportingCallback()       ← 在 Matter 线程上调度
                    └─> MatterReportingAttributeChangeCallback()  ← 通知 Matter stack
```

使用 `PlatformMgr().ScheduleWork()` 确保报告在主 Matter 线程上执行，而非当前的 RTOS 任务。

#### 下行链路（外部事件 → Matter 属性）

```cpp
void matter_driver_downlink_update_handler(AppEvent *event) {
    chip::DeviceLayer::PlatformMgr().LockChipStack();
    // 处理来自 GPIO/PWM 等的外部事件
    chip::DeviceLayer::PlatformMgr().UnlockChipStack();
}
```

#### 用户自定义桥接代码骨架

```cpp
void matter_customer_bridge_code(void *param) {
    while (1) {
        if (/* 收到桥接外设数据 */) {
            switch (type) {
                case 1: /* 添加新端点 */ break;
                case 2: /* 删除端点 */   break;
                case 3: /* 属性变化 → PostDownlinkEvent */ break;
                case 4: /* 其他自定义 */ break;
            }
        }
        vTaskDelay(500);
    }
}
```

这是留给用户填充的**骨架代码**，用户需在此实现与非 Matter 设备（TCP、UDP、BLE、Zigbee 等）的通信协议。

## 4. 数据流总体图示

### 4.1 上行：Matter Controller → Bridge → 外设

```
Matter Controller 发送 On/Off 命令
         │
         ▼
  matter_interaction_start_uplink()   ← 接收 Matter 消息
         │
         ▼
  matter_driver_uplink_update_handler(aEvent)
         │
         ▼
  ALight1.Set(1, true)                ← 设置设备状态
         │
         ▼
  [用户需在这里添加]                     ← 通过 TCP/BLE 等发给实际外设
```

### 4.2 下行：外设变化 → 更新 Matter

```
外设状态变化（GPIO 输入/串口/TCP 消息）
         │
         ▼
  matter_customer_bridge_code()        ← 用户自定义任务
         │
         ▼
  PostDownlinkEvent(&downlink_event)    ← 发送到事件队列
         │
         ▼
  matter_driver_downlink_update_handler(event)
         │
         ▼
  ALight1.Set(newState, true)          ← 更新状态
         │
         ▼
  HandleDeviceOnOffStatusChanged()
         │
         ▼
  ScheduleReportingCallback()
         │
         ▼
  MatterReportingAttributeChangeCallback()  ← Matter 上报给 Controller
```

## 5. ZAP 配置说明

[`bridge-app.zap`](bridge-app.zap) 定义了设备的集群组合：
- **Endpoint 0** → `Root Node` 设备类型
- **Endpoint 1** → `Aggregator` 设备类型（必备，Bridge 必须包含此类型）
- **Endpoint 2+** → 动态添加（示例中使用 `Dimmable Light` 预设）

## 6. 构建方式摘要

| SoC 平台 | 构建命令 |
|----------|---------|
| AmebaDplus (RTL8721D) | `ameba.py soc RTL8721Dx` → `matter_build_proj bridge_dm` |
| AmebaLite (RTL8726E) | `ameba.py soc RTL8726E` → `matter_build_proj bridge_dm` |
| AmebaSmart (RTL8730E) | `ameba.py soc RTL8730E` → `matter_build_proj bridge_dm` |
| AmebaGreen2 (RTL8721F) | `ameba.py soc RTL8721F` → `matter_build_proj bridge_dm` |

详见 [README.md](README.md) 中各 SDK 版本的详细说明。

## 7. 总结：这个 Bridge 做了什么

1. **Bridge 模式**：Ameba 作为一个 Matter Bridge，将非 Matter 设备（通过 TCP/BLE 等）桥接到 Matter 网络，每个桥接设备在 Matter 网络中呈现为独立的端点。
2. **动态端点管理**：运行时可动态添加/删除桥接设备端点，无需重新烧录固件。
3. **双向通信**：
   - **上行**：Matter Controller 下发命令（如 On/Off）→ Bridge → 非 Matter 外设
   - **下行**：非 Matter 外设状态变化 → Bridge → 通过 Matter 报告机制通知 Controller
4. **事件驱动架构**：基于 FreeRTOS 任务、AppEvent 事件队列和 Matter 的 ScheduleWork 机制，实现事件隔离和线程安全。
5. **可扩展**：用户只需填充 `matter_customer_bridge_code()` 函数，实现与非 Matter 设备的通信协议，即可将任意旧式设备接入 Matter 生态。
