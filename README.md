# Gobang - 在线五子棋对战平台

基于 C++ 的在线五子棋（五子连珠）多人对战游戏，支持实时匹配、WebSocket 通信、房间对战等功能。提供网页端与 Qt 桌面客户端两种玩法。

## 项目架构

```
qt_client/               # Qt 桌面客户端（可选）
├── qt_client.pro        # qmake 工程文件（依赖 network + websockets 模块）
├── network_client.*     # 网络模块：HTTP 登录注册 + 大厅/房间 WebSocket
├── chess_board.*        # 棋盘绘制与落子
├── widget.*             # 主界面（登录/大厅/对战）
└── main.cpp

source/
├── gobang.cpp        # 主入口
├── server.hpp        # 服务器核心，HTTP/WS 路由与请求分发
├── session.hpp       # 会话管理（Cookie/Session 登录状态）
├── db.hpp            # MySQL 数据库操作（用户增删改查）
├── online.hpp        # 在线用户管理（大厅/房间）
├── matcher.hpp       # 匹配模块（按积分段位匹配对手）
├── room.hpp          # 游戏房间与房间管理（棋局逻辑）
├── util.hpp          # 工具类（JSON/MySQL/字符串/文件操作）
├── logger.hpp        # 日志模块
├── makefile          # 构建脚本
├── db.sql            # 数据库建表脚本
└── wwwroot/          # 前端静态资源
    ├── login.html
    ├── register.html
    ├── game_hall.html
    ├── game_room.html
    ├── css/
    ├── js/
    └── image/
```

## 技术栈

- **语言**: C++11（服务端）/ C++11 + Qt 5（桌面客户端）
- **网络库**: websocketpp (WebSocket 长连接通信)
- **数据库**: MySQL
- **JSON**: jsoncpp
- **前端**: HTML/CSS/JavaScript + jQuery
- **桌面客户端**: Qt 5（core/gui/network/websockets）

## 功能模块

| 模块 | 说明 |
|------|------|
| 用户注册/登录 | HTTP 接口，密码校验，Session 管理 |
| 游戏大厅 | WebSocket 长连接，在线玩家管理 |
| 对战匹配 | 按积分段位分级匹配（青铜/白银/黄金） |
| 游戏房间 | 15x15 棋盘，下棋/聊天/胜负判定/掉线处理 |
| 房间管理 | 房间创建/销毁，玩家进出管理 |

## 快速开始

### 环境依赖

- g++ (支持 C++11)
- MySQL
- websocketpp
- jsoncpp
- boost（asio/system）

Ubuntu/Debian 一键安装编译依赖：

```bash
sudo apt install g++ libmysqlclient-dev libjsoncpp-dev libboost-system-dev libwebsocketpp-dev
```

### 构建运行

```bash
# 1. 初始化数据库（库名 gobang，用户表含 SHA-256 密码摘要）
mysql -u root -p < source/db.sql

# 2. 编译
cd source
make

# 3. 配置数据库账号（环境变量，未设置会启动失败）
export GOBANG_DB_USER=root
export GOBANG_DB_PASS=你的密码
export GOBANG_DB_NAME=gobang
# 可选：GOBANG_DB_HOST，默认 127.0.0.1

# 4. 运行（监听 8888 端口）
./gobang
```

> 数据库口令只从环境变量读取，源码中不保存任何密码。

### 访问

- **网页端**：浏览器打开 `http://localhost:8888`（自动跳转登录页），注册账号后即可开始对战
- **Qt 客户端**：用 Qt Creator 打开 `qt_client/qt_client.pro`（Qt 5，需含 WebSockets 模块）编译运行，界面上填服务器地址如 `http://服务器IP:8888` 即可登录，与网页端玩家互通

### 部署到云服务器（Linux）

```bash
git clone https://github.com/S05dh11/gobang.git
cd gobang/source
make
./gobang   # 前台运行；配合 nohup/systemd 可后台常驻
```

注意：云控制台安全组需放行 **8888** 端口；服务端为非 TLS（http/ws），公网明文传输，学习演示用途。

## 通信协议

### HTTP 接口

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | /reg | 用户注册 |
| POST | /login | 用户登录 |
| GET | /info | 获取用户信息 |

### WebSocket 路径

| 路径 | 说明 |
|------|------|
| ws://host/hall | 游戏大厅长连接 |
| ws://host/room | 游戏房间长连接 |

## License

MIT
